#include "package.h"
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringList>
#include <cstring>
#include <zlib.h>
#include <QCryptographicHash>

namespace NickelModManager {
namespace {
// Stream gzip output so the combined size of several libraries does not
// determine how much memory Nickel needs to prepare their restore package.
class GzipWriter {
  public:
    explicit GzipWriter(QIODevice &output) : output_(output) {}
    ~GzipWriter() {
        if (initialized_) {
            deflateEnd(&stream_);
        }
    }
    bool start() {
        initialized_ = deflateInit2(&stream_, 6, Z_DEFLATED, 15 + 16, 8,
                                    Z_DEFAULT_STRATEGY) == Z_OK;
        return initialized_;
    }
    bool append(const QByteArray &bytes, bool finish = false) {
        stream_.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(bytes.constData()));
        stream_.avail_in = bytes.size();
        do {
            unsigned char compressed[32768];
            stream_.next_out = compressed;
            stream_.avail_out = sizeof compressed;
            const int result = deflate(&stream_, finish ? Z_FINISH : Z_NO_FLUSH);
            if (result != Z_OK && result != Z_STREAM_END) {
                return false;
            }
            const int count = sizeof compressed - stream_.avail_out;
            if (output_.write(reinterpret_cast<const char *>(compressed), count) != count) {
                return false;
            }
            if (result == Z_STREAM_END) {
                break;
            }
        } while (stream_.avail_in || finish);
        return true;
    }
  private:
    QIODevice &output_;
    z_stream stream_{};
    bool initialized_ = false;
};

// One ustar header block, owned by root.
QByteArray header(const QString &name, qint64 size, qint64 mtime, bool directory, char type = '0') {
    QByteArray block(512, '\0');
    const auto put = [&block](int offset, const QByteArray &value) {
        memcpy(block.data() + offset, value.constData(), size_t(value.size()));
    };
    const auto octal = [](qint64 value, int width) {
        return QByteArray::number(value, 8).rightJustified(width - 1, '0');
    };
    put(0, name.toUtf8());
    put(100, octal(0755, 8));
    put(108, octal(0, 8));
    put(116, octal(0, 8));
    put(124, octal(size, 12));
    put(136, octal(mtime, 12));
    // ustar computes the header checksum with this field filled with spaces.
    put(148, QByteArray(8, ' '));
    block[156] = directory ? '5' : type;
    put(257, QByteArray("ustar\0"
                        "00",
                        8));
    put(265, "root");
    put(297, "root");
    unsigned sum = 0;
    for (const char byte : block) {
        sum += quint8(byte);
    }
    put(148, QByteArray::number(sum, 8).rightJustified(6, '0') + QByteArray("\0 ", 2));
    return block;
}
} // namespace

bool writePackage(const QString &target, const QVector<QPair<QString, QString>> &entries,
                  QString &error, const QHash<QString, QByteArray> *expected) {
    QSaveFile output(target);
    output.setDirectWriteFallback(false);
    GzipWriter writer(output);
    error = "Could not write restore archive " + target;
    if (!output.open(QIODevice::WriteOnly) || !writer.start()) {
        return false;
    }
    QStringList folders;
    for (const auto &entry : entries) {
        const QString folder = entry.first.section('/', 0, -2);
        const qint64 mtime = QFileInfo(entry.second).lastModified().toMSecsSinceEpoch() / 1000;
        if (folder.toUtf8().size() >= 100 || entry.first.toUtf8().size() > 255) {
            error = "Restore archive path is too long: " + entry.first;
            return false;
        }
        if (!folder.isEmpty() && !folders.contains(folder)) {
            folders << folder;
            if (!writer.append(header(folder + "/", 0, mtime, true))) {
                return false;
            }
        }

        // BusyBox tar accepts GNU long-name records for basenames that do
        // not fit ustar, including valid mod filenames over 100 bytes.
        const QByteArray name = entry.first.toUtf8();
        QString shortName = entry.first;
        if (name.size() > 100) {
            const QByteArray longName = name + '\0';
            if (!writer.append(header("././@LongLink", longName.size(), mtime, false, 'L')) ||
                !writer.append(longName.leftJustified(512, '\0'))) {
                return false;
            }
            shortName = "long-name";
        }
        QFile file(entry.second);
        if (!file.open(QIODevice::ReadOnly)) {
            error = entry.second + ": " + file.errorString();
            return false;
        }
        const qint64 size = file.size();
        if (size < 0 || size > 32 * 1024 * 1024 || !writer.append(header(shortName, size, mtime, false))) {
            return false;
        }
        QCryptographicHash digest(QCryptographicHash::Sha256);
        qint64 remaining = size;
        while (remaining > 0) {
            const QByteArray bytes = file.read(qMin<qint64>(65536, remaining));
            if (bytes.isEmpty() || !writer.append(bytes)) {
                error = "Could not package " + entry.second;
                return false;
            }
            digest.addData(bytes);
            remaining -= bytes.size();
        }
        if (!file.atEnd() || file.error() != QFile::NoError ||
            (expected && expected->value(entry.first) != digest.result().toHex())) {
            error = "Restore input changed: " + entry.second;
            return false;
        }
        const int padding = (512 - size % 512) % 512;
        if (padding && !writer.append(QByteArray(padding, '\0'))) {
            return false;
        }
    }
    if (!writer.append(QByteArray(1024, '\0'), true) || !output.commit()) {
        return false;
    }
    error.clear();
    return true;
}
} // namespace NickelModManager
