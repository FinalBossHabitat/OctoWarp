#include "project/folder.h"

static const QString marker = "octowarpFolder";
static const QRegularExpression &plainName() {
  static const QRegularExpression re("^[\\w -][\\w .-]*$", QRegularExpression::UseUnicodePropertiesOption);
  return re;
}
static QByteArray text(const QJsonValue &v) {
  if (v.isObject())
    return QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact);
  if (v.isArray())
    return QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact);
  return QJsonDocument(Arr{v}).toJson(QJsonDocument::Compact).chopped(1).mid(1);
}
// One line per entry two levels deep, which is what makes changes readable.
static QByteArray lines(const Obj &o) {
  QByteArray out = "{\n";
  for (auto it = o.begin(); it != o.end(); ++it) {
    if (it != o.begin())
      out += ",\n";
    out += text(it.key()) + ": ";
    auto inside = [&](char open, char close, auto &all, auto line) {
      out += open;
      for (auto i = all.begin(); i != all.end(); ++i) {
        out += i == all.begin() ? "\n" : ",\n";
        line(i);
      }
      out += all.isEmpty() ? QByteArray(1, close) : QByteArray("\n") + close;
    };
    if (it->isObject()) {
      const auto all = it->toObject();
      inside('{', '}', all, [&](auto &i) { out += text(i.key()) + ": " + text(*i); });
    } else if (it->isArray()) {
      const auto all = it->toArray();
      inside('[', ']', all, [&](auto &i) { out += text(*i); });
    } else
      out += text(*it);
  }
  return out + "\n}\n";
}
static QByteArray readFile(const QString &path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly))
    throw QString(QFileInfo(path).fileName() + ": " + f.errorString());
  return f.readAll();
}
static void writeFile(const QString &path, const QByteArray &data) {
  if (QFile f(path); f.size() == data.size() && f.open(QIODevice::ReadOnly) && f.readAll() == data)
    return;
  QSaveFile f(path);
  if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit())
    throw QString(QFileInfo(path).fileName() + ": " + f.errorString());
}

bool isProjectFolder(const QString &path) {
  QFileInfo info(path);
  QFile f(info.isDir() ? path + "/project.json" : path);
  return QFileInfo(f).fileName() == "project.json" && f.open(QIODevice::ReadOnly) &&
         QJsonDocument::fromJson(f.readAll()).object().contains(marker);
}
QMap<QString, QByteArray> folderTexts(const Project &p) {
  QMap<QString, QByteArray> out;
  QSet<QString> taken;
  Arr order;
  static const QRegularExpression odd("[^\\w -]", QRegularExpression::UseUnicodePropertiesOption);
  // Names that Windows keeps for devices.
  static const QRegularExpression device("^(con|prn|aux|nul|com\\d|lpt\\d)$", QRegularExpression::CaseInsensitiveOption);
  for (auto t : p.targets) {
    auto base = t["name"].toString().replace(odd, "_").left(60).trimmed();
    if (base.isEmpty() || device.match(base).hasMatch())
      base += "_";
    auto name = base;
    for (int n = 2; taken.contains(name.toLower()); ++n)
      name = base + " " + QString::number(n);
    taken << name.toLower();
    order << name;
    t["blocks"] = compactBlocks(t["blocks"].toObject());
    out["sprites/" + name + ".json"] = lines(t);
  }
  auto root = p.root;
  root[marker] = 1;
  root["sprites"] = order;
  out["project.json"] = lines(root);
  return out;
}
Project fromFolderTexts(const QMap<QString, QByteArray> &texts, std::shared_ptr<Assets> assets) {
  auto read = [&](const QString &name) {
    auto it = texts.find(name);
    if (it == texts.end())
      throw QString("Cannot read %1").arg(name);
    QJsonParseError error;
    auto o = QJsonDocument::fromJson(*it, &error).object();
    if (error.error)
      throw QString("%1: %2").arg(name, error.errorString());
    return o;
  };
  auto root = read("project.json");
  if (root.take(marker).toInt() != 1)
    throw QString("This folder was saved by a newer version, or is not a project.");
  Arr targets;
  for (auto name : root.take("sprites").toArray())
    targets << read("sprites/" + name.toString() + ".json");
  root["targets"] = targets;
  return Project::from(QJsonDocument(root).toJson(QJsonDocument::Compact), std::move(assets));
}
Project openFolder(const QString &path) {
  auto folder = QFileInfo(path).isDir() ? QDir(path).absolutePath() : QFileInfo(path).absolutePath();
  QMap<QString, QByteArray> texts{{"project.json", readFile(folder + "/project.json")}};
  for (auto &name : QDir(folder + "/sprites").entryList({"*.json"}, QDir::Files))
    texts["sprites/" + name] = readFile(folder + "/sprites/" + name);
  auto p = fromFolderTexts(texts, std::make_shared<Assets>());
  // Kept in memory, as Git may replace the files while the project is open.
  for (auto &key : p.refs())
    if (QFile f(folder + "/assets/" + key); plainName().match(key).hasMatch() && f.open(QIODevice::ReadOnly))
      p.assets->add(key, f.readAll());
  p.path = folder + "/project.json";
  return p;
}
void saveFolder(const Project &p, const QString &folder) {
  QDir dir(folder);
  // Nothing of somebody else's is written over.
  if (!isProjectFolder(folder))
    for (auto name : {"project.json", "sprites", "assets"})
      if (QFileInfo::exists(dir.filePath(name)))
        throw QString("The folder already contains \"%1\".").arg(name);
  if (!dir.mkpath("sprites") || !dir.mkpath("assets"))
    throw QString("Cannot create the folder %1").arg(folder);
  auto refs = p.refs();
  for (auto &key : refs) {
    if (!plainName().match(key).hasMatch())
      throw QString("Unusual file name: %1").arg(key);
    if (auto file = dir.filePath("assets/" + key); p.assets->has(key))
      writeFile(file, p.assets->get(key));
  }
  auto texts = folderTexts(p);
  // project.json comes last, when everything it names is there.
  for (auto it = texts.begin(); it != texts.end(); ++it)
    if (it.key() != "project.json")
      writeFile(dir.filePath(it.key()), *it);
  writeFile(dir.filePath("project.json"), texts["project.json"]);
  if (!QFileInfo::exists(dir.filePath(".gitattributes")))
    writeFile(dir.filePath(".gitattributes"), "*.json text eol=lf\nassets/* -text\n");
  for (auto &name : QDir(dir.filePath("sprites")).entryList({"*.json"}, QDir::Files))
    if (!texts.contains("sprites/" + name))
      QFile::remove(dir.filePath("sprites/" + name));
  for (auto &name : QDir(dir.filePath("assets")).entryList(QDir::Files))
    if (!refs.contains(name))
      QFile::remove(dir.filePath("assets/" + name));
}
