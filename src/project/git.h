#pragma once
#include "project/merge.h"
#include <optional>

// Versions of a project folder, kept by the `git` program of the computer.
// Everything here throws a QString when it fails.
class Git {
public:
  struct Version {
    QString id, who, what;
    QDateTime when;
  };
  enum Result { UpToDate, Sent, Received, Merged };
  // Gets the conflicts and returns the keys to take from the others, or nothing to stop.
  using Choose = std::function<std::optional<QSet<QString>>(const QVector<MergeConflict> &)>;

  explicit Git(QString folder) : folder(std::move(folder)) {}
  static bool installed();
  static void copy(const QString &address, const QString &folder);
  bool ready() const; // the folder has versions of its own
  void start();
  QString setting(const QString &name) const;
  void setSetting(const QString &name, const QString &value);
  QString address() const;
  void setAddress(const QString &address);
  bool save(const QString &message); // false when nothing changed
  QVector<Version> versions(int most = 200) const;
  Project at(const QString &version, const Assets *known = nullptr) const;
  // Gets the versions of the others, combines them with mine and sends the
  // result. The folder must be saved. The files in it are replaced.
  Result sync(const Choose &choose);

private:
  struct Output {
    int code;
    QByteArray out, error;
  };
  static Output start(const QString &folder, const QStringList &args, const QByteArray &input = {});
  QByteArray run(const QStringList &args, const QByteArray &input = {}) const;
  bool works(const QStringList &args) const { return !start(folder, args).code; }
  QMap<QString, QByteArray> read(const QString &version, const QStringList &files) const;
  void combine(const QString &theirs, const Choose &choose);
  QString folder;
};
