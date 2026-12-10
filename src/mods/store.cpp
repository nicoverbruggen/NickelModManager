#include "store.h"
#include "files.h"
#include "persistence.h"
#include "compat.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <algorithm>
#include <cerrno>
#include <sys/stat.h>
#include <unistd.h>

namespace NickelModManager {
ModStore::ModStore(QString plugins, QString storage, QString self, QString firmware, bool putBack,
                   std::function<QStringList()> loadedProbe)
    : plugins_(std::move(plugins)), storage_(std::move(storage)), self_(std::move(self)),
      firmware_(std::move(firmware)), putBack_(putBack), loadedProbe_(std::move(loadedProbe)) {
}

namespace {
QStringList heldPaths(const QString &plugins, const QString &file) {
    return {plugins + "/" + file + ".failsafe",
            QFileInfo(plugins).absolutePath() + "/" + file + ".failsafe"};
}

// A separate digest lets us verify a saved library if state.json is lost.
QString savedChecksum(const QString &path) {
    if (!isRegularFile(path)) {
        return {};
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() != 64) {
        return {};
    }
    return QString::fromLatin1(file.read(64));
}

bool recordChecksum(const QString &library, const QString &hash, QString &error) {
    const QString path = library + ".sha256";
    if (savedChecksum(path) == hash) {
        return true;
    }
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    const QByteArray digest = hash.toLatin1();
    if (!file.open(QIODevice::WriteOnly) || file.write(digest) != digest.size() || !file.commit()) {
        error = path + ": " + file.errorString();
        return false;
    }
    return true;
}

// Only ENOENT establishes that a path is free for installation.
bool pathAbsent(const QString &path) {
    struct stat metadata;
    return lstat(nativePath(path).constData(), &metadata) < 0 && errno == ENOENT;
}

bool removeLibraryFile(const QString &path, QString &error) {
    if (pathAbsent(path)) {
        return true;
    }
    if (!isRegularFile(path)) {
        error = path + ": expected a regular library";
        return false;
    }
    if (unlink(nativePath(path).constData()) != 0) {
        error = path + ": " + systemError();
        return false;
    }
    syncDirectory(QFileInfo(path).absolutePath());
    return true;
}
} // namespace

QString ModStore::failsafe(const QString &file) const {
    for (const QString &path : heldPaths(plugins_, file)) {
        if (isRegularFile(path)) {
            return path;
        }
    }
    return {};
}

// Prefer the installed version if an installer left an older failsafe behind.
// Keep that source until the backup is verified and every stale copy is gone.
QString ModStore::saveAndRemoveLibrary(const QString &file, QString &error) {
    const QString live = plugins_ + "/" + file;
    QStringList paths = heldPaths(plugins_, file);
    paths.append(live);
    const QString source = pathAbsent(live) ? failsafe(file) : live;
    if (source.isEmpty()) {
        for (const QString &path : paths) {
            if (!pathAbsent(path)) {
                error = path + ": expected a regular library";
                return {};
            }
        }
        const Mod *mod = find(file);
        const QString saved = savedLibraryPath(file);
        const QString hash = hashFile(saved, error);
        if (!mod || hash.isEmpty() || hash != mod->hash) {
            error = saved + ": saved copy could not be verified";
            return {};
        }
        return hash;
    }
    const QString hash = hashFile(source, error);
    if (hash.isEmpty() || !refreshSavedLibrary(file, source, hash, error)) {
        return {};
    }
    paths.removeAll(source);
    paths.append(source);
    for (const QString &path : paths) {
        if (!removeLibraryFile(path, error)) {
            return {};
        }
    }
    return hash;
}

Mod *ModStore::find(const QString &file) {
    for (auto &mod : mods_) {
        if (mod.file == file) {
            return &mod;
        }
    }
    return nullptr;
}

// Discovery can append and reallocate the mod list. Use this reference only
// until the next call which adds a mod; do not retain it in the UI.
Mod &ModStore::ensureMod(const QString &filename) {
    if (Mod *mod = find(filename)) {
        return *mod;
    }
    mods_.append(Mod(filename, modDisplayName(filename)));
    return mods_.last();
}

// Keep saved bytes current for both startup discovery and session rescans.
// The caller decides how to report a failed backup and still observes the file.
bool ModStore::refreshSavedLibrary(const QString &file,
                                   const QString &path,
                                   const QString &hash,
                                   QString &error) {
    const QString savedPath = savedLibraryPath(file);
    QString ignored;
    if (hashFile(savedPath, ignored) != hash && !copyFile(path, savedPath, hash, error)) {
        return false;
    }
    return recordChecksum(savedPath, hash, error);
}

// --- state snapshots

// Loading happens once at startup. Rescans preserve the session's baseline
// rather than rereading the previous boot's state.
void ModStore::loadState(StartReport &report) {
    const LoadedModState loaded = loadModState(storage_ + "/state.json", self_);
    mods_ = loaded.state.mods;
    lastFirmware_ = loaded.state.firmware;
    fresh_ = loaded.fresh;
    stateWritable_ = loaded.writable;
    if (!loaded.error.isEmpty()) {
        report.errors << loaded.error;
    }
}

bool ModStore::saveState(QString &error) {
    if (!stateWritable_) {
        error = "Could not preserve the damaged state file. Restart after correcting the storage error.";
        return false;
    }
    SavedModState state;
    state.mods = mods_;
    state.firmware = lastFirmware_;
    return saveModState(storage_ + "/state.json", state, error);
}

// --- startup recovery

StartReport ModStore::start() {
    StartReport report;
    QString error;

    if (!QDir().mkpath(storage_ + "/mods")) {
        report.errors << "Could not create " + storage_ + "/mods";
    }
    loadState(report);

    discoverStartupLibraries(report);
    discoverSavedLibraries(report);
    changed_ = !lastFirmware_.isEmpty() && !firmware_.isEmpty() && lastFirmware_ != firmware_;
    restoreMissingLibraries(report);
    forgetMissingCopies();
    sortMods();

    if (!firmware_.isEmpty()) {
        lastFirmware_ = firmware_;
    }
    fresh_ = false;
    if (stateWritable_ && !saveState(error)) {
        report.errors << error;
    }
    return report;
}

// Include both NickelHook failsafe locations when scanning installed files.
QStringList ModStore::candidateLibraries() const {
    QStringList candidates = QDir(plugins_).entryList(
        {"*.so"}, QDir::Files | QDir::NoSymLinks | QDir::Hidden, QDir::Name);
    for (const QString &folder : {plugins_, QFileInfo(plugins_).absolutePath()}) {
        for (const QString &name : QDir(folder).entryList(
                 {"*.so.failsafe"}, QDir::Files | QDir::NoSymLinks | QDir::Hidden)) {
            candidates << name.left(name.size() - 9);
        }
    }
    candidates.removeDuplicates();
    return candidates;
}

QStringList ModStore::loadedLibraries() const {
    return loadedProbe_ ? loadedProbe_() : loadedLibrariesIn(plugins_);
}

bool ModStore::isLoaded(const QString &file) const {
    return loadedProbe_ ? loadedProbe_().contains(file) : libraryIsLoaded(plugins_ + "/" + file);
}

QString ModStore::savedLibraryPath(const QString &filename) const {
    return storage_ + "/mods/" + filename;
}

void ModStore::discoverStartupLibraries(StartReport &report) {
    QStringList candidates = candidateLibraries() + loadedLibraries();
    candidates.removeDuplicates();
    for (const auto &filename : candidates) {
        recordStartupLibrary(filename, report);
    }
}

// A legacy backup can acquire its own checksum while state.json is intact.
// Without either checksum we can offer removal but cannot restore its bytes.
void ModStore::discoverSavedLibraries(StartReport &report) {
    const QDir saved(storage_ + "/mods");
    for (const QString &file : saved.entryList({"*.so"}, QDir::Files | QDir::NoSymLinks)) {
        if (!validModFilename(file) || isStockLibrary(file) || file == self_) {
            continue;
        }
        Mod &mod = ensureMod(file);
        if (mod.loaded || mod.parked) {
            continue;
        }
        const QString path = saved.filePath(file);
        const QString checksum = savedChecksum(path + ".sha256");
        if (!mod.hash.isEmpty() && mod.hash == checksum) {
            continue; // Activation and packaging verify bytes again before use.
        }
        QString error;
        const QString hash = hashFile(path, error);
        if (hash.isEmpty()) {
            report.errors << error;
        } else if (hash == checksum && mod.hash != hash) {
            // A disable can save a newer version before its state write fails.
            // Keep the verified version off, even across a firmware change.
            observe(mod, path, hash);
            mod.enabled = false;
            mod.note = "Recovered saved copy. Turn it on to use it again.";
        } else if (mod.hash.isEmpty()) {
            mod.enabled = false;
            mod.note = "Saved copy could not be verified. Reinstall the mod to use it.";
        } else if (mod.hash == hash && !recordChecksum(path, hash, error)) {
            report.errors << error;
        }
    }
}

// Record installed bytes even if the backup fails, and report that error.
// A live file counts as loaded because Qt may visit it later in this startup.
// A held file counts only when this process already has the library loaded.
bool ModStore::recordStartupLibrary(const QString &file, StartReport &report) {
    QString error;
    if (!validModFilename(file) || isStockLibrary(file) || file == self_) {
        return false;
    }
    QString path = plugins_ + "/" + file;
    // A failsafe that holds a library this process loaded is NickelHook
    // at work in this start. Otherwise the library was parked earlier.
    bool parked = false;
    if (!isRegularFile(path)) {
        path = failsafe(file);
        if (path.isEmpty()) {
            if (!isLoaded(file)) {
                return false;
            }
            // The library is loaded in this process, but its own bootstrap or
            // failsafe moved the file to a custom path during startup. Keep it
            // enabled and loaded; rescan will refresh its backup once the file
            // returns to the plugin folder.
            Mod &mod = ensureMod(file);
            mod.waitingForStartupFile = true;
            return recordStartupStatus(mod, false, report);
        }
        parked = !isLoaded(file);
    }
    const QString hash = hashFile(path, error);
    if (hash.isEmpty()) {
        report.errors << error;
        return false;
    }
    Mod &mod = ensureMod(file);
    if (!refreshSavedLibrary(mod.file, path, hash, error)) {
        report.errors << error;
    }
    observe(mod, path, hash);
    return recordStartupStatus(mod, parked, report);
}

// The plugin folder establishes the startup baseline even if Qt has not yet
// loaded a library. A parked failsafe has no active mod and stays disabled.
bool ModStore::recordStartupStatus(Mod &mod, bool parked, StartReport &report) {
    if (parked) {
        mod.enabled = false;
        mod.loaded = false;
        mod.parked = true;
        mod.note = "It may be broken or not work with this firmware.";
        report.parked << mod.file;
        return false;
    }
    mod.note.clear();
    mod.enabled = true;
    mod.loaded = true;
    return true;
}

// Firmware 5.x/6.x can replace the whole system partition. Restore missing
// enabled mods only after such a firmware change; other removals stay off.
void ModStore::restoreMissingLibraries(StartReport &report) {
    QString error;
    const bool updated = putBack_ && changed_;
    for (auto &mod : mods_) {
        if (mod.loaded || !mod.enabled) {
            continue;
        }
        if (!updated) {
            mod.enabled = false;
            mod.note = "Removed outside Manage Mods. Turn it on to put the kept copy back.";
            report.removedOutside << mod.file;
        } else if (!pathAbsent(plugins_ + "/" + mod.file) ||
                   !pathAbsent(heldPaths(plugins_, mod.file).first()) ||
                   !pathAbsent(heldPaths(plugins_, mod.file).last())) {
            mod.enabled = false;
            mod.note = "Existing library could not be checked. Left in place.";
            report.errors << mod.file + ": " + mod.note;
        } else if (copyFile(savedLibraryPath(mod.file),
                            plugins_ + "/" + mod.file,
                            mod.hash,
                            error,
                            QFileInfo(plugins_).absolutePath(), true)) {
            mod.note = "Put back after the firmware update.";
            report.restored << mod.file;
        } else {
            mod.enabled = false;
            mod.note = "Could not be put back after the firmware update.";
            report.errors << error;
        }
    }
}

void ModStore::forgetMissingCopies() {
    mods_.erase(std::remove_if(mods_.begin(),
                               mods_.end(),
                               [&](const Mod &mod) {
                                   return !mod.loaded && !mod.enabled && !mod.parked &&
                                          !isRegularFile(savedLibraryPath(mod.file));
                               }),
                mods_.end());
}

void ModStore::sortMods() {
    std::sort(mods_.begin(), mods_.end(), [](const Mod &a, const Mod &b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
}

// --- session changes

void ModStore::observe(Mod &mod, const QString &path, const QString &hash) {
    // An unchanged hash keeps the install date. On first setup, the time
    // when an existing mod was installed is unknown, so leave it unset.
    struct stat st;
    if (!lstat(nativePath(path).constData(), &st)) {
        mod.built = qint64(st.st_mtime);
    }
    if (mod.hash != hash && !(fresh_ && mod.hash.isEmpty())) {
        mod.added = QDateTime::currentMSecsSinceEpoch() / 1000;
    }
    mod.hash = hash;
}

void ModStore::rescan() {
    const QStringList candidates = candidateLibraries();
    for (const auto &filename : candidates) {
        rescanLibrary(filename);
    }
    recordRemovedLibraries(candidates);
    for (auto it = selections_.begin(); it != selections_.end();) {
        const Mod *mod = find(it.key());
        it = (!mod || mod->enabled == it.value()) ? selections_.erase(it) : ++it;
    }
    sortMods();

    QString error;
    saveState(error);
}

// A rescan observes installers and completed failsafes without changing the
// startup baseline of known mods. Newly discovered mods use the linker state.
void ModStore::rescanLibrary(const QString &file) {
    QString error;
    if (!validModFilename(file) || isStockLibrary(file) || file == self_) {
        return;
    }
    QString path = plugins_ + "/" + file;
    const bool held = !isRegularFile(path);
    if (held) {
        path = failsafe(file);
    }
    if (path.isEmpty()) {
        return;
    }
    const QString hash = hashFile(path, error);
    if (hash.isEmpty()) {
        return;
    }
    Mod *mod = find(file);
    if (!mod) {
        // A library that appeared during this session loads at the next start.
        mods_.append(Mod(file, modDisplayName(file)));
        mod = &mods_.last();
        mod->loaded = isLoaded(file);
    } else if (isLoaded(file)) {
        mod->loaded = true;
    }
    refreshSavedLibrary(mod->file, path, hash, error);
    observe(*mod, path, hash);
    mod->waitingForStartupFile = false;
    recordRescanStatus(*mod, held);
}

// Preserve loaded during rescans so completed failsafes and external installers
// update the desired state without losing pending restart changes.
void ModStore::recordRescanStatus(Mod &mod, bool held) {
    if (held && !isLoaded(mod.file)) {
        mod.enabled = false;
        mod.parked = true;
        mod.note = "It may be broken or not work with this firmware.";
        return;
    }
    if (!mod.enabled || mod.parked) {
        mod.note.clear();
    }
    mod.enabled = true;
    mod.parked = false;
}

// Missing enabled libraries were removed during this session. Keep their
// saved copies so the user can turn them on again.
void ModStore::recordRemovedLibraries(const QStringList &candidates) {
    for (auto &mod : mods_) {
        if (!mod.enabled || candidates.contains(mod.file)) {
            continue;
        }
        if (mod.waitingForStartupFile && isLoaded(mod.file)) {
            continue;
        }
        mod.waitingForStartupFile = false;
        mod.enabled = false;
        mod.note = "Removed outside Manage Mods. Turn it on to put the kept copy back.";
    }
}

void ModStore::selectEnabled(const QString &file, bool enabled) {
    const Mod *mod = find(file);
    if (!mod || mod->enabled == enabled) {
        selections_.remove(file);
    } else {
        selections_.insert(file, enabled);
    }
}

bool ModStore::selectedEnabled(const Mod &mod) const {
    return selections_.value(mod.file, mod.enabled);
}

bool ModStore::applySelections(QString &error) {
    while (!selections_.isEmpty()) {
        auto edit = selections_.begin();
        if (!setEnabled(edit.key(), edit.value(), error)) {
            return false;
        }
        selections_.erase(edit);
    }
    return true;
}

bool ModStore::setEnabled(const QString &filename, bool enabled, QString &error) {
    if (!stateWritable_) {
        error = "Correct the damaged state file and restart before changing mods.";
        return false;
    }
    Mod *mod = find(filename);
    if (!mod) {
        error = filename + " is not a known mod.";
        return false;
    }

    if (enabled) {
        if (!restoreLibrary(*mod, error)) {
            return false;
        }
    } else {
        const QString hash = saveAndRemoveLibrary(filename, error);
        if (hash.isEmpty()) {
            return false;
        }
        mod->hash = hash;
    }

    recordEnabledState(*mod, enabled);
    return saveState(error);
}

// Prefer the failsafe's actual bytes over an older saved copy. Copy them to
// storage before moving the held file back. A regular installed file needs
// no restoration. Completed copies remain if publishing the held file fails.
bool ModStore::restoreLibrary(Mod &mod, QString &error) {
    const QString installedPath = plugins_ + "/" + mod.file;
    const QString savedPath = savedLibraryPath(mod.file);
    if (isRegularFile(installedPath)) {
        const QString hash = hashFile(installedPath, error);
        if (hash.isEmpty() || !refreshSavedLibrary(mod.file, installedPath, hash, error)) {
            return false;
        }
        observe(mod, installedPath, hash);
        for (const QString &path : heldPaths(plugins_, mod.file)) {
            if (!removeLibraryFile(path, error)) {
                return false;
            }
        }
        return true;
    }
    if (!pathAbsent(installedPath)) {
        error = installedPath + ": existing file cannot be replaced";
        return false;
    }

    const QString heldPath = failsafe(mod.file);
    if (heldPath.isEmpty()) {
        if (mod.hash.isEmpty()) {
            error = mod.file + ": saved copy has no recorded checksum. Reinstall the mod.";
            return false;
        }
        return copyFile(
            savedPath, installedPath, mod.hash, error, QFileInfo(plugins_).absolutePath(), true);
    }

    const QString hash = hashFile(heldPath, error);
    if (hash.isEmpty()) {
        return false;
    }
    if (!refreshSavedLibrary(mod.file, heldPath, hash, error)) {
        return false;
    }
    for (const QString &path : heldPaths(plugins_, mod.file)) {
        if (path != heldPath && !removeLibraryFile(path, error)) {
            return false;
        }
    }
    if (link(nativePath(heldPath).constData(), nativePath(installedPath).constData()) != 0) {
        error = installedPath + ": " + systemError();
        return false;
    }

    if (!removeLibraryFile(heldPath, error)) {
        return false;
    }
    syncDirectory(plugins_);
    mod.hash = hash;
    return true;
}

// Record the selection only after the file operation succeeds.
// Toggling cannot unload a library, so loaded remains the startup baseline.
void ModStore::recordEnabledState(Mod &mod, bool enabled) {
    mod.enabled = enabled;
    mod.waitingForStartupFile = false;
    mod.parked = false;
    mod.note.clear();
}

bool ModStore::removeDisabled(const QString &file, QString &error) {
    if (!stateWritable_) {
        error = "Correct the damaged state file and restart before removing mods.";
        return false;
    }
    Mod *mod = find(file);
    const QString live = plugins_ + "/" + file;
    if (!mod || selectedEnabled(*mod) || mod->enabled || mod->loaded || !pathAbsent(live) || isLoaded(file)) {
        error = file + ": only an inactive, disabled mod can be removed";
        return false;
    }

    QStringList paths = heldPaths(plugins_, file);
    paths.append(savedLibraryPath(file) + ".sha256");
    paths.append(savedLibraryPath(file));
    for (const QString &path : paths) {
        if (!removeLibraryFile(path, error)) {
            return false;
        }
    }

    const int index = int(mod - mods_.data());
    const Mod removed = *mod;
    mods_.remove(index);
    if (!saveState(error)) {
        mods_.insert(index, removed);
        return false;
    }
    return true;
}

bool ModStore::keptOn(QStringList &paths, QString &error) const {
    paths.clear();
    QStringList verified;
    for (const auto &mod : mods_) {
        if (mod.enabled) {
            const QString live = plugins_ + "/" + mod.file;
            QString installed = pathAbsent(live) ? QString() : live;
            for (const QString &held : heldPaths(plugins_, mod.file)) {
                if (pathAbsent(held)) {
                    continue;
                }
                if (!installed.isEmpty()) {
                    error = mod.file + ": multiple installed or failsafe files remain";
                    return false;
                }
                // Prepare the package while a running mod protects startup.
                // The shutdown hook requires it to have returned to live.
                if (!isLoaded(mod.file)) {
                    error = mod.file + ": failsafe still holds an inactive library";
                    return false;
                }
                installed = held;
            }
            if (installed.isEmpty() || hashFile(installed, error) != mod.hash) {
                error = mod.file + ": installed library could not be verified";
                return false;
            }
            const QString path = savedLibraryPath(mod.file);
            const QString hash = hashFile(path, error);
            if (hash.isEmpty()) {
                return false;
            }
            if (hash != mod.hash) {
                error = path + ": saved copy does not match the installed library";
                return false;
            }
            verified << path;
        }
    }
    paths = verified;
    return true;
}

qint64 ModStore::librarySize(const QString &file) const {
    for (const QString &path : {plugins_ + "/" + file, failsafe(file), savedLibraryPath(file)}) {
        if (!path.isEmpty() && isRegularFile(path)) {
            return QFileInfo(path).size();
        }
    }
    return -1;
}

int ModStore::pendingChanges() const {
    return int(std::count_if(mods_.begin(), mods_.end(), [this](const Mod &mod) {
        return selections_.contains(mod.file) || mod.enabled != mod.loaded;
    }));
}
} // namespace NickelModManager
