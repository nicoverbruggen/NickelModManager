// Checks the store's file and state rules in temporary folders.
#include "mods/store.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <cstdlib>
#include <utime.h>

namespace {
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); ++failures; } } while (0)

struct Device {
    QTemporaryDir root;
    QString plugins() const { return root.path() + "/imageformats"; }
    QString storage() const { return root.path() + "/onboard/.adds/nickel-mod-manager"; }
    Device() { QDir().mkpath(plugins()); write(plugins() + "/libnickelmm.so", "loader"); }
    static void write(const QString &path, const QByteArray &bytes) {
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) std::abort();
    }
    static QByteArray read(const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
    bool live(const QString &file) const { return QFile::exists(plugins() + "/" + file); }
    bool kept(const QString &file) const { return QFile::exists(storage() + "/mods/" + file); }
    NickelModManager::ModStore store(const QString &firmware = "rev-1", bool putBack = true,
                                     std::function<QStringList()> loadedProbe = {}) const {
        return NickelModManager::ModStore(plugins(), storage(), "libnickelmm.so", firmware, putBack,
                                          std::move(loadedProbe));
    }
};
const NickelModManager::Mod *find(const NickelModManager::ModStore &store, const QString &file) {
    for (const auto &mod : store.mods())
        if (mod.file == file) return &mod;
    return nullptr;
}

void firstStartAndToggles() {
    Device device;
    device.write(device.plugins() + "/libnm.so", "menu");
    device.write(device.plugins() + "/libprobe.so", "probe");
    device.write(device.plugins() + "/libkimg.so", "Kobo's own image plugin");
    auto first = device.store();
    const auto report = first.start();
    CHECK(report.errors.isEmpty());
    CHECK(first.mods().size() == 2 && !find(first, "libkimg.so"));
    CHECK(!device.kept("libkimg.so"));
    CHECK(!find(first, "libnickelmm.so"));
    CHECK(find(first, "libnm.so")->name == "NickelMenu" && find(first, "libprobe.so")->name == "probe");
    CHECK(device.kept("libnm.so") && device.kept("libprobe.so"));
    CHECK(first.pendingChanges() == 0);

    QString error;
    CHECK(first.setEnabled("libprobe.so", false, error));
    CHECK(!device.live("libprobe.so") && device.kept("libprobe.so"));
    // The size comes from the installed library, or from the saved copy when off.
    CHECK(first.librarySize("libnm.so") == 4 && first.librarySize("libprobe.so") == 5);
    CHECK(first.librarySize("libmissing.so") == -1);
    CHECK(first.pendingChanges() == 1);
    // Undoing the change in the same session leaves nothing waiting.
    CHECK(first.setEnabled("libprobe.so", true, error));
    CHECK(device.live("libprobe.so") && first.pendingChanges() == 0);
    CHECK(first.setEnabled("libprobe.so", false, error));

    auto second = device.store();
    second.start();
    CHECK(!find(second, "libprobe.so")->enabled && !find(second, "libprobe.so")->loaded);
    CHECK(find(second, "libprobe.so")->note.isEmpty());
    CHECK(second.pendingChanges() == 0);
    CHECK(second.setEnabled("libprobe.so", true, error));
    CHECK(device.read(device.plugins() + "/libprobe.so") == "probe");

    // A mod turned on loads at the next start.
    auto third = device.store();
    third.start();
    CHECK(find(third, "libprobe.so")->loaded && third.pendingChanges() == 0);
}

void selectionsWaitForRestart() {
    Device device;
    const QString a = "liba.so";
    const QString b = "libb.so";
    device.write(device.plugins() + "/" + a, "a");
    device.write(device.plugins() + "/" + b, "b");

    auto store = device.store();
    store.start();
    QString error;
    CHECK(store.setEnabled(b, false, error));
    store = device.store();
    store.start();

    const auto before = device.read(device.storage() + "/state.json");
    store.selectEnabled(a, false);
    store.selectEnabled(b, true);
    CHECK(store.pendingChanges() == 2);
    CHECK(device.live(a) && !device.live(b));
    CHECK(device.read(device.storage() + "/state.json") == before);
    CHECK(!store.removeDisabled(b, error));

    store.rescan();
    CHECK(!store.selectedEnabled(*find(store, a)) && store.selectedEnabled(*find(store, b)));
    store.selectEnabled(a, true);
    store.selectEnabled(b, false);
    CHECK(store.pendingChanges() == 0);
    CHECK(store.applySelections(error) && device.live(a) && !device.live(b));

    store.selectEnabled(a, false);
    store.selectEnabled(b, true);
    device.write(device.storage() + "/mods/" + b, "damaged");
    CHECK(!store.applySelections(error));
    CHECK(!device.live(a) && !device.live(b));
    CHECK(store.selectedEnabled(*find(store, b)));
    device.write(device.storage() + "/mods/" + b, "b");
    CHECK(store.applySelections(error));
    CHECK(!device.live(a) && device.live(b));
    auto restarted = device.store();
    restarted.start();
    CHECK(!find(restarted, a)->loaded && find(restarted, b)->loaded);
    CHECK(restarted.pendingChanges() == 0);
}

void removedOutsideAndUpdatedByInstaller() {
    Device device;
    device.write(device.plugins() + "/libnm.so", "menu 1");
    device.store().start();
    // Its own installer replaces it: the copy follows.
    device.write(device.plugins() + "/libnm.so", "menu 2");
    device.store().start();
    CHECK(device.read(device.storage() + "/mods/libnm.so") == "menu 2");
    // Something else removes it while the firmware stays the same, such as
    // a failsafe. The loader does not put it back.
    QFile::remove(device.plugins() + "/libnm.so");
    auto store = device.store();
    const auto report = store.start();
    CHECK(report.removedOutside == QStringList{"libnm.so"});
    CHECK(!device.live("libnm.so") && device.kept("libnm.so"));
    CHECK(!find(store, "libnm.so")->enabled && !find(store, "libnm.so")->note.isEmpty());
    auto later = device.store();
    CHECK(later.start().removedOutside.isEmpty());
    // An installer that puts it back turns it on again.
    device.write(device.plugins() + "/libnm.so", "menu 3");
    auto reinstalled = device.store();
    reinstalled.start();
    CHECK(find(reinstalled, "libnm.so")->enabled && find(reinstalled, "libnm.so")->note.isEmpty());
}

void forgetDisabledMod() {
    Device device;
    device.write(device.plugins() + "/libnm.so", "menu");
    device.write(device.plugins() + "/libother.so", "other");
    auto active = device.store();
    active.start();
    QString error;
    CHECK(!active.removeDisabled("libnm.so", error));
    CHECK(active.setEnabled("libnm.so", false, error));
    CHECK(!active.removeDisabled("libnm.so", error)); // It is still loaded this session.
    CHECK(device.kept("libnm.so"));

    auto store = device.store();
    store.start();
    const QString installed = device.plugins() + "/libnm.so";
    device.write(installed, "reinstalled");
    CHECK(!store.removeDisabled("libnm.so", error));
    CHECK(device.kept("libnm.so"));
    CHECK(QFile::remove(installed));
    const QString settings = device.root.path() + "/onboard/.adds/settings-to-keep";
    device.write(settings, "user settings");
    CHECK(store.removeDisabled("libnm.so", error));
    CHECK(!find(store, "libnm.so") && !device.kept("libnm.so"));
    CHECK(find(store, "libother.so") && device.live("libother.so") && device.kept("libother.so"));
    CHECK(device.read(settings) == "user settings");
    store.rescan();
    CHECK(!find(store, "libnm.so"));
    auto restarted = device.store("rev-2");
    CHECK(restarted.start().restored.isEmpty());
    CHECK(!find(restarted, "libnm.so"));
    CHECK(!store.removeDisabled("../libother.so", error));
    CHECK(!store.removeDisabled("libnickelmm.so", error));

    // Reinstallation is still discovered normally after Forget.
    device.write(device.plugins() + "/libnm.so", "new install");
    restarted.rescan();
    CHECK(find(restarted, "libnm.so") && device.kept("libnm.so"));
}

void forgetFailure() {
    Device device;
    device.write(device.plugins() + "/libnm.so", "menu");
    auto active = device.store();
    active.start();
    QString error;
    CHECK(active.setEnabled("libnm.so", false, error));
    auto store = device.store();
    store.start();
    const QString state = device.storage() + "/state.json";
    CHECK(QFile::remove(state));
    CHECK(QDir().mkdir(state)); // An unwritable state destination, even as root.
    CHECK(!store.removeDisabled("libnm.so", error));
    CHECK(find(store, "libnm.so") && !device.kept("libnm.so"));
    CHECK(QDir().rmdir(state));
    CHECK(store.removeDisabled("libnm.so", error)); // Retry works when the copy is gone.
    CHECK(!find(store, "libnm.so"));
}

void firmwareUpdate() {
    Device device;
    device.write(device.plugins() + "/libnm.so", "menu");
    device.write(device.plugins() + "/libprobe.so", "probe");
    {
        auto store = device.store("rev-1");
        store.start();
        QString error;
        CHECK(store.setEnabled("libprobe.so", false, error));
    }
    // A full update writes a new system partition: the plugin folder is
    // empty and the loader comes back through its own package.
    QDir(device.plugins()).removeRecursively();
    QDir().mkpath(device.plugins());
    device.write(device.plugins() + "/libnickelmm.so", "loader");
    auto restored = device.store("rev-2");
    const auto report = restored.start();
    CHECK(report.restored == QStringList{"libnm.so"});
    CHECK(device.read(device.plugins() + "/libnm.so") == "menu");
    CHECK(!device.live("libprobe.so"));
    CHECK(restored.pendingChanges() == 1);
    // The next start loads it, and nothing waits any more.
    auto next = device.store("rev-2");
    next.start();
    CHECK(find(next, "libnm.so")->loaded && find(next, "libnm.so")->enabled);
    CHECK(next.pendingChanges() == 0);
}

// Firmware 4.x updates keep the plugin folder, so a mod missing after one
// was removed on purpose and stays off.
void firmwareUpdateWithoutPutBack() {
    Device device;
    device.write(device.plugins() + "/libnm.so", "menu");
    device.store("rev-1", false).start();
    QFile::remove(device.plugins() + "/libnm.so");
    auto store = device.store("rev-2", false);
    const auto report = store.start();
    CHECK(report.restored.isEmpty() && report.removedOutside == QStringList{"libnm.so"});
    CHECK(!device.live("libnm.so") && device.kept("libnm.so"));
    CHECK(!find(store, "libnm.so")->enabled && store.pendingChanges() == 0);
}

// NickelHook's failsafe holds a library that Nickel stopped on: upstream in
// place as <file>.failsafe, the Qt 6 port one folder up.
void failsafe() {
    for (const bool up : {false, true}) {
        Device device;
        const QString held = (up ? device.root.path() : device.plugins()) + "/libnm.so.failsafe";
        device.write(device.plugins() + "/libnm.so", "menu");
        device.store().start();
        QFile::rename(device.plugins() + "/libnm.so", held);
        auto store = device.store();
        const auto report = store.start();
        CHECK(report.parked == QStringList{"libnm.so"} && report.removedOutside.isEmpty());
        CHECK(!find(store, "libnm.so")->enabled && find(store, "libnm.so")->parked);
        CHECK(!find(store, "libnm.so")->note.isEmpty() && store.pendingChanges() == 0);
        QString error;
        CHECK(store.setEnabled("libnm.so", true, error));
        CHECK(device.read(device.plugins() + "/libnm.so") == "menu" && !QFile::exists(held));
        CHECK(store.pendingChanges() == 1);

        // A library the failsafe holds that the loader never saw is listed too.
        Device fresh;
        const QString parked = (up ? fresh.root.path() : fresh.plugins()) + "/libother.so.failsafe";
        fresh.write(parked, "other");
        auto first = fresh.store();
        CHECK(first.start().parked == QStringList{"libother.so"} && fresh.kept("libother.so"));

        // Turning off removes the library from both places, so a failsafe
        // that restores it later finds nothing.
        Device both;
        both.write(both.plugins() + "/libnm.so", "menu");
        auto on = both.store();
        on.start();
        both.write((up ? both.root.path() : both.plugins()) + "/libnm.so.failsafe", "menu");
        CHECK(on.setEnabled("libnm.so", false, error));
        CHECK(!both.live("libnm.so") && on.failsafe("libnm.so").isEmpty() && both.kept("libnm.so"));
    }
}

// Opening the manager reads the folders again.
void rescan() {
    Device device;
    device.write(device.plugins() + "/libnm.so", "menu");
    device.write(device.plugins() + "/libprobe.so", "probe");
    auto store = device.store("rev-1", true, [] { return QStringList{"libprobe.so"}; });
    store.start();
    device.write(device.plugins() + "/libnew.so", "new");
    QFile::remove(device.plugins() + "/libprobe.so");
    QFile::rename(device.plugins() + "/libnm.so", device.plugins() + "/libnm.so.failsafe");
    store.rescan();
    CHECK(find(store, "libnew.so") && find(store, "libnew.so")->enabled && !find(store, "libnew.so")->loaded);
    CHECK(device.kept("libnew.so"));
    CHECK(!find(store, "libprobe.so")->enabled && !find(store, "libprobe.so")->note.isEmpty());
    CHECK(find(store, "libprobe.so")->loaded);
    QStringList kept;
    QString error;
    CHECK(store.keptOn(kept, error));
    CHECK(kept == QStringList{device.storage() + "/mods/libnew.so"});
    CHECK(find(store, "libnm.so")->parked && !find(store, "libnm.so")->enabled);
    // The failsafe puts it back.
    QFile::rename(device.plugins() + "/libnm.so.failsafe", device.plugins() + "/libnm.so");
    store.rescan();
    CHECK(find(store, "libnm.so")->enabled && !find(store, "libnm.so")->parked && find(store, "libnm.so")->note.isEmpty());
    CHECK(store.pendingChanges() == 2);
}

void setTime(const QString &path, long seconds) {
    struct utimbuf times = {seconds, seconds};
    if (utime(QFile::encodeName(path).constData(), &times)) std::abort();
}
qint64 timeOf(const QString &path) { return QFileInfo(path).lastModified().toMSecsSinceEpoch() / 1000; }

// The build date is the library's modification time, kept through every
// copy. The install date is when the loader first saw the bytes.
void dates() {
    Device device;
    device.write(device.plugins() + "/libnm.so", "menu");
    setTime(device.plugins() + "/libnm.so", 1700000000);
    {
        auto store = device.store();
        store.start();
        CHECK(find(store, "libnm.so")->built == 1700000000 && find(store, "libnm.so")->added == 0);
        CHECK(timeOf(device.storage() + "/mods/libnm.so") == 1700000000);
        QString error;
        CHECK(store.setEnabled("libnm.so", false, error) && store.setEnabled("libnm.so", true, error));
        CHECK(timeOf(device.plugins() + "/libnm.so") == 1700000000);
    }
    device.write(device.plugins() + "/libnew.so", "new");
    setTime(device.plugins() + "/libnew.so", 1710000000);
    auto store = device.store();
    store.start();
    CHECK(find(store, "libnm.so")->added == 0);
    CHECK(find(store, "libnew.so")->built == 1710000000 && find(store, "libnew.so")->added > 1710000000);
    device.write(device.plugins() + "/libnm.so", "menu 2");
    auto updated = device.store();
    updated.start();
    CHECK(find(updated, "libnm.so")->added > 1710000000);
    // A mod that is off keeps its dates from state.json.
    QString error;
    CHECK(updated.setEnabled("libnew.so", false, error));
    auto later = device.store();
    later.start();
    CHECK(find(later, "libnew.so")->built == 1710000000 && find(later, "libnew.so")->added > 1710000000);
}

void backupIntegrityAndRemoval() {
    Device device;
    const QString file = "libprobe.so";
    const QString live = device.plugins() + "/" + file;
    const QString held = live + ".failsafe";
    const QString parentHeld = device.root.path() + "/" + file + ".failsafe";
    const QString saved = device.storage() + "/mods/" + file;
    device.write(live, "installed");
    auto store = device.store();
    store.start();
    QString error;
    QStringList paths;
    CHECK(!store.removeDisabled(file, error));
    device.write(saved, "damaged");
    CHECK(!store.keptOn(paths, error) && paths.isEmpty());
    store.rescan();
    CHECK(store.keptOn(paths, error) && paths == QStringList{saved});
    device.write(held, "old");
    device.write(parentHeld, "older");
    CHECK(!store.keptOn(paths, error) && paths.isEmpty());
    CHECK(store.setEnabled(file, false, error));
    CHECK(!QFile::exists(held) && !QFile::exists(parentHeld));
    CHECK(device.read(saved) == "installed");
    CHECK(!store.removeDisabled(file, error));
    CHECK(store.setEnabled(file, true, error));
    CHECK(device.read(live) == "installed");

    CHECK(QFile::rename(live, held));
    auto parked = device.store();
    CHECK(parked.start().parked == QStringList{file});
    device.write(parentHeld, "old");
    device.write(live, "externally installed");
    CHECK(!parked.removeDisabled(file, error) && device.read(live) == "externally installed");
    CHECK(QFile::remove(live));
    CHECK(parked.removeDisabled(file, error));
    CHECK(!QFile::exists(held) && !QFile::exists(parentHeld) && !device.kept(file));
    CHECK(!find(parked, file));
    auto next = device.store();
    next.start();
    CHECK(!find(next, file));
}

void legacyAndRecoveredBackup() {
    Device device;
    const QString file = "libprobe.so";
    const QString live = device.plugins() + "/" + file;
    const QString digest = device.storage() + "/mods/" + file + ".sha256";
    device.write(live, "original");
    auto store = device.store();
    store.start();
    QString error;
    CHECK(store.setEnabled(file, false, error));
    CHECK(QFile::remove(digest)); // v0.3 stored the digest only in state.json.
    auto legacy = device.store();
    CHECK(legacy.start().errors.isEmpty());
    CHECK(legacy.setEnabled(file, true, error) && device.read(live) == "original");
    CHECK(legacy.setEnabled(file, false, error));
    CHECK(QFile::exists(digest));
    device.write(device.storage() + "/state.json", "{");
    auto recovered = device.store();
    CHECK(!recovered.start().errors.isEmpty());
    CHECK(recovered.setEnabled(file, true, error) && device.read(live) == "original");
}

void interruptedStateSaveAfterDisable() {
    Device device;
    const QString file = "libprobe.so";
    const QString live = device.plugins() + "/" + file;
    const QString state = device.storage() + "/state.json";
    device.write(live, "old");
    auto store = device.store();
    store.start();
    const QByteArray oldState = device.read(state);
    device.write(live, "new");
    QString error;
    CHECK(store.setEnabled(file, false, error));
    device.write(state, oldState);
    auto updated = device.store("rev-2");
    CHECK(updated.start().restored.isEmpty());
    CHECK(!device.live(file) && find(updated, file) && !find(updated, file)->enabled);
    CHECK(updated.setEnabled(file, true, error) && device.read(live) == "new");
}

void cannotPreserveState() {
    Device device;
    const QString file = "libprobe.so";
    const QString live = device.plugins() + "/" + file;
    const QString state = device.storage() + "/state.json";
    CHECK(QDir().mkpath(state));
    device.write(live, "installed");
    auto store = device.store();
    CHECK(!store.start().errors.isEmpty());
    QString error;
    CHECK(!store.setEnabled(file, false, error) && device.live(file));
    store.rescan();
    CHECK(QFileInfo(state).isDir());
}

void interruptedDisableKeepsAuthoritativeCopy() {
    Device device;
    const QString file = "libprobe.so";
    const QString live = device.plugins() + "/" + file;
    const QString held = live + ".failsafe";
    const QString blocked = device.root.path() + "/" + file + ".failsafe";
    device.write(live, "installed");
    auto store = device.store();
    store.start();
    device.write(held, "old");
    CHECK(QDir().mkdir(blocked));
    QString error;
    CHECK(!store.setEnabled(file, false, error));
    CHECK(!QFile::exists(held) && device.read(live) == "installed");
    CHECK(find(store, file)->enabled);
    CHECK(QDir().rmdir(blocked));
    CHECK(store.setEnabled(file, false, error) && !device.live(file));
}

void orphanedLegacyBackupStaysInactive() {
    Device device;
    const QString file = "libprobe.so";
    const QString saved = device.storage() + "/mods/" + file;
    CHECK(QDir().mkpath(device.storage() + "/mods"));
    device.write(saved, "legacy copy");
    auto store = device.store();
    store.start();
    CHECK(find(store, file) && !find(store, file)->enabled);
    QString error;
    CHECK(!store.setEnabled(file, true, error));
    CHECK(!device.live(file) && !QFile::exists(saved + ".sha256"));
    CHECK(store.removeDisabled(file, error) && !device.kept(file));

    device.write(device.plugins() + "/" + file + ".failsafe", "failed");
    auto parked = device.store();
    CHECK(parked.start().parked == QStringList{file});
    CHECK(QFile::remove(saved));
    CHECK(parked.removeDisabled(file, error));
    CHECK(parked.failsafe(file).isEmpty() && !find(parked, file));
}

void existingUnmanageableFileSurvivesUpdate() {
    Device device;
    const QString file = "libprobe.so";
    const QString live = device.plugins() + "/" + file;
    device.write(live, "before update");
    device.store("rev-1").start();
    QFile large(live);
    CHECK(large.open(QIODevice::WriteOnly));
    CHECK(large.resize(33 * 1024 * 1024));
    large.close();
    auto updated = device.store("rev-2");
    const auto report = updated.start();
    CHECK(!report.errors.isEmpty() && report.restored.isEmpty());
    CHECK(QFileInfo(live).size() == 33 * 1024 * 1024);
}

void loadedBootstrapMovedOutsidePlugins() {
    Device device;
    const QString file = "libkobalt.so";
    const QString live = device.plugins() + "/" + file;
    const QString pending = device.root.path() + "/libkobalt-bootstrap.pending";
    device.write(live, "v1");
    {
        auto initial = device.store("rev-1");
        CHECK(initial.start().errors.isEmpty());
    }

    // Simulate a bootstrap that loaded from imageformats/ and renamed its file
    // to a custom pending path before ModStore::start() runs.
    CHECK(QFile::rename(live, pending));
    QStringList loaded{file};
    auto boot = device.store("rev-1", false, [&] { return loaded; });
    const auto report = boot.start();
    CHECK(report.errors.isEmpty() && report.removedOutside.isEmpty() && report.parked.isEmpty());
    CHECK(find(boot, file) && find(boot, file)->loaded && find(boot, file)->enabled && !find(boot, file)->parked);
    CHECK(boot.pendingChanges() == 0);

    // Rescanning before the bootstrap moves its file back keeps it active.
    boot.rescan();
    CHECK(find(boot, file) && find(boot, file)->loaded && find(boot, file)->enabled);
    CHECK(boot.pendingChanges() == 0);

    // Once the bootstrap restores the file (even with updated bytes), rescan
    // refreshes the saved copy and keeps the mod loaded and enabled.
    CHECK(QFile::rename(pending, live));
    device.write(live, "v2");
    boot.rescan();
    CHECK(find(boot, file) && find(boot, file)->loaded && find(boot, file)->enabled);
    CHECK(device.read(device.storage() + "/mods/" + file) == "v2");
    CHECK(boot.pendingChanges() == 0);

    // Disabling a loaded mod and rescanning preserves the pending disable.
    QString error;
    CHECK(boot.setEnabled(file, false, error));
    boot.rescan();
    CHECK(find(boot, file) && find(boot, file)->loaded && !find(boot, file)->enabled);
    CHECK(boot.pendingChanges() == 1);

    // Across a firmware upgrade, a loaded bootstrap holding its file outside
    // plugins_ must not be overwritten by restoreMissingLibraries().
    CHECK(boot.setEnabled(file, true, error));
    CHECK(QFile::rename(live, pending));
    auto upgraded = device.store("rev-2", true, [&] { return loaded; });
    const auto upgradeReport = upgraded.start();
    CHECK(upgradeReport.errors.isEmpty() && upgradeReport.restored.isEmpty());
    CHECK(!device.live(file) && QFile::exists(pending));
    CHECK(find(upgraded, file) && find(upgraded, file)->loaded && find(upgraded, file)->enabled);

    // Once the bootstrap returns its file, a later unlink is an external removal.
    CHECK(QFile::rename(pending, live));
    upgraded.rescan();
    CHECK(QFile::remove(live));
    upgraded.rescan();
    CHECK(find(upgraded, file)->loaded && !find(upgraded, file)->enabled);
}

void rescanPrunesRedundantSelections() {
    Device device;
    const QString file = "libprobe.so";
    const QString live = device.plugins() + "/" + file;
    device.write(live, "v1");
    {
        auto first = device.store();
        first.start();
        QString error;
        CHECK(first.setEnabled(file, false, error));
    }
    auto store = device.store();
    store.start();
    CHECK(!find(store, file)->enabled && !find(store, file)->loaded && store.pendingChanges() == 0);

    // Stage enabling the mod, then an external installer puts it back and removes it.
    store.selectEnabled(file, true);
    CHECK(store.pendingChanges() == 1);
    device.write(live, "v1");
    store.rescan();
    // External install satisfied the staged selection; removing it again must not
    // resurrect the stale staged selection.
    CHECK(QFile::remove(live));
    store.rescan();
    CHECK(!store.selectedEnabled(*find(store, file)));
    CHECK(store.pendingChanges() == 0);
}

void refusesChangedCopiesAndDamagedState() {
    Device device;
    device.write(device.plugins() + "/libnm.so", "menu");
    {
        auto store = device.store();
        store.start();
        QString error;
        CHECK(store.setEnabled("libnm.so", false, error));
        device.write(device.storage() + "/mods/libnm.so", "changed");
        CHECK(!store.setEnabled("libnm.so", true, error) && !error.isEmpty());
        CHECK(!device.live("libnm.so"));
        CHECK(QDir(device.plugins()).entryList(QDir::Files | QDir::Hidden).size() == 1);
    }
    device.write(device.storage() + "/state.json", "{");
    device.write(device.plugins() + "/libprobe.so", "probe");
    auto store = device.store();
    const auto report = store.start();
    CHECK(report.errors.size() == 1);
    CHECK(QFile::exists(device.storage() + "/state.json.bad"));
    CHECK(find(store, "libnm.so") && !find(store, "libnm.so")->enabled);
    QString error;
    CHECK(!store.setEnabled("libnm.so", true, error) && !device.live("libnm.so"));
    CHECK(store.removeDisabled("libnm.so", error) && !device.kept("libnm.so"));
    CHECK(find(store, "libprobe.so") && find(store, "libprobe.so")->enabled);
    CHECK(!NickelModManager::validModFilename("../libx.so") && !NickelModManager::validModFilename(".libx.so.nmm-part"));
    CHECK(NickelModManager::modDisplayName("libnickelclock.so") == "NickelClock");
    CHECK(NickelModManager::modDisplayName("libnickeladb.so") == "NickelADB");
    CHECK(NickelModManager::modDisplayName("libsomething.so") == "something" && NickelModManager::modDisplayName("other.so") == "other");
}
}

int main() {
    firstStartAndToggles();
    selectionsWaitForRestart();
    removedOutsideAndUpdatedByInstaller();
    forgetDisabledMod();
    forgetFailure();
    firmwareUpdate();
    firmwareUpdateWithoutPutBack();
    failsafe();
    rescan();
    dates();
    refusesChangedCopiesAndDamagedState();
    backupIntegrityAndRemoval();
    existingUnmanageableFileSurvivesUpdate();
    interruptedStateSaveAfterDisable();
    cannotPreserveState();
    legacyAndRecoveredBackup();
    orphanedLegacyBackupStaysInactive();
    interruptedDisableKeepsAuthoritativeCopy();
    loadedBootstrapMovedOutsidePlugins();
    rescanPrunesRedundantSelections();
    if (failures) { std::fprintf(stderr, "%d checks failed\n", failures); return 1; }
    std::puts("All store checks passed.");
    return 0;
}
