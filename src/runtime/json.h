#pragma once
#include "runtime/value.h"
#include <QtCore>
#include <vector>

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
inline QString jsonNames(const QStringList &l) {
  Json j;
  j.kind = Json::Array;
  for (auto &s : l)
    j.items.push_back(Json::from(s));
  return j.write();
}
