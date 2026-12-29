#pragma once
#include <QByteArray>
#include <QString>

// A version of OctoWarp on GitHub that is newer than this one.
struct Release {
  QString version, address; // of the download for this system
  QByteArray sha256;
  bool ok() const { return !version.isEmpty(); }
};
// Reads what GitHub tells about the newest release. Empty unless it is newer
// than `mine` and has the named download together with its checksum.
Release newerRelease(const QByteArray &json, const QString &mine, const QString &file);
// The name of the download that this copy came from, or nothing for a copy
// that somebody built.
QString packageName();
// Puts the downloaded package in the place of the program. Throws a QString,
// and leaves the program as it was, when that fails.
void installRelease(const QByteArray &package);
// The same for a program in a folder. Files in use can be renamed but not
// replaced on Windows, so the old ones stay until removeOldFiles().
void installFolder(const QByteArray &zip, const QString &folder);
void removeOldFiles(const QString &folder);
