#pragma once
#include <QImage>
#include <QtCore>
#include <memory>
#include <zip.h>

using Obj = QJsonObject;
using Arr = QJsonArray;

// Asset bytes for one project. Entries are read from the source archive on
// demand; the archive handle stays open so replacing the file on disk is safe.
class Assets {
public:
  explicit Assets(QString path = {});
  ~Assets();
  Assets(const Assets &) = delete;
  QByteArray get(const QString &key);
  bool has(const QString &key);
  QString put(const QByteArray &data, const QString &format);
  void add(const QString &key, const QByteArray &data); // under a name it already has
  // Copies the assets to an archive and closes it; false when closing fails.
  // This may run on another thread while the project goes on.
  bool writeAndClose(zip_t *out, const QSet<QString> &skip, const QSet<QString> &needed);
  QByteArray projectJson();

private:
  QMutex lock, saving;
  zip_t *zip = nullptr;
  zip_t *spare = nullptr; // the same archive, only read while saving
  std::unique_ptr<QTemporaryDir> own; // holds a private copy where open files are locked
  QHash<QString, QByteArray> added;
};

// The file name as libzip wants it.
QByteArray archivePath(const QString &path);

struct Project {
  Obj root;               // everything except targets
  QVector<Obj> targets;   // stage first, blocks normalised for editing
  QVector<int> uids;      // stable identity while the project is open
  QString path;
  std::shared_ptr<Assets> assets = std::make_shared<Assets>();
  QSet<QString> initialRefs;
  qint64 bytes = 0, micros = 0;

  static Project open(QString file);
  static Project from(const QByteArray &json, std::shared_ptr<Assets> assets);
  static Project demo();
  static Project blank();
  void save(QString dest) const; // thread-safe on a copy
  QByteArray json() const;
  QSet<QString> refs() const;
  int indexOf(int uid) const { return uids.indexOf(uid); }
  void append(Obj target);
  QString uniqueName(QString wanted) const;

  QByteArray exportSprite(int index) const;
  Obj importSprite(const QByteArray &data);
};

// Variables, lists and tables are stored and edited the same way.
struct DataKind {
  const char *key, *field, *menu, *reporter, *category;
};
inline constexpr DataKind dataKinds[] = {{"variables", "VARIABLE", "$vars", "data_variable", "data"},
                                         {"lists", "LIST", "$lists", "data_listcontents", "list"},
                                         {"tables", "TABLE", "$tables", "table_contents", "table"}};
enum { VariableData, ListData, TableData };
// The kind with this menu or reporter opcode, or -1.
inline int dataKindOf(const QString &name) {
  for (int i = 0; i < 3; ++i)
    if (name == QLatin1String(dataKinds[i].menu) || name == QLatin1String(dataKinds[i].reporter))
      return i;
  return -1;
}

int nextUid();
QString newId();
QString assetKey(const Obj &item);
QString uniqueIn(const QStringList &taken, QString wanted);
QByteArray pngOf(const QImage &image);
extern const char *const emptyDrawing; // an SVG image without content
Obj makeCostume(Assets &assets, QString name, const QByteArray &data,
                const QString &format, double cx = -1, double cy = -1,
                int resolution = 1);
Obj makeSound(Assets &assets, QString name, const QByteArray &data,
              const QString &format, int rate, int samples);
Obj makeTarget(bool stage, QString name);

// SB3 stores variable reporters as compact arrays. The editor and the VM work
// with ordinary block objects, so these convert in both directions.
Obj expandBlocks(const Obj &blocks);
Obj compactBlocks(const Obj &blocks);
