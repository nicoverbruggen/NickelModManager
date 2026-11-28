#pragma once
#include <QPair>
#include <QHash>
#include <QByteArray>
#include <QString>
#include <QVector>

namespace NickelModManager {
// writePackage replaces target with a gzip-compressed tar archive. Each
// entry pairs an archive name with a source path. Names are relative to
// /usr/local/Kobo. When expected is supplied, the bytes written for each
// entry must match its SHA-256 digest. On failure the previous target is
// preserved and error describes the failure.
bool writePackage(const QString &target, const QVector<QPair<QString, QString>> &entries,
                  QString &error, const QHash<QString, QByteArray> *expected = nullptr);

} // namespace NickelModManager
