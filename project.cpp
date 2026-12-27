#include "project.h"
#include <QImageReader>
#include <QPainter>
#include <QSvgRenderer>
#include <zip.h>

namespace {
using Zip = std::unique_ptr<zip_t, decltype(&zip_discard)>;
Zip archive(QString path, int flags = ZIP_RDONLY) {
  Zip z(zip_open(QFile::encodeName(path), flags, nullptr), zip_discard);
  if (!z)
    throw QString("Cannot open ZIP archive %1").arg(path);
  return z;
}
QByteArray readEntry(zip_t *z, QString name) {
  zip_stat_t st;
  auto key = name.toUtf8();
  if (zip_stat(z, key, 0, &st) < 0 || st.size > 128 * 1024 * 1024)
    throw QString("Missing or oversized entry %1").arg(name);
  std::unique_ptr<zip_file_t, decltype(&zip_fclose)> f(
      zip_fopen_index(z, st.index, 0), zip_fclose);
  QByteArray data(st.size, Qt::Uninitialized);
  char extra;
  if (!f || zip_fread(f.get(), data.data(), st.size) != qint64(st.size) ||
      zip_fread(f.get(), &extra, 1) != 0)
    throw QString("Cannot read %1").arg(name);
  return data;
}
} // namespace
Project Project::open(QString file, bool eager) {
  QElapsedTimer timer;
  timer.start();
  Project p;
  p.path = QFileInfo(file).absoluteFilePath();
  auto z = archive(p.path);
  auto data = readEntry(z.get(), "project.json");
  if (eager) {
    for (zip_int64_t i = 0; i < zip_get_num_entries(z.get(), 0); ++i) {
      QString key = QString::fromUtf8(zip_get_name(z.get(), i, 0));
      if (key != "project.json")
        readEntry(z.get(), key);
    }
  }
  p.bytes = data.size();
  QJsonParseError err;
  p.root = QJsonDocument::fromJson(data, &err).object();
  if (err.error)
    throw err.errorString();
  auto ts = p.targets();
  if (ts.isEmpty())
    throw QString("No Scratch targets found");
  for (auto v : ts) {
    auto t = v.toObject();
    if (!t.value("blocks").isObject() || !t.value("name").isString())
      throw QString("Invalid Scratch target");
  }
  p.micros = timer.nsecsElapsed() / 1000;
  return p;
}
void Project::save(QString dest) const {
  QTemporaryFile temp(QFileInfo(dest).absolutePath() + "/.octowarp-XXXXXX");
  if (!temp.open())
    throw temp.errorString();
  auto tmp = temp.fileName();
  if (!path.isEmpty()) {
    QFile src(path);
    if (!src.open(QIODevice::ReadOnly))
      throw src.errorString();
    while (!src.atEnd()) {
      auto chunk = src.read(1024 * 1024);
      if (chunk.isEmpty() || temp.write(chunk) != chunk.size())
        throw QString("Archive copy failed");
    }
  }
  if (!temp.flush())
    throw temp.errorString();
  temp.close();
  auto json = QJsonDocument(root).toJson(QJsonDocument::Compact);
  auto z = archive(tmp, path.isEmpty() ? ZIP_CREATE | ZIP_TRUNCATE : 0);
  auto put = [&](QString key, const QByteArray &data) {
    auto s = zip_source_buffer(z.get(), data.constData(), data.size(), 0);
    if (!s)
      throw QString("ZIP allocation failed");
    if (zip_file_add(z.get(), key.toUtf8(), s, ZIP_FL_OVERWRITE) < 0) {
      zip_source_free(s);
      throw QString("ZIP update failed");
    }
  };
  put("project.json", json);
  for (auto i = assets.begin(); i != assets.end(); ++i)
    put(i.key(), i.value());
  if (zip_close(z.get()) < 0)
    throw QString("ZIP write failed");
  z.release();
  QSaveFile output(dest);
  QFile input(tmp);
  if (!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly))
    throw QString("Cannot write destination");
  while (!input.atEnd()) {
    auto part = input.read(1024 * 1024);
    if (part.isEmpty() || output.write(part) != part.size())
      throw QString("Write failed");
  }
  if (!output.commit())
    throw output.errorString();
}
QString costume(const Obj t) {
  auto list = t["costumes"].toArray();
  auto c = list.at(t["currentCostume"].toInt()).toObject();
  return c.value("md5ext").toString(c["assetId"].toString() + "." +
                                    c["dataFormat"].toString());
}
QHash<QString, QImage> images(Project p) {
  QHash<QString, QImage> result;
  auto z = p.path.isEmpty() ? Zip(nullptr, zip_discard) : archive(p.path);
  qint64 budget = 256 * 1024 * 1024;
  for (auto v : p.targets()) {
    auto t = v.toObject();
    auto key = costume(t);
    if (result.contains(key) || budget <= 0)
      continue;
    result[key] = {};
    try {
      auto data = z ? readEntry(z.get(), key) : p.assets.value(key);
      QImage img;
      if (key.endsWith(".svg", Qt::CaseInsensitive)) {
        QSvgRenderer svg;
        if (!svg.load(data))
          continue;
        auto size = svg.defaultSize();
        if (size.isEmpty() || size.width() > 4096 || size.height() > 4096)
          continue;
        img = QImage(size, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter paint(&img);
        svg.render(&paint);
      } else
        img = QImage::fromData(data);
      budget -= img.sizeInBytes();
      result[key] = img;
    } catch (const QString &) {
    }
  }
  return result;
}
Project Project::demo() {
  Project p;
  auto make = [&](bool stage, QByteArray svg) {
    QString id = QCryptographicHash::hash(svg, QCryptographicHash::Md5).toHex();
    p.assets[id + ".svg"] = svg;
    Obj c{{"name", stage ? "Lagoon" : "Coral"},
          {"assetId", id},
          {"md5ext", id + ".svg"},
          {"dataFormat", "svg"},
          {"bitmapResolution", 1},
          {"rotationCenterX", stage ? 240 : 60},
          {"rotationCenterY", stage ? 180 : 60}};
    return Obj{{"isStage", stage},    {"name", stage ? "Stage" : "Pip"},
               {"blocks", Obj{}},     {"comments", Obj{}},
               {"variables", Obj{}},  {"lists", Obj{}},
               {"broadcasts", Obj{}}, {"currentCostume", 0},
               {"costumes", Arr{c}},  {"sounds", Arr{}},
               {"volume", 100},       {"layerOrder", int(!stage)}};
  };
  auto stage = make(
      true,
      R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="480" height="360"><defs><linearGradient id="sea" x2="0" y2="1"><stop stop-color="#88e4e2"/><stop offset="1" stop-color="#266cba"/></linearGradient></defs><rect width="480" height="360" fill="url(#sea)"/><path fill="#fff" opacity=".13" d="M80 0h80L0 245V98M190 0h24L10 330H0M350 0h110L200 340h-70"/><g fill="none" stroke="#cbfffa" opacity=".7" stroke-width="2"><circle cx="98" cy="148" r="10"/><circle cx="117" cy="124" r="5"/><circle cx="367" cy="90" r="14"/><circle cx="345" cy="54" r="6"/><circle cx="330" cy="225" r="6"/></g><path fill="#195b9d" d="M0 264Q110 240 239 300T480 252V360H0"/><path fill="#0e637d" d="M0 340V184Q46 214 30 299Q38 228 75 218L45 318M480 323V215Q448 215 451 299Q428 226 406 235L432 320"/><path fill="#ffe1aa" d="M0 297Q90 340 264 310T480 315V360H0"/><path fill="#ffca88" d="M0 322Q230 303 360 347T480 328V360H0"/></svg>)svg");
  stage["tempo"] = 60;
  stage["videoState"] = "on";
  stage["videoTransparency"] = 50;
  auto sprite = make(
      false,
      R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="120" height="120"><g fill="none" stroke="#d34673" stroke-linecap="round" stroke-width="15"><path d="M39 67Q24 106 12 83M80 67Q96 105 109 81M52 70Q46 112 33 99M68 70Q75 113 87 98"/></g><rect x="18" y="10" width="84" height="77" rx="38" fill="#ff7081"/><path d="M34 31Q39 23 48 22" stroke="#ffbcc1" stroke-width="6" stroke-linecap="round" fill="none"/><g fill="#27203f"><ellipse cx="42" cy="51" rx="5" ry="8"/><ellipse cx="78" cy="51" rx="5" ry="8"/></g><path d="M53 59Q60 69 67 59" stroke="#27203f" stroke-width="3" stroke-linecap="round" fill="none"/><g fill="#f14868"><ellipse cx="33" cy="63" rx="7" ry="4"/><ellipse cx="87" cy="63" rx="7" ry="4"/></g></svg>)svg");
  sprite["visible"] = true;
  sprite["x"] = 0;
  sprite["y"] = 0;
  sprite["direction"] = 90;
  sprite["rotationStyle"] = "all around";
  sprite["size"] = 100;
  sprite["draggable"] = false;
  Obj blocks;
  auto add = [&](QString op, QString field = "", QString val = "") {
    int n = blocks.size();
    QString key = QString::number(n);
    Obj inputs;
    if (!field.isEmpty())
      inputs[field] = Arr{1, Arr{field == "MESSAGE" ? 10 : 4, val}};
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
  add("control_wait", "DURATION", "0.5");
  add("looks_say", "MESSAGE", "Hello, ocean!");
  sprite["blocks"] = blocks;
  p.root = {{"targets", Arr{stage, sprite}},
            {"extensions", Arr{}},
            {"monitors", Arr{}},
            {"meta",
             Obj{{"semver", "3.0.0"}, {"vm", "0.2.0"}, {"agent", "OctoWarp"}}}};
  return p;
}
QByteArray assetData(const Project &p, QString key) {
  if (p.path.isEmpty())
    return p.assets.value(key);
  auto z = archive(p.path);
  return readEntry(z.get(), key);
}
