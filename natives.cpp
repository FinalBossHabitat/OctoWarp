#include "lang.h"
#include "specs.h"
#include "vm.h"
#include <QtSvg/QSvgRenderer>
#include <cmath>

// Built-in versions of extension blocks that projects from TurboWarp often use.
// They keep the original opcodes, so nothing has to be downloaded or trusted.

namespace {
// ---------------------------------------------------------------- JSON

// Keeps the order of keys, which QJsonObject does not.
struct Json {
  enum Kind { Null, Bool, Number, Text, Array, Object } kind = Null;
  double n = 0;
  QString s;
  std::vector<Json> items;
  QStringList keys; // of an object, in step with items

  static Json from(const Value &v) {
    Json j;
    j.kind = v.isStr() ? Text : v.isBool() ? Bool : Number;
    if (v.isStr())
      j.s = v.str();
    else
      j.n = v.isBool() ? v.truthy() : v.raw();
    // JSON has no such numbers, so they are stored as text.
    if (j.kind == Number && !std::isfinite(j.n)) {
      j.kind = Text;
      j.s = v.str();
    }
    return j;
  }
  // Text that looks like an object or array is taken as one.
  static Json guess(const Value &v) {
    if (v.isStr()) {
      auto s = v.str();
      if ((s.startsWith('[') && s.endsWith(']')) || (s.startsWith('{') && s.endsWith('}')))
        if (Json j; parse(s, j))
          return j;
    }
    return from(v);
  }
  bool list() const { return kind == Array; }
  bool nested() const { return kind == Array || kind == Object; }
  Value value() const {
    switch (kind) {
    case Null: return QString();
    case Bool: return n != 0;
    case Number: return n;
    case Text: return s;
    default: return write();
    }
  }
  bool same(const Json &o) const {
    if (kind != o.kind || nested())
      return false;
    return kind == Text ? s == o.s : kind == Null || n == o.n;
  }
  bool equal(const Json &o) const {
    if (!nested() || kind != o.kind)
      return same(o);
    if (items.size() != o.items.size())
      return false;
    for (size_t i = 0; i < items.size(); ++i) {
      auto k = kind == Array ? qsizetype(i) : o.keys.indexOf(keys[qsizetype(i)]);
      if (k < 0 || !items[i].equal(o.items[size_t(k)]))
        return false;
    }
    return true;
  }
  static bool index(const QString &key, quint32 &out) {
    bool ok;
    out = key.toUInt(&ok);
    return ok && QString::number(out) == key && out != 0xffffffffu;
  }
  Json *find(const QString &key) {
    if (kind == Array) {
      quint32 i;
      return index(key, i) && i < items.size() ? &items[i] : nullptr;
    }
    auto i = keys.indexOf(key);
    return i < 0 ? nullptr : &items[size_t(i)];
  }
  void put(const QString &key, Json v) {
    if (auto old = find(key)) {
      *old = std::move(v);
      return;
    }
    quint32 i = 0, other;
    bool number = index(key, i);
    if (kind == Array) {
      if (number && i < 10000000) {
        items.resize(i + 1);
        items[i] = std::move(v);
      }
      return;
    }
    // Whole numbers come first, in ascending order, like in JavaScript.
    qsizetype at = keys.size();
    if (number)
      for (at = 0; at < keys.size() && index(keys[at], other) && other < i; ++at) {
      }
    keys.insert(at, key);
    items.insert(items.begin() + at, std::move(v));
  }
  void drop(const QString &key) {
    if (kind == Array) {
      if (auto v = find(key))
        *v = {};
    } else if (auto i = keys.indexOf(key); i >= 0) {
      keys.removeAt(i);
      items.erase(items.begin() + i);
    }
  }
  static void quote(QString &out, const QString &s) {
    out += '"';
    for (auto c : s) {
      auto u = c.unicode();
      switch (u) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (u < 32)
          out += QString("\\u%1").arg(uint(u), 4, 16, QLatin1Char('0'));
        else
          out += c;
      }
    }
    out += '"';
  }
  void write(QString &out) const {
    switch (kind) {
    case Null: out += "null"; return;
    case Bool: out += n != 0 ? "true" : "false"; return;
    case Number: out += std::isfinite(n) ? formatNumber(n) : "null"; return;
    case Text: quote(out, s); return;
    default: break;
    }
    out += kind == Array ? '[' : '{';
    for (size_t i = 0; i < items.size(); ++i) {
      if (i)
        out += ',';
      if (kind == Object) {
        quote(out, keys[qsizetype(i)]);
        out += ':';
      }
      items[i].write(out);
    }
    out += kind == Array ? ']' : '}';
  }
  QString write() const {
    QString out;
    write(out);
    return out;
  }
  static bool parse(const QString &text, Json &out) {
    qsizetype at = 0;
    if (!read(text, at, out, 0))
      return false;
    space(text, at);
    return at == text.size();
  }

private:
  static void space(const QString &t, qsizetype &i) {
    while (i < t.size() && (t[i] == ' ' || t[i] == '\n' || t[i] == '\r' || t[i] == '\t'))
      ++i;
  }
  static bool string(const QString &t, qsizetype &i, QString &out) {
    qsizetype run = ++i;
    for (; i < t.size(); ++i) {
      auto c = t[i];
      if (c == '"') {
        out += QStringView(t).mid(run, i - run);
        ++i;
        return true;
      }
      if (c.unicode() < 32)
        return false;
      if (c != '\\')
        continue;
      out += QStringView(t).mid(run, i - run);
      if (++i >= t.size())
        return false;
      static const QString from = "\"\\/bfnrt", to = "\"\\/\b\f\n\r\t";
      if (t[i] == 'u') {
        bool ok;
        out += QChar(QStringView(t).mid(i + 1, 4).toUShort(&ok, 16));
        if (!ok)
          return false;
        i += 4;
      } else if (auto k = from.indexOf(t[i]); k >= 0)
        out += to[k];
      else
        return false;
      run = i + 1;
    }
    return false;
  }
  static bool read(const QString &t, qsizetype &i, Json &out, int depth) {
    space(t, i);
    if (i >= t.size() || depth > 500)
      return false;
    auto c = t[i];
    if (c == '"') {
      out.kind = Text;
      return string(t, i, out.s);
    }
    if (c == '[' || c == '{') {
      out.kind = c == '[' ? Array : Object;
      QChar close = c == '[' ? ']' : '}';
      ++i;
      space(t, i);
      if (i < t.size() && t[i] == close) {
        ++i;
        return true;
      }
      for (;;) {
        QString key;
        space(t, i);
        if (out.kind == Object) {
          if (i >= t.size() || t[i] != '"' || !string(t, i, key))
            return false;
          space(t, i);
          if (i >= t.size() || t[i++] != ':')
            return false;
        }
        Json v;
        if (!read(t, i, v, depth + 1))
          return false;
        if (out.kind == Object)
          out.put(key, std::move(v));
        else
          out.items.push_back(std::move(v));
        space(t, i);
        if (i >= t.size())
          return false;
        if (t[i] == close) {
          ++i;
          return true;
        }
        if (t[i++] != ',')
          return false;
      }
    }
    for (auto [word, kind, n] : {std::tuple{"true", Bool, 1.}, {"false", Bool, 0.}, {"null", Null, 0.}})
      if (QStringView(t).mid(i).startsWith(QLatin1String(word))) {
        out.kind = kind;
        out.n = n;
        i += qsizetype(strlen(word));
        return true;
      }
    static const QRegularExpression number("-?(?:0|[1-9]\\d*)(?:\\.\\d+)?(?:[eE][-+]?\\d+)?");
    auto m = number.matchView(QStringView(t).mid(i, 400), 0, QRegularExpression::NormalMatch, QRegularExpression::AnchorAtOffsetMatchOption);
    if (!m.hasMatch())
      return false;
    out.kind = Number;
    out.n = m.capturedView().toDouble();
    i += m.capturedLength();
    return true;
  }
};
// Runs fn on the parsed text and returns its value, or "" for bad JSON.
template <class F> Value withJson(const Value &v, F fn) {
  Json j;
  if (!Json::parse(v.str(), j))
    return QString();
  return fn(j);
}
// 1 is the first item and -1 the last one.
qint64 place(const Value &v, size_t size) {
  double i = v.num();
  if (i > 0)
    --i;
  else if (i < 0)
    i += double(size);
  else
    return -1;
  return i == std::floor(i) && i >= 0 && i < double(size) ? qint64(i) : -1;
}
List *listNamed(Ctx &c, const QString &what) {
  for (auto t : {&c.t, &c.vm.stageTarget()})
    for (auto &l : t->lists)
      if (l && l->id == what)
        return l.get();
  for (auto t : {&c.t, &c.vm.stageTarget()})
    for (auto &l : t->lists)
      if (l && l->name == what)
        return l.get();
  return nullptr;
}

// ---------------------------------------------------------------- looks

void draw(Ctx &c) { c.vm.changed(c.t); }
QRgb cssRgb(const Value &v) {
  auto s = v.str();
  if (s.startsWith('#')) {
    QColor c(s.left(7));
    return c.isValid() ? c.rgb() : 0xff000000;
  }
  return quint32(qint64(v.num())) | 0xff000000u;
}
TextLook &textOf(Ctx &c) {
  if (!c.t.text) {
    c.t.text = std::make_shared<TextLook>();
    c.t.text->width = c.vm.opt.width;
  }
  return *c.t.text;
}
void showText(Ctx &c, const QString &s) {
  auto &t = textOf(c);
  t.anim = TextLook::Still;
  t.shown = true;
  t.text = s;
  draw(c);
}
void alignText(TextLook &t, const QString &how) { t.align = how == "center" ? 2 : how == "right" ? 1 : 0; }
bool animateText(Ctx &c, const QString &how) {
  auto &t = textOf(c);
  t.anim = TextLook::Still;
  int k = int(QStringList{"type", "rainbow", "zoom", "shake"}.indexOf(how));
  if (k < 0)
    return false;
  t.anim = TextLook::Anim(k + 1);
  t.start = c.vm.now();
  if (t.anim == TextLook::Type) {
    t.full = t.text;
    t.text = t.full.left(1);
  }
  draw(c);
  return true;
}
void untilStill(Ctx &c) {
  auto start = textOf(c).start;
  c.th.poll = [start](Ctx &x, Value &) { return !x.t.text || x.t.text->anim == TextLook::Still || x.t.text->start != start; };
}
double *duration(TextLook &t, const QString &how) { return how == "rainbow" ? &t.rainbow : how == "zoom" ? &t.zoom : how == "shake" ? &t.shake : nullptr; }
Vfx *vfxOf(Ctx &c) {
  if (c.t.stage())
    return nullptr;
  if (!c.t.vfx)
    c.t.vfx = std::make_shared<Vfx>();
  return c.t.vfx.get();
}
// Moves an effect or setting to a value over some seconds.
void tween(Ctx &c, bool param, int key, double to, double seconds, bool smooth) {
  auto v = vfxOf(c);
  if (!v || key < 0)
    return;
  auto put = [param, key](Vfx &x, double n) { param ? x.setParam(key, n) : x.set(key, n); };
  if (seconds <= 0) {
    put(*v, to);
    draw(c);
    return;
  }
  double from = param ? v->param[key] : v->fx[key], start = c.vm.now();
  c.th.poll = [=](Ctx &x, Value &) {
    double t = qBound(0., (x.vm.now() - start) / (seconds * 1000), 1.);
    if (auto live = vfxOf(x))
      put(*live, from + (to - from) * (smooth ? t * t * (3 - 2 * t) : t));
    draw(x);
    return t >= 1;
  };
}

// ---------------------------------------------------------------- assets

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
    if (type != "image/png") {
      data.clear();
      QBuffer b(&data);
      img.save(&b, "PNG");
    }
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

// ---------------------------------------------------------------- storage

QString storePath(Ctx &c) {
  return c.vm.storageDir + "/" + QString::fromLatin1(QCryptographicHash::hash(c.vm.storage.toUtf8(), QCryptographicHash::Sha1).toHex()) + ".json";
}
QJsonObject &store(Ctx &c) {
  auto &all = c.vm.stored;
  if (!all.contains(c.vm.storage)) {
    QJsonObject o;
    if (!c.vm.storageDir.isEmpty())
      if (QFile f(storePath(c)); f.open(QIODevice::ReadOnly))
        o = QJsonDocument::fromJson(f.readAll()).object();
    all[c.vm.storage] = o;
  }
  return all[c.vm.storage];
}
void keep(Ctx &c) {
  if (c.vm.storageDir.isEmpty())
    return;
  QDir().mkpath(c.vm.storageDir);
  QSaveFile f(storePath(c));
  if (f.open(QIODevice::WriteOnly)) {
    f.write(QJsonDocument(store(c)).toJson(QJsonDocument::Compact));
    f.commit();
  }
}

// ---------------------------------------------------------------- layers of characters

// Used by the "rngdepth" blocks: clones whose seat is 1 to 10 are characters.
struct Depth {
  Target &t;
  int seat = -1, owner = -1, depth = -1, fixed = -1, aura = -1;
  explicit Depth(Target &x) : t(x) {
    int *seats[] = {&seat, &owner, &depth, &fixed, &aura};
    const char *names[] = {"#복제본", "#원래 복제본", "#Y 좌표", "#레이어 고정", "#오라 이름"};
    for (int k = 0; k < 5; ++k)
      for (size_t i = 0; i < x.vars.size(); ++i)
        if (x.vars[i] && x.vars[i]->name == QString::fromUtf8(names[k]))
          *seats[k] = int(i);
  }
  static double num(Target &o, int i) { return i < 0 ? 0 : o.vars[size_t(i)]->value.num(); }
  static QString str(Target &o, int i) { return i < 0 ? QString() : o.vars[size_t(i)]->value.str(); }
};
void joinDepth(Ctx &c) {
  Depth d(c.t);
  if (d.seat < 0)
    return;
  int top = -1, now = -1;
  for (int i = 0; i < int(c.vm.order.size()); ++i) {
    auto &o = *c.vm.order[size_t(i)];
    if (&o == &c.t)
      now = i;
    else if (o.sprite == c.t.sprite && !o.original && Depth::num(o, d.seat) >= 1 && Depth::num(o, d.seat) <= 10)
      top = i;
  }
  c.vm.goLayer(&c.t, top < 0 ? int(c.vm.order.size()) : now < top ? top : top + 1);
}
void sortDepth(Ctx &c) {
  Depth d(c.t);
  if (d.seat < 0 || d.owner < 0 || d.depth < 0)
    return;
  struct Actor {
    int layer;
    double y, seat;
    std::vector<int> auras;
  };
  std::vector<Actor> actors;
  std::vector<int> auras;
  for (int i = 0; i < int(c.vm.order.size()); ++i) {
    auto &o = *c.vm.order[size_t(i)];
    if (o.sprite != c.t.sprite || o.original)
      continue;
    double n = Depth::num(o, d.seat);
    if (n >= 1 && n <= 10) {
      if (Depth::str(o, d.fixed) != "1")
        actors.push_back({i, Depth::num(o, d.depth), n, {}});
    } else if (n >= 2001 && n <= 2010 && !QStringList{"힘에오라", "퀘스트클리어"}.contains(Depth::str(o, d.aura)))
      auras.push_back(i);
  }
  auto far = [](auto &a, auto &b) { return a.y > b.y; };
  if (std::is_sorted(actors.begin(), actors.end(), far))
    return;
  for (int i : auras)
    for (auto &a : actors)
      if (a.seat == Depth::num(*c.vm.order[size_t(i)], d.owner)) {
        a.auras.push_back(i);
        break;
      }
  std::vector<int> places;
  for (auto &a : actors) {
    places.push_back(a.layer);
    places.insert(places.end(), a.auras.begin(), a.auras.end());
  }
  std::sort(places.begin(), places.end());
  std::stable_sort(actors.begin(), actors.end(), far);
  auto old = c.vm.order;
  size_t k = 0;
  for (auto &a : actors) {
    for (int i : a.auras)
      c.vm.order[size_t(places[k++])] = old[size_t(i)];
    c.vm.order[size_t(places[k++])] = old[size_t(a.layer)];
  }
  c.vm.redraw = true;
}
Json keysOf(const Json &j) {
  Json out;
  out.kind = Json::Array;
  for (size_t i = 0; i < j.items.size(); ++i)
    out.items.push_back(Json::from(j.list() ? QString::number(i) : j.keys[qsizetype(i)]));
  return out;
}
QString names(const QStringList &l) {
  Json j;
  j.kind = Json::Array;
  for (auto &s : l)
    j.items.push_back(Json::from(s));
  return j.write();
}
} // namespace

#define DO [](Ctx & c, Value * a) -> Value
#define IGNORE (void)c, (void)a
void addNativePrimitives(QHash<QString, PrimDef> &t) {
  // ---- temporary variables
  t["#eachThreadVariable"] = {DO { c.th.temps[a[1].str()] = a[0]; return {}; }, {}};
  t["lmsTempVars2_setThreadVariable"] = {DO { c.th.temps[a[0].str()] = a[1]; return {}; }, {"VAR", "STRING"}};
  t["lmsTempVars2_changeThreadVariable"] = {DO { auto &v = c.th.temps[a[0].str()]; v = v.num() + a[1].num(); return {}; }, {"VAR", "NUM"}};
  t["lmsTempVars2_getThreadVariable"] = {DO { return c.th.temps.value(a[0].str(), QString()); }, {"VAR"}};
  t["lmsTempVars2_threadVariableExists"] = {DO { return c.th.temps.contains(a[0].str()); }, {"VAR"}};
  t["lmsTempVars2_listThreadVariables"] = {DO { IGNORE; return QStringList(c.th.temps.keys()).join(","); }, {}};
  t["lmsTempVars2_setRuntimeVariable"] = {DO { c.vm.temps[a[0].str()] = a[1]; return {}; }, {"VAR", "STRING"}};
  t["lmsTempVars2_changeRuntimeVariable"] = {DO { auto &v = c.vm.temps[a[0].str()]; v = v.num() + a[1].num(); return {}; }, {"VAR", "NUM"}};
  t["lmsTempVars2_getRuntimeVariable"] = {DO { return c.vm.temps.value(a[0].str(), QString()); }, {"VAR"}};
  t["lmsTempVars2_runtimeVariableExists"] = {DO { return c.vm.temps.contains(a[0].str()); }, {"VAR"}};
  t["lmsTempVars2_deleteRuntimeVariable"] = {DO { c.vm.temps.remove(a[0].str()); return {}; }, {"VAR"}};
  t["lmsTempVars2_deleteAllRuntimeVariables"] = {DO { IGNORE; c.vm.temps.clear(); return {}; }, {}};
  t["lmsTempVars2_listRuntimeVariables"] = {DO { IGNORE; return QStringList(c.vm.temps.keys()).join(","); }, {}};
  // ---- stretch
  t["stretch_setStretch"] = {DO { c.t.stretchX = a[0].num(); c.t.stretchY = a[1].num(); draw(c); return {}; }, {"X", "Y"}};
  t["stretch_changeStretch"] = {DO { c.t.stretchX += a[0].num(); c.t.stretchY += a[1].num(); draw(c); return {}; }, {"DX", "DY"}};
  t["stretch_setStretchX"] = {DO { c.t.stretchX = a[0].num(); draw(c); return {}; }, {"X"}};
  t["stretch_setStretchY"] = {DO { c.t.stretchY = a[0].num(); draw(c); return {}; }, {"Y"}};
  t["stretch_changeStretchX"] = {DO { c.t.stretchX += a[0].num(); draw(c); return {}; }, {"DX"}};
  t["stretch_changeStretchY"] = {DO { c.t.stretchY += a[0].num(); draw(c); return {}; }, {"DY"}};
  t["stretch_getX"] = {DO { IGNORE; return c.t.stretchX; }, {}};
  t["stretch_getY"] = {DO { IGNORE; return c.t.stretchY; }, {}};
  // ---- text
  t["text_setText"] = {DO { showText(c, a[0].str()); return {}; }, {"TEXT"}};
  t["text_animateText"] = t["text_animateTextInput"] = {
      DO { showText(c, a[1].str()); if (animateText(c, a[0].str())) untilStill(c); return {}; }, {"ANIMATE", "TEXT"}};
  t["text_clearText"] = {DO { IGNORE; if (c.t.text) { c.t.text->shown = false; c.t.text->anim = TextLook::Still; draw(c); } return {}; }, {}};
  t["text_addLine"] = {DO { auto old = textOf(c).text; showText(c, old.isEmpty() ? a[0].str() : old + "\n" + a[0].str()); return {}; }, {"TEXT"}};
  t["text_setFont"] = t["text_setFontInput"] = {
      DO {
        static const QStringList all = {"Sans Serif", "Serif", "Handwriting", "Marker", "Curly", "Pixel", "Scratch"};
        auto f = a[0].str();
        while (f == "Random" || (a[0].str() == "Random" && f == textOf(c).font))
          f = all[QRandomGenerator::global()->bounded(int(all.size()))];
        textOf(c).font = f;
        draw(c);
        return {};
      },
      {"FONT"}};
  t["text_setColor"] = {DO { textOf(c).color = a[0].str(); draw(c); return {}; }, {"COLOR"}};
  t["text_setWidth"] = t["text_setWidthInput"] = {DO { textOf(c).width = a[0].num(); alignText(textOf(c), a[1].str()); draw(c); return {}; }, {"WIDTH", "ALIGN"}};
  t["text_setWidthValue"] = {DO { textOf(c).width = a[0].num(); draw(c); return {}; }, {"WIDTH"}};
  t["text_resetWidth"] = {DO { IGNORE; textOf(c).width = c.vm.opt.width; draw(c); return {}; }, {}};
  t["text_setAlignment"] = {DO { alignText(textOf(c), a[0].str()); draw(c); return {}; }, {"ALIGN"}};
  t["text_setOutlineWidth"] = {DO { textOf(c).outline = qMax(0., a[0].num()); draw(c); return {}; }, {"WIDTH"}};
  t["text_setOutlineColor"] = {DO { textOf(c).outlineColor = a[0].str(); draw(c); return {}; }, {"COLOR"}};
  t["text_startAnimate"] = {DO { if (c.t.words()) animateText(c, a[0].str()); return {}; }, {"ANIMATE"}};
  t["text_animateUntilDone"] = {DO { if (c.t.words() && animateText(c, a[0].str())) untilStill(c); return {}; }, {"ANIMATE"}};
  t["text_isAnimating"] = {DO { IGNORE; return c.t.text && c.t.text->anim != TextLook::Still; }, {}};
  t["text_setAnimateDuration"] = {DO { if (auto d = duration(textOf(c), a[0].str())) *d = a[1].num() * 1000; return {}; }, {"ANIMATE", "NUM"}};
  t["text_getAnimateDuration"] = {DO { auto d = duration(textOf(c), a[0].str()); return d ? Value(*d / 1000) : Value(QString()); }, {"ANIMATE"}};
  t["text_resetAnimateDuration"] = {DO { if (auto d = duration(textOf(c), a[0].str())) *d = a[0].str() == "rainbow" ? 2000 : 500; return {}; }, {"ANIMATE"}};
  t["text_setShakeIntensity"] = {DO { textOf(c).force = a[0].num(); return {}; }, {"NUM"}};
  t["text_setTypeDelay"] = {DO { textOf(c).delay = a[0].num() * 1000; return {}; }, {"NUM"}};
  t["text_resetTypeDelay"] = {DO { IGNORE; textOf(c).delay = 1000 / 15.; return {}; }, {}};
  t["text_getTypeDelay"] = {DO { IGNORE; return textOf(c).delay / 1000; }, {}};
  t["text_textActive"] = {DO { IGNORE; return c.t.words(); }, {}};
  t["text_getDisplayedText"] = {DO { IGNORE; return c.t.text ? c.t.text->text : QString(); }, {}};
  t["text_getLines"] = {DO { IGNORE; return c.t.words() ? int(c.t.text->text.count('\n')) + 1 : 0; }, {}};
  t["text_getLinesV2"] = {
      DO {
        if (!c.t.words())
          return 0;
        if (a[0].str() != "with word wrap")
          return int(c.t.text->text.count('\n')) + 1;
        QSizeF size;
        QPointF center;
        c.vm.shape(c.t, size, center);
        return int(c.t.text->lines.size());
      },
      {"WITH_WORD_WRAP"}};
  t["text_getTextAttribute"] = {
      DO {
        auto &x = textOf(c);
        auto k = a[0].str();
        if (k == "font") return x.font;
        if (k == "color") return x.color;
        if (k == "width") return x.width;
        if (k == "outline color") return x.outlineColor;
        if (k == "outline width") return x.outline;
        if (k == "alignment") return x.align == 0 ? "left" : x.align == 1 ? "right" : "center";
        return QString();
      },
      {"ATTRIBUTE"}};
  // ---- clipping and blending
  t["xeltallivclipblend_setClipbox"] = {
      DO {
        double x1 = a[0].num(), y1 = a[1].num(), x2 = a[2].num(), y2 = a[3].num();
        // An empty box still hides the sprite, so it must not look like "off".
        c.t.clip = QRectF(QPointF(qMin(x1, x2), -qMax(y1, y2)), QPointF(qMax(x1, x2), -qMin(y1, y2)));
        if (c.t.clip.width() == 0 && c.t.clip.height() == 0)
          c.t.clip.setWidth(1e-6);
        draw(c);
        return {};
      },
      {"X1", "Y1", "X2", "Y2"}};
  t["xeltallivclipblend_clearClipbox"] = {DO { IGNORE; c.t.clip = {}; draw(c); return {}; }, {}};
  t["xeltallivclipblend_getClipbox"] = {
      DO {
        auto &b = c.t.clip;
        auto k = a[0].str();
        if (b.isNull()) return QString();
        return k == "width" ? b.width() : k == "height" ? b.height() : k == "min x" ? b.left() : k == "min y" ? -b.bottom()
             : k == "max x" ? b.right() : -b.top();
      },
      {"PROP"}};
  t["xeltallivclipblend_setBlend2"] = {
      DO {
        static const QStringList all = {"default", "default behind", "additive", "additive with alpha", "subtract", "subtract with alpha",
                                        "multiply", "invert", "mask", "erase"};
        if (!c.t.stage() && all.contains(a[0].str())) {
          c.t.blend = a[0].str();
          draw(c);
        }
        return {};
      },
      {"BLENDMODE"}};
  t["xeltallivclipblend_setBlend"] = t["xeltallivclipblend_setBlend2"];
  t["xeltallivclipblend_getBlend"] = {DO { IGNORE; return c.t.blend; }, {}};
  // ---- tint and pixel effects
  t["SPtintOnly_tintSprite"] = {
      DO {
        auto n = a[0].str();
        auto x = n == "_myself_" ? &c.t : n == "_stage_" ? &c.vm.stageTarget() : c.vm.findTarget(n);
        if (x) {
          x->tint = cssRgb(a[1]);
          c.vm.changed(*x);
        }
        return {};
      },
      {"TARGET", "COLOR"}};
  t["spritevfx_setEffect"] = {DO { int k = Vfx::find(Vfx::effects(), a[0].str()); if (auto v = k < 0 ? nullptr : vfxOf(c)) { v->set(k, a[1].num()); draw(c); } return {}; }, {"EFFECT", "VALUE"}};
  t["spritevfx_changeEffect"] = {DO { int k = Vfx::find(Vfx::effects(), a[0].str()); if (auto v = k < 0 ? nullptr : vfxOf(c)) { v->set(k, v->fx[k] + a[1].num()); draw(c); } return {}; }, {"EFFECT", "VALUE"}};
  t["spritevfx_getEffect"] = {DO { int k = Vfx::find(Vfx::effects(), a[0].str()); return k >= 0 && c.t.vfx ? c.t.vfx->fx[k] : 0; }, {"EFFECT"}};
  t["spritevfx_animateEffect"] = {DO { tween(c, false, Vfx::find(Vfx::effects(), a[0].str()), a[1].num(), a[2].num(), a[3].str() != "linear"); return {}; }, {"EFFECT", "VALUE", "SECS", "EASE"}};
  t["spritevfx_animateParam"] = {DO { tween(c, true, Vfx::find(Vfx::params(), a[0].str()), a[1].num(), a[2].num(), a[3].str() != "linear"); return {}; }, {"PARAM", "VALUE", "SECS", "EASE"}};
  t["spritevfx_setParam"] = {DO { int k = Vfx::find(Vfx::params(), a[0].str()); if (auto v = k < 0 ? nullptr : vfxOf(c)) { v->setParam(k, a[1].num()); draw(c); } return {}; }, {"PARAM", "VALUE"}};
  t["spritevfx_getParam"] = {DO { int k = Vfx::find(Vfx::params(), a[0].str()); return k < 0 ? 0 : c.t.vfx ? c.t.vfx->param[k] : Vfx().param[k]; }, {"PARAM"}};
  t["spritevfx_setColor"] = {DO { int k = int(Vfx::inks().indexOf(a[0].str())); if (auto v = k < 0 ? nullptr : vfxOf(c)) { v->ink[k] = cssRgb(a[1]); ++v->serial; draw(c); } return {}; }, {"COLORTYPE", "COLOR"}};
  t["spritevfx_getColor"] = {DO { int k = int(Vfx::inks().indexOf(a[0].str())); return k < 0 ? QString() : QColor(c.t.vfx ? c.t.vfx->ink[k] : Vfx().ink[k]).name(); }, {"COLORTYPE"}};
  t["spritevfx_clearEffects"] = {DO { IGNORE; if (c.t.vfx) { c.t.vfx->reset(); draw(c); } return {}; }, {}};
  t["spritevfx_clearAllEffects"] = {DO { IGNORE; for (auto &o : c.vm.order) if (o->vfx) o->vfx->reset(); c.vm.redraw = true; return {}; }, {}};
  t["spritevfx_setGradientSource"] = {
      DO {
        int k = int(QStringList{"luminance", "x", "y"}.indexOf(a[0].str()));
        if (auto v = vfxOf(c)) {
          v->setParam(Vfx::Source, k < 0 ? std::round(a[0].num()) : k);
          draw(c);
        }
        return {};
      },
      {"SOURCE"}};
  t["spritevfx_isWorking"] = {DO { IGNORE; return true; }, {}};
  t["spritevfx_getError"] = {DO { IGNORE; return QString(); }, {}};
  // ---- JSON
  t["skyhigh173JSON_json_is_valid"] = {DO { IGNORE; Json j; return Json::parse(a[0].str(), j) && j.nested(); }, {"json"}};
  t["skyhigh173JSON_json_is"] = {DO { IGNORE; Json j; return Json::parse(a[0].str(), j) && j.nested() && (a[1].str() == "Array") == j.list(); }, {"json", "types"}};
  t["skyhigh173JSON_json_new"] = {DO { IGNORE; return a[0].str() == "Object" ? "{}" : a[0].str() == "Array" ? "[]" : ""; }, {"json"}};
  t["skyhigh173JSON_json_minify"] = {DO { IGNORE; return withJson(a[0], [](Json &j) { return Value(j.write()); }); }, {"json"}};
  t["skyhigh173JSON_json_get"] = {
      DO {
        IGNORE;
        return withJson(a[1], [&](Json &j) {
          if (j.list() && a[0].str() == "length")
            return Value(double(j.items.size()));
          auto v = j.nested() ? j.find(a[0].str()) : nullptr;
          return v ? v->value() : Value(QString());
        });
      },
      {"item", "json"}};
  t["skyhigh173JSON_json_set"] = {DO { IGNORE; return withJson(a[2], [&](Json &j) { if (j.nested()) j.put(a[0].str(), Json::guess(a[1])); return Value(j.write()); }); }, {"item", "value", "json"}};
  t["skyhigh173JSON_json_delete"] = {DO { IGNORE; return withJson(a[1], [&](Json &j) { if (j.nested()) j.drop(a[0].str()); return Value(j.write()); }); }, {"item", "json"}};
  t["skyhigh173JSON_json_has_key"] = {DO { IGNORE; Json j; return Json::parse(a[0].str(), j) && j.nested() && j.find(a[1].str()); }, {"json", "key"}};
  t["skyhigh173JSON_json_has_value"] = {
      DO {
        IGNORE;
        Json j, v = Json::guess(a[1]);
        if (!Json::parse(a[0].str(), j))
          return false;
        if (j.kind == Json::Text)
          return j.s.contains(a[1].str());
        return j.list() && std::any_of(j.items.begin(), j.items.end(), [&](auto &x) { return x.same(v); });
      },
      {"json", "value"}};
  t["skyhigh173JSON_json_length"] = t["skyhigh173JSON_json_jlength"] = {
      DO {
        IGNORE;
        Json j;
        if (!Json::parse(a[0].str(), j) || j.kind == Json::Null)
          return " ";
        return j.kind == Json::Text ? double(j.s.size()) : double(j.items.size());
      },
      {"json"}};
  t["skyhigh173JSON_json_get_all"] = {
      DO {
        IGNORE;
        return withJson(a[1], [&](Json &j) {
          auto keys = keysOf(j), out = keys;
          auto what = a[0].str();
          for (size_t i = 0; i < j.items.size() && what != "keys"; ++i) {
            auto v = j.items[i].kind == Json::Null ? Json::from(QString()) : j.items[i];
            if (what == "values")
              out.items[i] = v;
            else {
              Json pair;
              pair.kind = Json::Array;
              pair.items = {keys.items[i], v};
              out.items[i] = pair;
            }
          }
          return Value(what == "keys" || what == "values" || what == "datas" ? out.write() : QString());
        });
      },
      {"Stype", "json"}};
  t["skyhigh173JSON_json_equal"] = {DO { IGNORE; Json x, y; return Json::parse(a[0].str(), x) && Json::parse(a[2].str(), y) && x.equal(y) == (a[1].str() == "="); }, {"json1", "equal", "json2"}};
  t["skyhigh173JSON_json_array_get"] = {DO { IGNORE; return withJson(a[1], [&](Json &j) { auto i = j.list() ? place(a[0], j.items.size()) : -1; return i < 0 ? Value(QString()) : j.items[size_t(i)].value(); }); }, {"item", "json"}};
  t["skyhigh173JSON_json_array_push"] = {DO { IGNORE; return withJson(a[1], [&](Json &j) { if (!j.list()) return Value(QString()); j.items.push_back(Json::guess(a[0])); return Value(j.write()); }); }, {"item", "json"}};
  t["skyhigh173JSON_json_array_set"] = {DO { IGNORE; return withJson(a[2], [&](Json &j) { if (j.nested()) j.put(formatNumber(a[1].num() - 1), Json::guess(a[0])); return Value(j.write()); }); }, {"item", "pos", "json"}};
  t["skyhigh173JSON_json_array_insert"] = {
      DO {
        IGNORE;
        return withJson(a[2], [&](Json &j) {
          if (!j.list())
            return Value(QString());
          double n = double(j.items.size()), i = std::trunc(a[1].num() - 1);
          i = i < 0 ? qMax(0., n + i) : qMin(i, n);
          j.items.insert(j.items.begin() + qint64(i), Json::guess(a[0]));
          return Value(j.write());
        });
      },
      {"item", "pos", "json"}};
  t["skyhigh173JSON_json_array_delete"] = {
      DO {
        IGNORE;
        return withJson(a[1], [&](Json &j) {
          if (!j.list())
            return Value(QString());
          double n = double(j.items.size()), i = std::trunc(a[0].num() - 1);
          i = i < 0 ? qMax(0., n + i) : i;
          if (i < n)
            j.items.erase(j.items.begin() + qint64(i));
          return Value(j.write());
        });
      },
      {"item", "json"}};
  t["skyhigh173JSON_json_array_remove_all"] = {DO { IGNORE; return withJson(a[1], [&](Json &j) { if (!j.list()) return Value(QString()); auto v = Json::guess(a[0]); std::erase_if(j.items, [&](auto &x) { return x.same(v); }); return Value(j.write()); }); }, {"item", "json"}};
  t["skyhigh173JSON_json_array_itemH"] = {
      DO {
        IGNORE;
        return withJson(a[1], [&](Json &j) {
          if (!j.list())
            return Value(QString());
          auto v = Json::guess(a[0]);
          auto it = std::find_if(j.items.begin(), j.items.end(), [&](auto &x) { return x.same(v); });
          return Value(it == j.items.end() ? "0" : QString::number(it - j.items.begin() + 1));
        });
      },
      {"item", "json"}};
  t["skyhigh173JSON_json_array_reverse"] = {DO { IGNORE; return withJson(a[0], [](Json &j) { if (!j.list()) return Value(QString()); std::reverse(j.items.begin(), j.items.end()); return Value(j.write()); }); }, {"json"}};
  t["skyhigh173JSON_json_array_concat"] = {
      DO {
        IGNORE;
        return withJson(a[0], [&](Json &j) {
          Json k;
          if (!j.list() || !Json::parse(a[1].str(), k))
            return Value(QString());
          if (k.list())
            j.items.insert(j.items.end(), k.items.begin(), k.items.end());
          else
            j.items.push_back(k);
          return Value(j.write());
        });
      },
      {"json", "json2"}};
  t["skyhigh173JSON_json_merge"] = {
      DO {
        IGNORE;
        return withJson(a[0], [&](Json &j) {
          Json k;
          if (!Json::parse(a[1].str(), k) || j.kind != k.kind || !j.nested())
            return Value(QString());
          if (j.list())
            j.items.insert(j.items.end(), k.items.begin(), k.items.end());
          else
            for (size_t i = 0; i < k.items.size(); ++i)
              j.put(k.keys[qsizetype(i)], k.items[i]);
          return Value(j.write());
        });
      },
      {"json1", "json2"}};
  t["skyhigh173JSON_json_vm_getlist"] = {
      DO {
        auto l = listNamed(c, a[0].str());
        if (!l)
          return QString();
        Json j;
        j.kind = Json::Array;
        for (auto &v : l->items)
          j.items.push_back(Json::from(v));
        return j.write();
      },
      {"list"}};
  t["skyhigh173JSON_json_vm_setlist"] = {
      DO {
        auto l = listNamed(c, a[0].str());
        Json j;
        if (l && Json::parse(a[1].str(), j) && j.list()) {
          l->items.clear();
          for (auto &v : j.items)
            l->items.push_back(v.value());
          ++l->revision;
          c.vm.redraw = true;
        }
        return {};
      },
      {"list", "json"}};
  // ---- maths
  t["truefantommath_exponent_block"] = {DO { IGNORE; return std::pow(a[0].num(), a[1].num()); }, {"A", "B"}};
  t["truefantommath_root_block"] = {DO { IGNORE; return std::pow(a[1].num(), 1 / a[0].num()); }, {"A", "B"}};
  t["truefantommath_negative_block"] = {DO { IGNORE; return 0 - a[0].num(); }, {"A"}};
  t["truefantommath_more_or_equal_block"] = {DO { IGNORE; return Value::compare(a[0], a[1]) >= 0; }, {"A", "B"}};
  t["truefantommath_less_or_equal_block"] = {DO { IGNORE; return Value::compare(a[0], a[1]) <= 0; }, {"A", "B"}};
  t["truefantommath_not_equal_block"] = {DO { IGNORE; return Value::compare(a[0], a[1]) != 0; }, {"A", "B"}};
  t["truefantommath_nand_block"] = {DO { IGNORE; return !(a[0].truthy() && a[1].truthy()); }, {"A", "B"}};
  t["truefantommath_nor_block"] = {DO { IGNORE; return !(a[0].truthy() || a[1].truthy()); }, {"A", "B"}};
  t["truefantommath_xor_block"] = {DO { IGNORE; return a[0].truthy() != a[1].truthy(); }, {"A", "B"}};
  t["truefantommath_xnor_block"] = {DO { IGNORE; return a[0].truthy() == a[1].truthy(); }, {"A", "B"}};
  t["truefantommath_clamp_block"] = {DO { IGNORE; return Value::compare(a[0], a[1]) < 0 ? a[1] : Value::compare(a[0], a[2]) > 0 ? a[2] : a[0]; }, {"A", "B", "C"}};
  t["truefantommath_scale_block"] = {DO { IGNORE; return (a[0].num() - a[1].num()) * (a[4].num() - a[3].num()) / (a[2].num() - a[1].num()) + a[3].num(); }, {"A", "m1", "M1", "m2", "M2"}};
  t["truefantommath_trunc_block"] = {DO { IGNORE; return std::trunc(a[0].num()); }, {"A"}};
  t["truefantommath_trunc2_block"] = {DO { IGNORE; double k = std::pow(10, qMax(0., std::floor(a[1].num()))); return std::isinf(k) ? a[0].num() : std::trunc(a[0].num() * k) / k; }, {"A", "B"}};
  t["truefantommath_is_multiple_of_block"] = {DO { IGNORE; return std::fmod(a[0].num(), a[1].num()) == 0; }, {"A", "B"}};
  t["truefantommath_log_with_base_block"] = {DO { IGNORE; return std::log(a[0].num()) / std::log(a[1].num()); }, {"A", "B"}};
  auto exact = [](const Value *a) {
    auto number = [](const Value &v) { return v.isStr() && v.isBlank() ? double(NAN) : v.jsNum(); };
    double x = number(a[0]), y = number(a[1]);
    return std::isnan(x) || std::isnan(y) ? a[0].str() == a[1].str() : x == y;
  };
  static auto same = exact;
  t["truefantommath_exactly_equal_block"] = {DO { IGNORE; return same(a); }, {"A", "B"}};
  t["truefantommath_not_exactly_equal_block"] = {DO { IGNORE; return !same(a); }, {"A", "B"}};
  t["truefantommath_almost_equal_block"] = {DO { IGNORE; return std::fabs(Value::compare(a[0], a[1])) <= .5; }, {"A", "B"}};
  t["truefantommath_not_almost_equal_block"] = {DO { IGNORE; return !(std::fabs(Value::compare(a[0], a[1])) <= .5); }, {"A", "B"}};
  t["truefantommath_between_or_equal"] = {DO { IGNORE; return Value::compare(a[0], a[1]) <= 0 && Value::compare(a[1], a[2]) <= 0; }, {"A", "B", "C"}};
  t["truefantommath_between"] = {DO { IGNORE; return Value::compare(a[0], a[1]) < 0 && Value::compare(a[1], a[2]) < 0; }, {"A", "B", "C"}};
  t["truefantommath_exactly_cont_block"] = {DO { IGNORE; return a[0].str().contains(a[1].str()); }, {"A", "B"}};
  t["truefantommath_sign_of"] = {DO { IGNORE; double x = a[0].num(); return double((x > 0) - (x < 0)); }, {"A"}};
  t["truefantommath_true_math_op"] = {DO {
      IGNORE;
      auto f = a[0].str().toLower();
      double x = a[1].num();
      return f == "sin" ? std::sin(x) : f == "cos" ? std::cos(x) : f == "tan" ? std::tan(x)
             : f == "asin" ? std::asin(x) : f == "acos" ? std::acos(x) : f == "atan" ? std::atan(x) : 0.;
    }, {"OPERATOR", "NUM"}};
  t["truefantommath_is_int_block"] = {DO { IGNORE; double x = a[0].jsNum(); return !std::isnan(x) && !a[0].isBlank() && x == std::trunc(x) && !(a[0].isStr() && a[0].str().contains('.')); }, {"A"}};
  t["truefantommath_is_float_block"] = {DO { IGNORE; double x = a[0].jsNum(); return !std::isnan(x) && !a[0].isBlank() && (x != std::trunc(x) || (a[0].isStr() && a[0].str().contains('.'))); }, {"A"}};
  t["truefantommath_is_safe_number_block"] = {DO { IGNORE; double x = a[0].num(); return x == std::trunc(x) && std::fabs(x) <= 9007199254740991.; }, {"A"}};
  t["truefantommath_pi_block"] = {DO { IGNORE; return M_PI; }, {}};
  t["truefantommath_e_block"] = {DO { IGNORE; return M_E; }, {}};
  t["truefantommath_infinity_block"] = {DO { IGNORE; return INFINITY; }, {}};
  t["truefantommath_is_number_block"] = {DO { IGNORE; return !std::isnan(a[0].jsNum()); }, {"A"}};
  // ---- clones, storage, files
  // Clones of the running sprite, oldest first. Variables are given by id.
  static auto clonesOf = [](VM &vm, const SpriteP &s) {
    std::vector<TargetP> out;
    for (auto &o : vm.order)
      if (o->sprite == s && !o->original)
        out.push_back(o);
    std::sort(out.begin(), out.end(), [](auto &x, auto &y) { return x->born < y->born; });
    return out;
  };
  static auto variable = [](VM &vm, Target &t, const Value &id) -> Value * {
    auto key = id.str();
    for (auto o : {&t, &vm.stageTarget()})
      for (auto &v : o->vars)
        if (v && !key.isEmpty() && v->id == key)
          return &v->value;
    return nullptr;
  };
  static auto matching = [](Ctx &c, const Value &id, const Value &wanted) {
    auto all = clonesOf(c.vm, c.t.sprite);
    std::erase_if(all, [&](auto &o) {
      auto v = variable(c.vm, *o, id);
      return !v || Value::compare(*v, wanted) != 0;
    });
    return all;
  };
  static auto original = [](Ctx &c) -> Target * {
    for (auto &o : c.vm.order)
      if (o->sprite == c.t.sprite && o->original)
        return o.get();
    return nullptr;
  };
  static auto thing = [](Target *t, const QString &what) -> Value {
    return !t ? Value(QString()) : what == "x position" ? Value(t->x) : what == "y position" ? Value(t->y)
           : what == "direction" ? Value(t->dir) : what == "costume num" ? Value(t->costume + 1)
           : what == "costume name" ? Value(t->skin() ? t->skin()->name : QString())
           : what == "size" ? Value(t->size) : what == "volume" ? Value(t->volume) : Value(QString());
  };
  static auto stopScripts = [](Ctx &c, Target *t) {
    for (auto &th : c.vm.threads)
      if (th->target.get() == t) {
        th->done = true;
        th->poll = nullptr;
      }
  };
  static auto cloneWith = [](Ctx &c, Target *from, const Value *a) {
    if (auto made = from ? c.vm.clone(*from) : nullptr)
      if (auto v = variable(c.vm, *made, a[0]))
        *v = a[1];
  };
  t["lmsclonesplus_whenCloneStartsWithVar"] = {DO { auto v = c.t.original ? nullptr : variable(c.vm, c.t, a[0]); return v && Value::compare(*v, a[1]) == 0; }, {"INPUTA", "INPUTB"}};
  t["lmsclonesplus_createCloneOfMyselfWithVar"] = {DO { cloneWith(c, &c.t, a); return {}; }, {"INPUTA", "INPUTB"}};
  t["lmsclonesplus_createCloneWithVar"] = {DO { cloneWith(c, original(c), a); return {}; }, {"INPUTA", "INPUTB"}};
  t["lmsclonesplus_touchingCloneWithVar"] = {DO {
      for (auto &o : matching(c, a[0], a[1]))
        if (o.get() != &c.t && o->visible && c.vm.touches(c.t, *o))
          return true;
      return false;
    }, {"INPUTA", "INPUTB"}};
  t["lmsclonesplus_touchingMainSprite"] = {DO { IGNORE; auto o = original(c); return !c.t.original && o && o->visible && c.vm.touches(c.t, *o); }, {}};
  t["lmsclonesplus_setVariableOfClone"] = {DO {
      for (auto &o : matching(c, a[2], a[3]))
        if (auto v = variable(c.vm, *o, a[0]))
          *v = a[1];
      return {};
    }, {"INPUTA", "INPUTB", "INPUTC", "INPUTD"}};
  t["lmsclonesplus_getVariableOfClone"] = {DO {
      auto all = matching(c, a[1], a[2]);
      auto v = all.empty() ? nullptr : variable(c.vm, *all.front(), a[0]);
      return v ? *v : Value(QString());
    }, {"INPUTA", "INPUTB", "INPUTC"}};
  t["lmsclonesplus_setVariableOfMainSprite"] = {DO { auto o = original(c); if (auto v = o ? variable(c.vm, *o, a[0]) : nullptr) *v = a[1]; return {}; }, {"INPUTA", "INPUTB"}};
  t["lmsclonesplus_getVariableOfMainSprite"] = {DO { auto o = original(c); auto v = o ? variable(c.vm, *o, a[0]) : nullptr; return v ? *v : Value(QString()); }, {"INPUT"}};
  t["lmsclonesplus_cloneExists"] = {DO { return !matching(c, a[0], a[1]).empty(); }, {"INPUTA", "INPUTB"}};
  t["lmsclonesplus_getThingOfClone"] = {DO { auto all = matching(c, a[1], a[2]); return thing(all.empty() ? nullptr : all.front().get(), a[0].str()); }, {"INPUTA", "INPUTB", "INPUTC"}};
  t["lmsclonesplus_getThingOfMainSprite"] = {DO { return thing(original(c), a[0].str()); }, {"INPUT"}};
  t["lmsclonesplus_stopScriptsInSprite"] = {DO { if (auto o = c.vm.findTarget(a[0].str())) stopScripts(c, o); return {}; }, {"INPUT"}};
  t["lmsclonesplus_stopScriptsInClone"] = {DO { for (auto &o : matching(c, a[0], a[1])) stopScripts(c, o.get()); return {}; }, {"INPUTA", "INPUTB"}};
  t["lmsclonesplus_stopScriptsInMainSprite"] = {DO { IGNORE; stopScripts(c, original(c)); return {}; }, {}};
  t["lmsclonesplus_deleteClonesInSprite"] = {DO {
      if (auto o = c.vm.findTarget(a[0].str()))
        for (auto &x : clonesOf(c.vm, o->sprite))
          c.vm.removeClone(x.get());
      return {};
    }, {"INPUT"}};
  t["lmsclonesplus_deleteCloneWithVar"] = {DO { for (auto &o : matching(c, a[0], a[1])) c.vm.removeClone(o.get()); return {}; }, {"INPUTA", "INPUTB"}};
  t["lmsclonesplus_spriteCloneCount"] = {DO { auto o = c.vm.findTarget(a[0].str()); return o ? double(clonesOf(c.vm, o->sprite).size()) : 0.; }, {"INPUT"}};
  t["lmsclonesplus_isClone"] = {DO { IGNORE; return !c.t.original; }, {}};
  t["lmsclonesplus_cloneCount"] = {DO { IGNORE; return c.vm.cloneCount(); }, {}};
  t["localstorage_setProjectId"] = {DO { c.vm.storage = a[0].str(); return {}; }, {"ID"}};
  t["localstorage_get"] = {DO { return Value::fromJson(store(c).value(a[0].str())); }, {"KEY"}};
  t["localstorage_set"] = {DO { store(c)[a[0].str()] = a[1].json(); keep(c); return {}; }, {"KEY", "VALUE"}};
  t["localstorage_remove"] = {DO { store(c).remove(a[0].str()); keep(c); return {}; }, {"KEY"}};
  t["localstorage_removeAll"] = {DO { IGNORE; store(c) = {}; keep(c); return {}; }, {}};
  t["localstorage_getAll"] = {DO { IGNORE; return names(store(c).keys()); }, {}};
  t["localstorage_keyCount"] = {DO { IGNORE; return int(store(c).size()); }, {}};
  t["localstorage_itemOfKey"] = {DO { return store(c).keys().value(int(qBound(0., a[0].num(), 1e9)) - 1); }, {"NUM"}};
  t["files_download"] = {DO { emit c.vm.saveWanted(a[0].str(), a[1].str()); return {}; }, {"text", "file"}};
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
  t["AssetsManager_getAllCostumes"] = {DO { IGNORE; QStringList l; for (auto &o : c.t.sprite->costumes) l << o->name; return names(l); }, {}};
  t["AssetsManager_getAllSounds"] = {DO { IGNORE; QStringList l; for (auto &o : c.t.sprite->sounds) l << o.name; return names(l); }, {}};
  t["AssetsManager_getAllSprites"] = {DO { IGNORE; QStringList l; for (auto &o : c.vm.order) if (o->original && !o->stage()) l << o->sprite->name; return names(l); }, {}};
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
  // ---- drawing order
  t["rngdepth_sort"] = {DO { IGNORE; sortDepth(c); return {}; }, {}};
  t["rngdepth_join"] = {DO { IGNORE; joinDepth(c); return {}; }, {}};
  // ---- the blocks of RNG Unlimited, which joined the ones above under one name
  for (auto [name, old] : {std::pair{"tintSprite", "SPtintOnly_tintSprite"}, {"readTextFile", "textloader_readTextFile"}, {"readTextUrl", "textloader_readTextUrl"},
                           {"prefetch", "textloader_prefetch"}, {"depthSort", "rngdepth_sort"}, {"depthJoin", "rngdepth_join"}}) {
    auto same = t[old];
    t["rng_" + QString(name)] = same;
  }
  static const auto sharpen = [](Ctx &c, const QString &start, bool all) {
    for (auto &x : c.t.sprite->costumes)
      if (x->name.startsWith(start) && (all || !x->name.endsWith('C')))
        x->sharp = true;
    c.vm.changed(c.t);
  };
  t["rng_mapSharpen"] = {DO { sharpen(c, a[0].str(), false); return {}; }, {"PREFIX"}};
  t["rng_mapExact"] = {DO { sharpen(c, a[0].str(), true); return {}; }, {"PREFIX"}};
  t["rng_mapPixels"] = {
      DO {
        IGNORE;
        double n = 0;
        QSet<const Sprite *> seen;
        for (auto &o : c.vm.order)
          if (!seen.contains(o->sprite.get())) {
            seen << o->sprite.get();
            for (auto &x : o->sprite->costumes)
              if (x->sharp)
                for (auto &img : std::as_const(x->levels))
                  n += double(img.width()) * img.height();
          }
        return std::round(n / 1e5) / 10;
      },
      {}};
  t["rng_setFPS"] = {
      DO {
        double fps = a[0].num();
        c.vm.perDraw = fps > 0 ? int(qBound(1., std::round(60 / fps), 60.)) : 60;
        c.vm.untilDraw = 0;
        return {};
      },
      {"FPS"}};
  t["rng_getFPS"] = {DO { IGNORE; return 60. / c.vm.perDraw; }, {}};
  t["rng_drawOnly"] = {DO { IGNORE; c.th.drawOnly = true; return {}; }, {}};
}

// ---------------------------------------------------------------- blocks

static QSet<QString> nativeIds;
bool isNative(const QString &id) { return nativeIds.contains(id); }
void defineNatives() {
  // These have their blocks in the standard categories, see specs.cpp.
  nativeIds << "lmsTempVars2" << "stretch" << "truefantommath" << "lmsclonesplus";
  auto add = [](const char *id, const char *name, const char *color, const char *lines) {
    nativeIds << id;
    defineCategory(id, name, QColor(color), lines, true);
  };
  const char *fonts = "Sans Serif|Serif|Handwriting|Marker|Curly|Pixel|Scratch|random font=Random";
  add("text", "Animated Text", "#9966ff", QString(R"(
!c text_setText show text {TEXT:t=Welcome to my project!}
!c text_animateTextInput {ANIMATE:m=text_menu_twAnimate} text {TEXT:t=Here we go!}
.c text_animateText [ANIMATE:type|rainbow|zoom] text {TEXT:t=Here we go!}
!c text_clearText show sprite
-
!c text_setFontInput set font to {FONT:m=text_menu_twFont}
.c text_setFont set font to [FONT:%1]
!c text_setColor set text color to {COLOR:c=#575e75}
!c text_setWidthInput set width to {WIDTH:n=200} aligned {ALIGN:m=text_menu_twAlign}
.c text_setWidth set width to {WIDTH:n=200} aligned [ALIGN:left|center|right]
!c text_setOutlineWidth set outline width to {WIDTH:n=1}
!c text_setOutlineColor set outline color to {COLOR:c=#000000}
-
!c text_addLine add line {TEXT:t=Hello!}
!c text_setAlignment align text to {ALIGN:m=text_menu_twAlign}
!c text_setWidthValue set width to {WIDTH:n=200}
!c text_resetWidth reset text width
!c text_startAnimate start {ANIMATE:m=text_menu_twAnimate} animation
!c text_animateUntilDone animate {ANIMATE:m=text_menu_twAnimate} until done
!b text_isAnimating is animating?
!c text_setTypeDelay set typing delay to {NUM:n=0.1} seconds
!b text_textActive is showing text?
!r text_getDisplayedText displayed text
!r text_getTextAttribute text [ATTRIBUTE:font|color|width|outline color|outline width|alignment]
)").arg(fonts).toUtf8().constData());
  add("xeltallivclipblend", "Clipping & Blending", "#9966ff", R"(
!c xeltallivclipblend_setClipbox set clipping box x1: {X1:n=0} y1: {Y1:n=0} x2: {X2:n=100} y2: {Y2:n=100}
!c xeltallivclipblend_clearClipbox clear clipping box
!r xeltallivclipblend_getClipbox clipping box {PROP:m=xeltallivclipblend_menu_props}
-
!c xeltallivclipblend_setBlend2 use {BLENDMODE:m=xeltallivclipblend_menu_blends2} blending
!r xeltallivclipblend_getBlend blending
)");
  add("SPtintOnly", "Tint", "#9966ff", R"(
c SPtintOnly_tintSprite set tint of {TARGET:m=SPtintOnly_menu_TARGETS} to {COLOR:c=#ff8080}
)");
  add("spritevfx", "Sprite VFX", "#e64980", R"(
!c spritevfx_setEffect set VFX {EFFECT:m=spritevfx_menu_effect} to {VALUE:n=50}
!c spritevfx_changeEffect change VFX {EFFECT:m=spritevfx_menu_effect} by {VALUE:n=10}
!r spritevfx_getEffect VFX {EFFECT:m=spritevfx_menu_effect}
!c spritevfx_animateEffect animate VFX {EFFECT:m=spritevfx_menu_effect} to {VALUE:n=100} in {SECS:n=1} secs [EASE:smooth|linear]
-
!c spritevfx_setColor set {COLORTYPE:m=spritevfx_menu_colorType} color to {COLOR:c=#ffd43b}
!r spritevfx_getColor {COLORTYPE:m=spritevfx_menu_colorType} color
!c spritevfx_setParam set VFX setting {PARAM:m=spritevfx_menu_param} to {VALUE:n=10}
!r spritevfx_getParam VFX setting {PARAM:m=spritevfx_menu_param}
!c spritevfx_animateParam animate VFX setting {PARAM:m=spritevfx_menu_param} to {VALUE:n=100} in {SECS:n=1} secs [EASE:smooth|linear]
!c spritevfx_setGradientSource set gradient map source to {SOURCE:m=spritevfx_menu_gradientSource}
-
!c spritevfx_clearEffects clear VFX effects
c spritevfx_clearAllEffects clear VFX effects of all sprites
.b spritevfx_isWorking VFX shaders working?
.r spritevfx_getError VFX shader error
)");
  add("skyhigh173JSON", "JSON", "#3271d0", R"(
b skyhigh173JSON_json_is_valid is JSON {json:t={"key":"value"}} valid?
b skyhigh173JSON_json_is is JSON {json:t=} {types:m=skyhigh173JSON_menu_types} ?
r skyhigh173JSON_json_new new {json:m=skyhigh173JSON_menu_types}
r skyhigh173JSON_json_get_all all {Stype:m=skyhigh173JSON_menu_get_all} of {json:t=}
b skyhigh173JSON_json_has_key {json:t=} contains key {key:t=key} ?
b skyhigh173JSON_json_has_value {json:t=} contains value {value:t=scratch} ?
r skyhigh173JSON_json_minify minify {json:t=}
r skyhigh173JSON_json_length length of {json:t=}
r skyhigh173JSON_json_get get {item:t=key} in {json:t=}
r skyhigh173JSON_json_set set {item:t=key} to {value:t=value} in {json:t=}
r skyhigh173JSON_json_delete delete {item:t=key} in {json:t=}
r skyhigh173JSON_json_merge merge {json1:t=} with {json2:t=}
-
r skyhigh173JSON_json_array_get item {item:n=1} of array {json:t=}
r skyhigh173JSON_json_array_push add {item:t=thing} to array {json:t=}
r skyhigh173JSON_json_array_set replace item {pos:n=1} of {json:t=} with {item:t=thing}
r skyhigh173JSON_json_array_insert insert {item:t=thing} at {pos:n=1} of array {json:t=}
r skyhigh173JSON_json_array_delete delete item {item:n=1} of array {json:t=}
r skyhigh173JSON_json_array_remove_all delete all {item:t=thing} in array {json:t=}
r skyhigh173JSON_json_array_itemH item # of {item:t=thing} in array {json:t=}
r skyhigh173JSON_json_array_reverse reverse array {json:t=}
r skyhigh173JSON_json_array_concat join array {json:t=} and {json2:t=}
-
r skyhigh173JSON_json_vm_getlist get list {list:m=skyhigh173JSON_menu_get_list} as array
c skyhigh173JSON_json_vm_setlist set list {list:m=skyhigh173JSON_menu_get_list} to content {json:t=}
)");
  add("localstorage", "Local Storage", "#0fbd8c", R"(
c localstorage_setProjectId set namespace to {ID:t=project title}
r localstorage_get get key {KEY:t=score}
c localstorage_set set key {KEY:t=score} to {VALUE:t=1000}
c localstorage_remove delete key {KEY:t=score}
r localstorage_getAll get all stored names
c localstorage_removeAll delete storage
r localstorage_keyCount number of keys in storage
r localstorage_itemOfKey key # {NUM:n=1} in storage
)");
  add("files", "Files", "#fcb103", R"(
c files_download download {text:t=Hello, world!} as {file:t=save.txt}
)");
  add("textloader", "Text Loader", "#ff0000", R"(
r textloader_readTextUrl read text from {URL:t=https://}
r textloader_readTextFile read text file {FILE_PATH:t=folder/file.txt} at {BASE_URL:t=https://}
c textloader_prefetch fetch assets early from {BASE_URL:t=} maps {MAPS:t=[]} music {BGM:t=[]} owned {OWNED:t=[]} character lists {LIST:t=} received list {DONE:t=}
)");
  add("fetch", "Fetch", "#0fbd8c", R"(
r fetch_get GET {URL:t=https://extensions.turbowarp.org/hello.txt}
)");
  add("AssetsManager", "Asset Manager", "#57b1ca", R"(
c AssetsManager_addCostume add costume {NAME:t=costume1} from {URL:t=}
c AssetsManager_addSound add sound {NAME:t=sound1} from {URL:t=}
c AssetsManager_addPack add all {KIND:t=모양} in pack {PACK:t=} names {NAMES:t=costumeName} data {URLS:t=costume}
-
c AssetsManager_renameCostume rename costume {COSTUME:m=looks_costume} to {NAME:t=costume1}
c AssetsManager_renameSound rename sound {SOUND:m=sound_sounds_menu} to {NAME:t=sound1}
c AssetsManager_deleteCostume delete costume {COSTUME:m=looks_costume}
c AssetsManager_deleteSound delete sound {SOUND:m=sound_sounds_menu}
-
r AssetsManager_getAllSprites all sprites
r AssetsManager_getAllCostumes all costumes
r AssetsManager_getAllSounds all sounds
r AssetsManager_getCostumeAtIndex name of costume {INDEX:n=1}
r AssetsManager_getSoundAtIndex name of sound {INDEX:n=1}
r AssetsManager_getCostumeData [ATTRIBUTE:index|data URI=dataURI|format|header|asset ID] of {COSTUME:m=looks_costume}
r AssetsManager_getSoundData [ATTRIBUTE:index|data URI=dataURI|format|header|asset ID] of {SOUND:m=sound_sounds_menu}
)");
  add("rngdepth", "Character Layers", "#4a6fa5", R"(
!c rngdepth_sort sort all characters by their y position
!c rngdepth_join put this character just above the others
)");
  add("rng", "RNG", "#4a6fa5", R"(
c rng_tintSprite set tint of {TARGET:m=rng_menu_TARGETS} to {COLOR:c=#ff8080}
-
r rng_readTextFile read text file {FILE_PATH:t=folder/file.txt} at {BASE_URL:t=https://}
r rng_readTextUrl read text from {URL:t=https://}
c rng_prefetch fetch assets early from {BASE_URL:t=} maps {MAPS:t=[]} music {BGM:t=[]} owned {OWNED:t=[]} character lists {LIST:t=} received list {DONE:t=}
-
c rng_mapSharpen keep costumes starting with {PREFIX:t=map} sharp
c rng_mapExact keep costumes starting with {PREFIX:t=detail} sharp at screen size
r rng_mapPixels million pixels of sharp costumes
-
!c rng_depthSort sort all characters by their y position
!c rng_depthJoin put this character just above the others
-
h rng_whenKey when [KEY:F1|F2|F3|F4|F6|F7|F8|F9|F10] key pressed
c rng_setFPS draw {FPS:m=rng_menu_fps} times a second at the same game speed
c rng_drawOnly run this script only when drawing
r rng_getFPS drawings per second
)");
  for (auto m : std::initializer_list<MenuSpec>{
           {"rng_menu_TARGETS", "TARGETS", "$clones", "rng"},
           {"rng_menu_fps", "fps", "60|30|20", "rng"},
           {"text_menu_twAnimate", "twAnimate", "type|rainbow|zoom|shake", "text"},
           {"text_menu_twAlign", "twAlign", "left|center|right", "text"},
           {"text_menu_twFont", "twFont", fonts, "text"},
           {"xeltallivclipblend_menu_props", "props", "width|height|min x|min y|max x|max y", "xeltallivclipblend"},
           {"xeltallivclipblend_menu_blends2", "blends2", "default|default behind|additive|additive with alpha|subtract|subtract with alpha|multiply|invert|mask|erase", "xeltallivclipblend"},
           {"SPtintOnly_menu_TARGETS", "TARGETS", "$clones", "SPtintOnly"},
           {"spritevfx_menu_effect", "effect",
            "blur|motion blur=motionBlur|glow|outline|chromatic aberration=chromatic|wave|ripple|heat haze=heat|glitch|scroll x=scrollX|scroll y=scrollY|"
            "saturation|contrast|invert|posterize|tint|noise|dissolve|polar coordinates=polar|fluid|gradient map=gradientMap|ring mask=ringMask|"
            "brush strokes=brush|directional lighting=lighting|rim lighting=rimLight|brightness=vfxBrightness", "spritevfx"},
           {"spritevfx_menu_colorType", "colorType",
            "glow|outline|tint|dissolve edge=dissolveEdge|gradient dark=gradientDark|gradient middle=gradientMid|gradient bright=gradientBright|lighting=light|rim light=rimLight", "spritevfx"},
           {"spritevfx_menu_param", "param",
            "glow size=glowSize|motion blur direction=motionAngle|wave frequency=waveFrequency|animation speed=speed|dissolve grain=dissolveGrain|spiral|"
            "flow speed x=flowX|flow speed y=flowY|fluid scale=fluidScale|hole size=holeSize|mask softness=maskSoftness|mask tail=maskTail|"
            "brush stroke length=brushStretch|gradient steps=gradientSteps|light angle=lightAngle|light falloff=lightFalloff|rim width=rimSize", "spritevfx"},
           {"spritevfx_menu_gradientSource", "gradientSource", "brightness=luminance|horizontal=x|vertical=y", "spritevfx"},
           {"skyhigh173JSON_menu_types", "types", "Object|Array", "skyhigh173JSON"},
           {"skyhigh173JSON_menu_get_all", "get_all", "keys|values|datas", "skyhigh173JSON"},
           {"skyhigh173JSON_menu_get_list", "get_list", "$lists", "skyhigh173JSON"}})
    defineMenu(m);
}
