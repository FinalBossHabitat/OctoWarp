#include "runtime/json.h"
#include "runtime/primitives.h"
#include "runtime/vm.h"
#include <cmath>

// Asset Manager, Text Loader and Fetch: costumes, sounds and text from the web.

namespace {
const QByteArray &rotationMark() {
  static const QByteArray m = "<!--rotationCenter:";
  return m;
}
bool readDataUrl(const QString &url, QByteArray &data, QString &type) {
  auto comma = url.indexOf(',');
  if (!url.startsWith("data:", Qt::CaseInsensitive) || comma < 0)
    return false;
  auto head = url.mid(5, comma - 5).toLower();
  type = head.section(';', 0, 0);
  auto body = url.mid(comma + 1).toLatin1();
  data = head.endsWith(";base64") ? QByteArray::fromBase64(body) : QByteArray::fromPercentEncoding(body);
  return !data.isEmpty();
}
// A file given as a data: address or, when downloads are on, as a web address.
struct Source {
  QByteArray data;
  QString type;
  Web::Job job;
  bool ready() {
    if (!job)
      return true;
    if (!job->done)
      return false;
    data = job->data;
    type = job->type;
    // Some sites send everything as plain text.
    if (!type.startsWith("image/") && !type.startsWith("audio/")) {
      auto head = data.left(600).trimmed();
      type = data.startsWith("\x89PNG") ? "image/png" : data.startsWith("\xff\xd8") ? "image/jpeg" : head.startsWith("GIF8") ? "image/gif"
           : head.contains("<svg") ? "image/svg+xml" : QString();
    }
    job = nullptr;
    return true;
  }
};
Source openSource(Ctx &c, const QString &url) {
  Source s;
  if (!readDataUrl(url, s.data, s.type) && url.trimmed().startsWith("http", Qt::CaseInsensitive))
    s.job = c.vm.web.get(url);
  return s;
}
bool addCostumeTo(Ctx &c, const QString &name, const Source &source) {
  auto data = source.data;
  auto type = source.type;
  if (data.isEmpty() || !type.startsWith("image/"))
    return false;
  bool svg = type == "image/svg+xml";
  double cx = -1, cy = -1;
  if (svg) {
    static const QRegularExpression mark("<!--\\s*rotationCenter\\s*:\\s*([-+\\d.eE]+)\\s*:\\s*([-+\\d.eE]+)\\s*-->");
    if (auto m = mark.match(QString::fromUtf8(data.right(400))); m.hasMatch()) {
      cx = m.captured(1).toDouble();
      cy = m.captured(2).toDouble();
    }
  } else {
    QImage img;
    if (!img.loadFromData(data))
      return false;
    if (type != "image/png")
      data = pngOf(img);
  }
  QStringList names;
  for (auto &o : c.t.sprite->costumes)
    names << o->name;
  auto o = makeCostume(*c.vm.assets, uniqueIn(names, name), data, svg ? "svg" : "png");
  auto made = std::make_shared<Costume>();
  made->name = o["name"].toString();
  made->key = assetKey(o);
  made->center = {o["rotationCenterX"].toDouble(), o["rotationCenterY"].toDouble()};
  if (cx != -1 || cy != -1)
    made->center = {cx, cy};
  c.t.sprite->costumes << made;
  c.t.sprite->assetsChanged = true;
  return true;
}
bool addSoundTo(Ctx &c, const QString &name, const Source &source) {
  auto &data = source.data;
  if (data.isEmpty())
    return false;
  QString format = data.startsWith("RIFF") ? "wav" : data.startsWith("OggS") ? "ogg" : "mp3";
  QStringList names;
  for (auto &o : c.t.sprite->sounds)
    names << o.name;
  auto id = c.vm.assets->put(data, format);
  c.t.sprite->sounds << SoundDef{uniqueIn(names, name), id + "." + format, {}, false};
  c.t.sprite->assetsChanged = true;
  return true;
}
int costumeAt(Ctx &c, const QString &name) {
  auto &all = c.t.sprite->costumes;
  for (int i = 0; i < all.size(); ++i)
    if (all[i]->name == name)
      return i;
  return -1;
}
int soundAt(Ctx &c, const QString &name) {
  auto &all = c.t.sprite->sounds;
  for (int i = 0; i < all.size(); ++i)
    if (all[i].name == name)
      return i;
  return -1;
}
Value assetFact(Ctx &c, const QString &key, const QString &what, int index, const QPointF *center) {
  auto format = key.section('.', -1).toLower();
  auto mime = format == "svg" ? "image/svg+xml" : format == "png" ? "image/png" : format == "jpg" || format == "jpeg" ? "image/jpeg"
            : format == "mp3" ? "audio/mp3" : format == "ogg" ? "audio/ogg" : center ? "image/" + format : "audio/x-wav";
  if (what == "index")
    return index + 1;
  if (what == "format")
    return format;
  if (what == "header")
    return mime;
  if (what == "asset ID")
    return key.section('.', 0, 0);
  if (what != "dataURI")
    return QString();
  QByteArray data;
  try {
    data = c.vm.assets->get(key);
  } catch (const QString &) {
    return QString();
  }
  if (format == "svg" && center) {
    // The centre travels with the drawing, since SVG has no place for it.
    if (auto a = data.lastIndexOf(rotationMark()); a >= 0)
      if (auto b = data.indexOf("-->", a); b >= 0)
        data.remove(a, b + 3 - a);
    auto end = data.lastIndexOf("</svg>");
    data.insert(end < 0 ? data.size() : end, rotationMark() + formatNumber(center->x()).toUtf8() + ":" + formatNumber(center->y()).toUtf8() + "-->");
  }
  return QString("data:" + mime + ";base64,") + QString::fromLatin1(data.toBase64());
}
} // namespace

void addAssetPrimitives(QHash<QString, PrimDef> &t) {
  // ---- text from the web
  t["textloader_prefetch"] = {
      DO {
        auto base = a[0].str().trimmed();
        if (base.isEmpty())
          return {};
        if (!base.endsWith('/'))
          base += '/';
        auto array = [](const Value &v) {
          QStringList l;
          for (auto i : QJsonDocument::fromJson(v.str().toUtf8()).array())
            l << i.toVariant().toString();
          return l;
        };
        auto stored = [&](const QString &name) {
          QStringList l;
          for (auto &v : c.vm.stageTarget().lists)
            if (v->name == name)
              for (auto &i : v->items)
                l << i.str();
          return l;
        };
        QStringList paths;
        for (auto &n : array(a[1]))
          paths << "maps/" + n + ".txt";
        auto owned = array(a[3]);
        for (auto &n : array(a[2]))
          if (!owned.contains(n))
            paths << "bgm/" + n + ".txt";
        auto have = stored(a[5].str());
        QSet<QString> done(have.begin(), have.end());
        for (auto &l : a[4].str().split(','))
          for (auto &n : stored(l))
            if (!n.isEmpty() && !done.contains(n) && !n.contains("사용불가") && !n.contains("빈칸"))
              paths << "characters/" + n + ".txt";
        for (auto &p : paths)
          p.prepend(base);
        c.vm.web.early(paths);
        return {};
      },
      {"BASE_URL", "MAPS", "BGM", "OWNED", "LIST", "DONE"}};
  static const auto readText = [](Ctx &c, const QString &address) -> Value {
    QUrl url(address.trimmed());
    if (address.trimmed().isEmpty())
      return "Error: 주소가 비어 있습니다.";
    if (!url.isValid() || url.scheme().isEmpty())
      return "Error: 올바르지 않은 주소입니다.";
    if (url.scheme() != "https" && url.scheme() != "http")
      return "Error: HTTP 또는 HTTPS 주소만 사용할 수 있습니다.";
    auto job = c.vm.web.get(address, 3);
    c.th.pollResult = true;
    c.th.poll = [job](Ctx &, Value &v) {
      if (!job->done)
        return false;
      v = job->ok() ? QString::fromUtf8(job->data)
          : job->error == "timeout" ? QString("Error: 요청 시간이 초과되었습니다.") : "Error: " + job->error;
      return true;
    };
    return {};
  };
  t["textloader_readTextUrl"] = {DO { return readText(c, a[0].str()); }, {"URL"}};
  t["textloader_readTextFile"] = {
      DO {
        auto base = a[0].str().trimmed(), path = a[1].str().trimmed();
        if (base.isEmpty())
          return "Error: 주소가 비어 있습니다.";
        if (path.isEmpty())
          return "Error: 파일 경로가 비어 있습니다.";
        if (path.startsWith('/'))
          path.remove(0, 1);
        return readText(c, QUrl(base.endsWith('/') ? base : base + '/').resolved(QUrl(path)).toString());
      },
      {"BASE_URL", "FILE_PATH"}};
  t["fetch_get"] = {
      DO {
        auto job = c.vm.web.get(a[0].str());
        c.th.pollResult = true;
        c.th.poll = [job](Ctx &, Value &v) {
          if (!job->done)
            return false;
          v = QString::fromUtf8(job->data);
          return true;
        };
        return {};
      },
      {"URL"}};
  // ---- costumes and sounds as data
  static const auto addAll = [](Ctx &c, bool sound, QStringList names, std::vector<Source> from) {
    auto all = std::make_shared<std::vector<Source>>(std::move(from));
    auto finish = [=](Ctx &x) {
      bool added = false;
      for (size_t i = 0; i < all->size(); ++i)
        added |= sound ? addSoundTo(x, names[qsizetype(i)], (*all)[i]) : addCostumeTo(x, names[qsizetype(i)], (*all)[i]);
      if (added && !sound)
        x.vm.setCostumeIndex(x.t, double(x.t.sprite->costumes.size()) - 1);
      x.vm.redraw = true;
    };
    auto ready = [all] {
      bool yes = true;
      for (auto &s : *all)
        yes &= s.ready();
      return yes;
    };
    if (ready())
      return finish(c);
    c.th.poll = [=](Ctx &x, Value &) {
      if (!ready())
        return false;
      finish(x);
      return true;
    };
  };
  t["AssetsManager_addCostume"] = {DO { addAll(c, false, {a[0].str()}, {openSource(c, a[1].str())}); return {}; }, {"NAME", "URL"}};
  t["AssetsManager_addSound"] = {DO { addAll(c, true, {a[0].str()}, {openSource(c, a[1].str())}); return {}; }, {"NAME", "URL"}};
  t["AssetsManager_addPack"] = {
      DO {
        Json pack;
        if (!Json::parse(a[0].str(), pack) || !pack.nested())
          return {};
        auto list = [&](const Value &key) {
          auto v = pack.find(key.str());
          return !v ? std::vector<Json>() : v->list() ? v->items : std::vector<Json>{*v};
        };
        bool sound = a[1].str() == "소리";
        QStringList names;
        std::vector<Source> from;
        auto wanted = list(a[2]), data = list(a[3]);
        for (size_t i = 0; i < wanted.size() && i < data.size(); ++i) {
          auto n = wanted[i].value().str();
          if ((sound ? soundAt(c, n) : costumeAt(c, n)) >= 0)
            continue;
          if (names.contains(n))
            continue;
          names << n;
          from.push_back(openSource(c, data[i].value().str()));
        }
        addAll(c, sound, names, std::move(from));
        return {};
      },
      {"PACK", "KIND", "NAMES", "URLS"}};
  t["AssetsManager_deleteCostume"] = {
      DO {
        int i = costumeAt(c, a[0].str());
        auto &all = c.t.sprite->costumes;
        if (i < 0 || all.size() < 2)
          return {};
        all.removeAt(i);
        c.t.sprite->assetsChanged = true;
        for (auto &o : c.vm.order)
          if (o->sprite == c.t.sprite && (o->costume > i || o->costume >= all.size()))
            --o->costume;
        c.vm.redraw = true;
        return {};
      },
      {"COSTUME"}};
  t["AssetsManager_deleteSound"] = {DO { if (int i = soundAt(c, a[0].str()); i >= 0) { c.t.sprite->sounds.removeAt(i); c.t.sprite->assetsChanged = true; } return {}; }, {"SOUND"}};
  t["AssetsManager_renameCostume"] = {DO { if (int i = costumeAt(c, a[0].str()); i >= 0) { c.t.sprite->costumes[i]->name = a[1].str(); c.t.sprite->assetsChanged = true; } return {}; }, {"COSTUME", "NAME"}};
  t["AssetsManager_renameSound"] = {DO { if (int i = soundAt(c, a[0].str()); i >= 0) { c.t.sprite->sounds[i].name = a[1].str(); c.t.sprite->assetsChanged = true; } return {}; }, {"SOUND", "NAME"}};
  t["AssetsManager_getAllCostumes"] = {DO { QStringList l; for (auto &o : c.t.sprite->costumes) l << o->name; return jsonNames(l); }, {}};
  t["AssetsManager_getAllSounds"] = {DO { QStringList l; for (auto &o : c.t.sprite->sounds) l << o.name; return jsonNames(l); }, {}};
  t["AssetsManager_getAllSprites"] = {DO { QStringList l; for (auto &o : c.vm.order) if (o->original && !o->stage()) l << o->sprite->name; return jsonNames(l); }, {}};
  t["AssetsManager_getCostumeAtIndex"] = {DO { double i = std::round(a[0].num() - 1); auto &all = c.t.sprite->costumes; return i < 0 || i >= double(all.size()) ? QString() : all[int(i)]->name; }, {"INDEX"}};
  t["AssetsManager_getSoundAtIndex"] = {DO { double i = std::round(a[0].num() - 1); auto &all = c.t.sprite->sounds; return i < 0 || i >= double(all.size()) ? QString() : all[int(i)].name; }, {"INDEX"}};
  t["AssetsManager_getCostumeData"] = {
      DO {
        int i = costumeAt(c, a[1].str());
        if (i < 0)
          return QString();
        auto &x = *c.t.sprite->costumes[i];
        // Loading moves the centre to the drawing's own origin.
        auto center = x.loaded && x.vector ? x.center + x.box.topLeft() : x.center;
        return assetFact(c, x.key, a[0].str(), i, &center);
      },
      {"ATTRIBUTE", "COSTUME"}};
  t["AssetsManager_getSoundData"] = {DO { int i = soundAt(c, a[1].str()); return i < 0 ? Value(QString()) : assetFact(c, c.t.sprite->sounds[i].key, a[0].str(), i, nullptr); }, {"ATTRIBUTE", "SOUND"}};
}
