#include "project/project.h"
#include <QBuffer>
#include <QImageReader>
#include "drawing/vector.h"
#include <QSvgRenderer>

// Artwork of the starting project.
static const QByteArray blankBackdrop = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="480" height="360" viewBox="0 0 480 360"><rect width="480" height="360" fill="#fff"/></svg>)svg";
static const QByteArray lagoon = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="480" height="360"><defs><linearGradient id="sea" x2="0" y2="1"><stop stop-color="#88e4e2"/><stop offset="1" stop-color="#266cba"/></linearGradient></defs><rect width="480" height="360" fill="url(#sea)"/><path fill="#fff" opacity=".13" d="M80 0h80L0 245V98M190 0h24L10 330H0M350 0h110L200 340h-70"/><g fill="none" stroke="#cbfffa" opacity=".7" stroke-width="2"><circle cx="98" cy="148" r="10"/><circle cx="117" cy="124" r="5"/><circle cx="367" cy="90" r="14"/><circle cx="345" cy="54" r="6"/><circle cx="330" cy="225" r="6"/></g><path fill="#195b9d" d="M0 264Q110 240 239 300T480 252V360H0"/><path fill="#0e637d" d="M0 340V184Q46 214 30 299Q38 228 75 218L45 318M480 323V215Q448 215 451 299Q428 226 406 235L432 320"/><path fill="#ffe1aa" d="M0 297Q90 340 264 310T480 315V360H0"/><path fill="#ffca88" d="M0 322Q230 303 360 347T480 328V360H0"/></svg>)svg";
static const QByteArray octopus = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="120" height="120"><g fill="none" stroke="#d34673" stroke-linecap="round" stroke-width="15"><path d="M39 67Q24 106 12 83M80 67Q96 105 109 81M52 70Q46 112 33 99M68 70Q75 113 87 98"/></g><rect x="18" y="10" width="84" height="77" rx="38" fill="#ff7081"/><path d="M34 31Q39 23 48 22" stroke="#ffbcc1" stroke-width="6" stroke-linecap="round" fill="none"/><g fill="#27203f"><ellipse cx="42" cy="51" rx="5" ry="8"/><ellipse cx="78" cy="51" rx="5" ry="8"/></g><path d="M53 59Q60 69 67 59" stroke="#27203f" stroke-width="3" stroke-linecap="round" fill="none"/><g fill="#f14868"><ellipse cx="33" cy="63" rx="7" ry="4"/><ellipse cx="87" cy="63" rx="7" ry="4"/></g></svg>)svg";
static const QByteArray octopusWave = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="120" height="120"><g fill="none" stroke="#d34673" stroke-linecap="round" stroke-width="15"><path d="M39 67Q16 74 10 48M80 67Q104 74 110 48M52 70Q46 112 33 99M68 70Q75 113 87 98"/></g><rect x="18" y="10" width="84" height="77" rx="38" fill="#ff7081"/><path d="M34 31Q39 23 48 22" stroke="#ffbcc1" stroke-width="6" stroke-linecap="round" fill="none"/><g fill="#27203f"><ellipse cx="42" cy="51" rx="5" ry="8"/><ellipse cx="78" cy="51" rx="5" ry="8"/></g><path d="M53 59Q60 69 67 59" stroke="#27203f" stroke-width="3" stroke-linecap="round" fill="none"/><g fill="#f14868"><ellipse cx="33" cy="63" rx="7" ry="4"/><ellipse cx="87" cy="63" rx="7" ry="4"/></g></svg>)svg";

namespace {
constexpr qint64 entryLimit = 512ll * 1024 * 1024;

QByteArray readIndex(zip_t *z, zip_int64_t index, const QString &name) {
  zip_stat_t st;
  if (index < 0 || zip_stat_index(z, index, 0, &st) < 0 ||
      st.size > zip_uint64_t(entryLimit))
    throw QString("Missing or oversized entry %1").arg(name);
  std::unique_ptr<zip_file_t, decltype(&zip_fclose)> f(
      zip_fopen_index(z, index, 0), zip_fclose);
  QByteArray data(qsizetype(st.size), Qt::Uninitialized);
  if (!f || zip_fread(f.get(), data.data(), st.size) != qint64(st.size))
    throw QString("Cannot read %1").arg(name);
  return data;
}
zip_int64_t locate(zip_t *z, const QString &name) {
  auto i = zip_name_locate(z, name.toUtf8(), 0);
  // Some tools nest the project one folder deep.
  return i >= 0 ? i : zip_name_locate(z, name.toUtf8(), ZIP_FL_NODIR);
}
void addBuffer(zip_t *z, const QString &key, const QByteArray &data) {
  auto s = zip_source_buffer(z, data.constData(), data.size(), 0);
  if (!s)
    throw QString("ZIP allocation failed");
  if (zip_file_add(z, key.toUtf8(), s, ZIP_FL_OVERWRITE | ZIP_FL_ENC_UTF_8) <
      0) {
    zip_source_free(s);
    throw QString("ZIP update failed");
  }
}
void replaceFile(const QString &from, const QString &dest) {
  QSaveFile output(dest);
  QFile input(from);
  if (!input.open(QIODevice::ReadOnly))
    throw input.errorString();
  if (!output.open(QIODevice::WriteOnly))
    throw output.errorString();
  while (!input.atEnd()) {
    auto part = input.read(1024 * 1024);
    if (part.isEmpty() || output.write(part) != part.size())
      throw QString("Write failed");
  }
  if (!output.commit())
    throw output.errorString();
}
Obj parse(const QByteArray &data) {
  QJsonParseError err;
  auto o = QJsonDocument::fromJson(data, &err).object();
  if (err.error)
    throw QString("project.json: " + err.errorString());
  return o;
}
void checkTarget(const Obj &t) {
  if (!t.value("blocks").isObject() || !t.value("name").isString() ||
      !t.value("costumes").isArray())
    throw QString("Invalid Scratch target");
}
} // namespace

int nextUid() {
  static int n = 0;
  return ++n;
}
QString newId() {
  static const char set[] =
      "!#%()*+,-./:;=?@[]^_`{|}~ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrst"
      "uvwxyz0123456789";
  QString s(20, ' ');
  for (auto &c : s)
    c = QLatin1Char(set[QRandomGenerator::global()->bounded(int(sizeof(set)) - 1)]);
  return s;
}
QString assetKey(const Obj &c) {
  return c.value("md5ext").toString(c["assetId"].toString() + "." +
                                    c["dataFormat"].toString());
}
QString uniqueIn(const QStringList &taken, QString wanted) {
  if (!taken.contains(wanted))
    return wanted;
  static const QRegularExpression digits("\\d+$");
  wanted.remove(digits);
  for (int i = 2;; ++i)
    if (!taken.contains(wanted + QString::number(i)))
      return wanted + QString::number(i);
}

QByteArray archivePath(const QString &path) {
#ifdef Q_OS_WIN
  return path.toUtf8();
#else
  return QFile::encodeName(path);
#endif
}
Assets::Assets(QString path) {
  if (path.isEmpty())
    return;
  auto name = path;
#ifdef Q_OS_WIN
  // Windows does not replace a file that is open, so saving over the project
  // needs its assets to come from somewhere else.
  own = std::make_unique<QTemporaryDir>();
  name = own->filePath("project.zip");
  if (!own->isValid() || !QFile::copy(path, name))
    throw QString("Cannot open ZIP archive %1").arg(path);
  QFile::setPermissions(name, QFile::ReadOwner | QFile::WriteOwner);
#endif
  zip = zip_open(archivePath(name), ZIP_RDONLY, nullptr);
  if (zip)
    spare = zip_open(archivePath(name), ZIP_RDONLY, nullptr);
  if (!spare) {
    if (zip)
      zip_discard(zip);
    throw QString("Cannot open ZIP archive %1").arg(path);
  }
}
Assets::~Assets() {
  for (auto z : {zip, spare})
    if (z)
      zip_discard(z);
}
QByteArray Assets::projectJson() {
  QMutexLocker l(&lock);
  return readIndex(zip, locate(zip, "project.json"), "project.json");
}
QByteArray Assets::get(const QString &key) {
  QMutexLocker l(&lock);
  if (auto it = added.constFind(key); it != added.constEnd())
    return *it;
  return zip ? readIndex(zip, locate(zip, key), key) : QByteArray();
}
bool Assets::has(const QString &key) {
  QMutexLocker l(&lock);
  return added.contains(key) || (zip && locate(zip, key) >= 0);
}
QString Assets::put(const QByteArray &data, const QString &format) {
  QString id = QCryptographicHash::hash(data, QCryptographicHash::Md5).toHex();
  QMutexLocker l(&lock);
  added[id + "." + format] = data;
  return id;
}
void Assets::add(const QString &key, const QByteArray &data) {
  QMutexLocker l(&lock);
  added[key] = data;
}
bool Assets::writeAndClose(zip_t *out, const QSet<QString> &skip, const QSet<QString> &needed) {
  QMutexLocker turn(&saving);
  lock.lock();
  auto extra = added;
  lock.unlock();
  // Closing reads from `spare` and `extra`, so both have to stay until then.
  if (spare)
    for (zip_int64_t i = 0; i < zip_get_num_entries(spare, 0); ++i) {
      QString key = QString::fromUtf8(zip_get_name(spare, i, 0));
      if (key == "project.json" || skip.contains(key) || extra.contains(key))
        continue;
      auto s = zip_source_zip_file(out, spare, i, ZIP_FL_COMPRESSED, 0, -1, nullptr);
      if (!s || zip_file_add(out, key.toUtf8(), s, ZIP_FL_ENC_UTF_8) < 0) {
        zip_source_free(s);
        throw QString("Cannot copy %1").arg(key);
      }
    }
  for (auto i = extra.cbegin(); i != extra.cend(); ++i)
    if (needed.contains(i.key()))
      addBuffer(out, i.key(), i.value());
  return zip_close(out) == 0;
}

Obj expandBlocks(const Obj &blocks) {
  Obj out = blocks;
  static const QHash<QString, int> literals = {
      {"math_number", 4},         {"math_positive_number", 5},
      {"math_whole_number", 6},   {"math_integer", 7},
      {"math_angle", 8},          {"colour_picker", 9},
      {"text", 10},               {"event_broadcast_menu", 11}};
  auto reporter = [](const Arr &a, QJsonValue parent) {
    bool list = a.at(0).toInt() == 13;
    Obj b{{"opcode", list ? "data_listcontents" : "data_variable"},
          {"fields", Obj{{list ? "LIST" : "VARIABLE", Arr{a.at(1), a.at(2)}}}},
          {"inputs", Obj{}},
          {"next", QJsonValue::Null},
          {"parent", parent},
          {"shadow", false},
          {"topLevel", parent.isNull()}};
    if (parent.isNull()) {
      b["x"] = a.at(3).toDouble();
      b["y"] = a.at(4).toDouble();
    }
    return b;
  };
  for (auto it = blocks.begin(); it != blocks.end(); ++it) {
    if (it->isArray()) {
      out[it.key()] = reporter(it->toArray(), QJsonValue::Null);
      continue;
    }
    auto b = it->toObject();
    auto inputs = b["inputs"].toObject();
    bool changed = false;
    for (auto in = inputs.begin(); in != inputs.end(); ++in) {
      auto a = in->toArray();
      bool touched = false;
      for (int i = 1; i < a.size(); ++i) {
        if (a.at(i).isArray()) {
          int kind = a.at(i).toArray().at(0).toInt();
          if (kind == 12 || kind == 13) {
            auto id = newId();
            out[id] = reporter(a.at(i).toArray(), it.key());
            a[i] = id;
            touched = true;
          }
        } else if (a.at(i).isString()) {
          auto s = blocks.value(a.at(i).toString()).toObject();
          int kind = literals.value(s["opcode"].toString());
          if (kind && s["shadow"].toBool()) {
            auto fields = s["fields"].toObject();
            if (fields.isEmpty())
              continue;
            auto f = fields.begin()->toArray();
            Arr lit{kind, f.at(0)};
            if (kind == 11)
              lit.append(f.at(1));
            out.remove(a.at(i).toString());
            a[i] = lit;
            touched = true;
          }
        }
      }
      if (touched) {
        *in = a;
        changed = true;
      }
    }
    if (changed) {
      b["inputs"] = inputs;
      out[it.key()] = b;
    }
  }
  return out;
}
Obj compactBlocks(const Obj &blocks) {
  Obj out = blocks;
  auto primitive = [](const Obj &b) -> Arr {
    auto op = b["opcode"].toString();
    bool list = op == "data_listcontents";
    if (!list && op != "data_variable")
      return {};
    auto f = b["fields"].toObject().value(list ? "LIST" : "VARIABLE").toArray();
    return Arr{list ? 13 : 12, f.at(0), f.at(1)};
  };
  for (auto it = blocks.begin(); it != blocks.end(); ++it) {
    auto b = it->toObject();
    if (auto p = primitive(b); !p.isEmpty()) {
      if (b["topLevel"].toBool()) {
        if (b.contains("comment"))
          continue;
        p.append(b["x"]);
        p.append(b["y"]);
        out[it.key()] = p;
      }
      continue;
    }
    auto inputs = b["inputs"].toObject();
    bool changed = false;
    for (auto in = inputs.begin(); in != inputs.end(); ++in) {
      auto a = in->toArray();
      bool touched = false;
      for (int i = 1; i < a.size(); ++i)
        if (a.at(i).isString()) {
          auto id = a.at(i).toString();
          auto child = blocks.value(id).toObject();
          auto p = primitive(child);
          if (!p.isEmpty() && !child.contains("comment")) {
            a[i] = p;
            out.remove(id);
            touched = true;
          }
        }
      if (touched) {
        *in = a;
        changed = true;
      }
    }
    if (changed) {
      b["inputs"] = inputs;
      out[it.key()] = b;
    }
  }
  return out;
}

Project Project::open(QString file) {
  QElapsedTimer timer;
  timer.start();
  auto path = QFileInfo(file).absoluteFilePath();
  auto assets = std::make_shared<Assets>(path);
  auto p = from(assets->projectJson(), assets);
  p.path = path;
  p.micros = timer.nsecsElapsed() / 1000;
  return p;
}
Project Project::from(const QByteArray &data, std::shared_ptr<Assets> assets) {
  Project p;
  p.assets = std::move(assets);
  p.bytes = data.size();
  p.root = parse(data);
  if (p.root.contains("objName"))
    throw QString("This is a Scratch 2 project. Convert it to SB3 first.");
  auto list = p.root.take("targets").toArray();
  if (list.isEmpty())
    throw QString("No Scratch targets found");
  for (auto v : list) {
    auto t = v.toObject();
    checkTarget(t);
    t["blocks"] = expandBlocks(t["blocks"].toObject());
    if (t["isStage"].toBool() && !p.targets.isEmpty() &&
        !p.targets.first()["isStage"].toBool()) {
      p.targets.prepend(t);
      p.uids.prepend(nextUid());
    } else
      p.append(t);
  }
  if (!p.targets.first()["isStage"].toBool())
    throw QString("The project has no stage");
  p.initialRefs = p.refs();
  return p;
}
void Project::append(Obj target) {
  targets.append(target);
  uids.append(nextUid());
}
QString Project::uniqueName(QString wanted) const {
  QStringList names{"Stage", "_mouse_", "_edge_", "_stage_", "_myself_",
                    "_random_"};
  for (auto &t : targets)
    names << t["name"].toString();
  return uniqueIn(names, wanted.isEmpty() ? "Sprite1" : wanted);
}
QSet<QString> Project::refs() const {
  QSet<QString> keys;
  for (auto &t : targets)
    for (auto part : {"costumes", "sounds"})
      for (auto v : t[QLatin1String(part)].toArray())
        keys << assetKey(v.toObject());
  for (auto v : root.value("customFonts").toArray())
    if (auto f = v.toObject(); !f["system"].toBool())
      keys << f["md5ext"].toString();
  return keys;
}
QByteArray Project::json() const {
  Arr list;
  for (auto t : targets) {
    t["blocks"] = compactBlocks(t["blocks"].toObject());
    list.append(t);
  }
  auto o = root;
  o["targets"] = list;
  return QJsonDocument(o).toJson(QJsonDocument::Compact);
}
void Project::save(QString dest) const {
  QTemporaryDir dir(QFileInfo(dest).absolutePath() + "/.octowarp-XXXXXX");
  if (!dir.isValid())
    throw dir.errorString();
  auto temp = dir.filePath("project.zip");
  int code = 0;
  std::unique_ptr<zip_t, decltype(&zip_discard)> z(
      zip_open(archivePath(temp), ZIP_CREATE | ZIP_TRUNCATE, &code),
      zip_discard);
  if (!z)
    throw QString("Cannot create archive");
  auto data = json();
  auto needed = refs();
  addBuffer(z.get(), "project.json", data);
  if (!assets->writeAndClose(z.get(), initialRefs - needed, needed))
    throw QString("ZIP write failed: %1").arg(zip_strerror(z.get()));
  z.release();
  replaceFile(temp, dest);
}

QByteArray Project::exportSprite(int index) const {
  QTemporaryDir dir;
  auto file = dir.filePath("sprite.zip");
  std::unique_ptr<zip_t, decltype(&zip_discard)> z(
      zip_open(archivePath(file), ZIP_CREATE | ZIP_TRUNCATE, nullptr),
      zip_discard);
  if (!z)
    throw QString("Cannot create archive");
  auto t = targets.at(index);
  t["blocks"] = compactBlocks(t["blocks"].toObject());
  auto data = QJsonDocument(t).toJson(QJsonDocument::Compact);
  addBuffer(z.get(), "sprite.json", data);
  QHash<QString, QByteArray> keep;
  for (auto part : {"costumes", "sounds"})
    for (auto v : t[QLatin1String(part)].toArray()) {
      auto key = assetKey(v.toObject());
      if (!keep.contains(key))
        keep[key] = assets->get(key);
    }
  for (auto i = keep.constBegin(); i != keep.constEnd(); ++i)
    addBuffer(z.get(), i.key(), i.value());
  if (zip_close(z.get()) < 0)
    throw QString("ZIP write failed");
  z.release();
  QFile f(file);
  if (!f.open(QIODevice::ReadOnly))
    throw f.errorString();
  return f.readAll();
}
Obj Project::importSprite(const QByteArray &data) {
  auto src = zip_source_buffer_create(data.constData(), data.size(), 0, nullptr);
  std::unique_ptr<zip_t, decltype(&zip_discard)> z(
      zip_open_from_source(src, ZIP_RDONLY, nullptr), zip_discard);
  if (!z) {
    zip_source_free(src);
    throw QString("Not a sprite archive");
  }
  auto t = parse(
      readIndex(z.get(), locate(z.get(), "sprite.json"), "sprite.json"));
  checkTarget(t);
  for (auto part : {"costumes", "sounds"})
    for (auto v : t[QLatin1String(part)].toArray()) {
      auto key = assetKey(v.toObject());
      assets->put(readIndex(z.get(), locate(z.get(), key), key),
                  key.section('.', -1));
    }
  t["blocks"] = expandBlocks(t["blocks"].toObject());
  t["isStage"] = false;
  t["name"] = uniqueName(t["name"].toString());
  return t;
}

QByteArray pngOf(const QImage &image) {
  QByteArray data;
  QBuffer out(&data);
  out.open(QIODevice::WriteOnly);
  image.save(&out, "PNG");
  return data;
}
const char *const emptyDrawing = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"2\" height=\"2\" viewBox=\"-1 -1 2 2\"/>";
Obj makeCostume(Assets &assets, QString name, const QByteArray &data,
                const QString &format, double cx, double cy, int resolution) {
  auto id = assets.put(data, format);
  if (cx < 0) {
    QSizeF size;
    if (format == "svg") {
      QSvgRenderer svg(readySvg(data));
      auto box = svg.viewBoxF();
      size = box.size();
      cx = box.x();
      cy = box.y();
    } else {
      size = QImage::fromData(data).size();
      cx = cy = 0;
    }
    cx += size.width() / 2;
    cy += size.height() / 2;
  }
  return Obj{{"name", name},
             {"assetId", id},
             {"md5ext", id + "." + format},
             {"dataFormat", format},
             {"bitmapResolution", resolution},
             {"rotationCenterX", cx},
             {"rotationCenterY", cy}};
}
Obj makeSound(Assets &assets, QString name, const QByteArray &data,
              const QString &format, int rate, int samples) {
  auto id = assets.put(data, format);
  return Obj{{"name", name},          {"assetId", id},
             {"md5ext", id + "." + format}, {"dataFormat", format},
             {"format", ""},          {"rate", rate},
             {"sampleCount", samples}};
}
Obj makeTarget(bool stage, QString name) {
  Obj t{{"isStage", stage},    {"name", name},         {"blocks", Obj{}},
        {"comments", Obj{}},   {"variables", Obj{}},   {"lists", Obj{}},
        {"broadcasts", Obj{}}, {"currentCostume", 0},  {"costumes", Arr{}},
        {"sounds", Arr{}},     {"volume", 100},        {"layerOrder", int(!stage)}};
  if (stage) {
    t["tempo"] = 60;
    t["videoState"] = "on";
    t["videoTransparency"] = 50;
    t["textToSpeechLanguage"] = QJsonValue::Null;
  } else {
    t["visible"] = true;
    t["x"] = 0;
    t["y"] = 0;
    t["direction"] = 90;
    t["rotationStyle"] = "all around";
    t["size"] = 100;
    t["draggable"] = false;
  }
  return t;
}
static Obj projectRoot() {
  return {{"extensions", Arr{}},
          {"monitors", Arr{}},
          {"meta",
           Obj{{"semver", "3.0.0"}, {"vm", "0.2.0"}, {"agent", "OctoWarp"}}}};
}
Project Project::blank() {
  Project p;
  auto stage = makeTarget(true, "Stage");
  stage["costumes"] =
      Arr{makeCostume(*p.assets, "backdrop1", blankBackdrop, "svg", 240,
                      180)};
  stage["variables"] = Obj{{newId(), Arr{"my variable", 0}}};
  p.append(stage);
  auto sprite = makeTarget(false, "Pip");
  sprite["costumes"] =
      Arr{makeCostume(*p.assets, "Coral", octopus, "svg", 60, 60),
          makeCostume(*p.assets, "Wave", octopusWave, "svg", 60, 60)};
  p.append(sprite);
  p.root = projectRoot();
  return p;
}
Project Project::demo() {
  Project p;
  auto stage = makeTarget(true, "Stage");
  stage["costumes"] = Arr{
      makeCostume(*p.assets, "Lagoon", lagoon, "svg", 240, 180)};
  p.append(stage);
  auto sprite = makeTarget(false, "Pip");
  sprite["costumes"] =
      Arr{makeCostume(*p.assets, "Coral", octopus, "svg", 60, 60)};
  Obj blocks;
  auto add = [&](QString op, QString field = "", QString val = "", int type = 4) {
    int n = blocks.size();
    QString key = QString::number(n);
    Obj inputs;
    if (!field.isEmpty())
      inputs[field] = Arr{1, Arr{type, val}};
    Obj b{{"opcode", op},
          {"inputs", inputs},
          {"fields", Obj{}},
          {"shadow", false},
          {"topLevel", !n},
          {"next", QJsonValue::Null},
          {"parent", QJsonValue::Null}};
    if (n) {
      auto prev = QString::number(n - 1);
      auto last = blocks[prev].toObject();
      last["next"] = key;
      blocks[prev] = last;
      b["parent"] = prev;
    } else {
      b["x"] = 55;
      b["y"] = 62;
    }
    blocks[key] = b;
  };
  add("event_whenflagclicked");
  add("motion_movesteps", "STEPS", "30");
  add("motion_turnright", "DEGREES", "15");
  add("control_wait", "DURATION", "0.5", 5);
  add("looks_say", "MESSAGE", "Hello, ocean!", 10);
  sprite["blocks"] = blocks;
  p.append(sprite);
  p.root = projectRoot();
  return p;
}
