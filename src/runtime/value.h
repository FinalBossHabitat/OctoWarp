#pragma once
#include <QJsonValue>
#include <QString>
#include <cmath>
#include <cstring>
#include <utility>

// Scratch values: numbers, booleans and strings with JavaScript casting rules.
// Strings are shared and remember their numeric form, so repeated maths and
// comparisons on the same text stay cheap. Values belong to the VM thread.
struct StrObj {
  int refs = 1;
  bool parsed = false;
  bool blank = false;
  double num = 0;
  QString s;
};

double parseNumber(const QString &s);
QString formatNumber(double d);

class Value {
public:
  enum Tag : quint8 { Num, Bool, Str };
  Value() : tag(Num), n(0) {}
  Value(double d) : tag(Num), n(d) {}
  Value(int d) : tag(Num), n(d) {}
  Value(bool b) : tag(Bool), n(b) {}
  Value(const QString &s) : tag(Str), o(new StrObj) { o->s = s; }
  Value(const char *s) : Value(QString::fromUtf8(s)) {}
  Value(const Value &v) : tag(v.tag), n(v.n) {
    if (tag == Str) {
      o = v.o;
      ++o->refs;
    }
  }
  Value(Value &&v) noexcept : tag(v.tag), n(v.n) {
    if (tag == Str) {
      o = v.o;
      v.tag = Num;
    }
  }
  ~Value() { release(); }
  Value &operator=(const Value &v) {
    if (this != &v) {
      Value copy(v);
      swap(copy);
    }
    return *this;
  }
  Value &operator=(Value &&v) noexcept {
    swap(v);
    return *this;
  }
  void setNum(double d) {
    release();
    tag = Num;
    n = d;
  }
  bool isNum() const { return tag == Num; }
  bool isStr() const { return tag == Str; }
  bool isBool() const { return tag == Bool; }
  double raw() const { return n; }

  // Cast.toNumber: NaN becomes zero.
  double num() const {
    double d = tag == Str ? parsedNum() : n;
    return std::isnan(d) ? 0 : d;
  }
  // JavaScript Number(): NaN is kept.
  double jsNum() const { return tag == Str ? parsedNum() : n; }
  bool truthy() const {
    if (tag != Str)
      return n != 0 && !std::isnan(n);
    return !(o->s.isEmpty() || o->s == QLatin1String("0") ||
             o->s.compare(QLatin1String("false"), Qt::CaseInsensitive) == 0);
  }
  QString str() const {
    if (tag == Str)
      return o->s;
    if (tag == Bool)
      return n != 0 ? QStringLiteral("true") : QStringLiteral("false");
    return formatNumber(n);
  }
  bool isBlank() const {
    if (tag != Str)
      return false;
    parsedNum();
    return o->blank;
  }
  bool isInt() const {
    if (tag == Bool)
      return true;
    if (tag == Num)
      return std::isnan(n) || n == std::trunc(n);
    return !o->s.contains('.');
  }
  static double compare(const Value &a, const Value &b) {
    if (a.tag == Num && b.tag == Num && !std::isnan(a.n) && !std::isnan(b.n))
      return a.n == b.n ? 0 : a.n - b.n;
    double x = a.jsNum(), y = b.jsNum();
    if (x == 0 && a.isBlank())
      x = NAN;
    if (y == 0 && b.isBlank())
      y = NAN;
    if (std::isnan(x) || std::isnan(y))
      return QString::compare(a.str().toLower(), b.str().toLower());
    return x == y ? 0 : x - y;
  }
  bool same(const Value &v) const {
    if (tag != v.tag)
      return false;
    return tag == Str ? o->s == v.o->s
                      : n == v.n || (std::isnan(n) && std::isnan(v.n));
  }
  QJsonValue json() const {
    if (tag == Bool)
      return n != 0;
    if (tag == Str)
      return o->s;
    // JSON has no infinities; TurboWarp stores them as text too.
    if (!std::isfinite(n))
      return formatNumber(n);
    return n == std::trunc(n) && std::fabs(n) < 9e15 ? QJsonValue(qint64(n))
                                                      : QJsonValue(n);
  }
  static Value fromJson(const QJsonValue &v) {
    if (v.isDouble())
      return v.toDouble();
    if (v.isBool())
      return v.toBool();
    return v.toString();
  }
  // Literals typed into a block: keep canonical numbers as numbers.
  static Value literal(const QString &s) {
    double d = parseNumber(s);
    if (!std::isnan(d) && !(d == 0 && std::signbit(d)) && formatNumber(d) == s)
      return d;
    return s;
  }

private:
  void swap(Value &v) noexcept {
    std::swap(tag, v.tag);
    // Both members are eight bytes wide, so exchanging one exchanges either.
    static_assert(sizeof(double) == sizeof(StrObj *));
    char t[8];
    memcpy(t, &n, 8);
    memcpy(static_cast<void *>(&n), &v.n, 8);
    memcpy(static_cast<void *>(&v.n), t, 8);
  }
  void release() {
    if (tag == Str && --o->refs == 0)
      delete o;
  }
  double parsedNum() const {
    if (!o->parsed) {
      o->num = parseNumber(o->s);
      o->blank = o->num == 0 && o->s.trimmed().isEmpty();
      o->parsed = true;
    }
    return o->num;
  }
  Tag tag;
  union {
    double n;
    StrObj *o;
  };
};
