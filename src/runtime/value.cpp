#include "runtime/value.h"
#include <charconv>

double parseNumber(const QString &text) {
  auto s = QStringView(text).trimmed();
  if (s.isEmpty())
    return 0;
  if (s.size() > 2 && s[0] == '0' && !s[1].isDigit() && s[1] != '.') {
    int base = 0;
    switch (s[1].toLower().unicode()) {
    case 'x': base = 16; break;
    case 'b': base = 2; break;
    case 'o': base = 8; break;
    }
    if (base) {
      double v = 0;
      for (auto c : s.mid(2)) {
        int d = c.isDigit() ? c.unicode() - '0'
                            : c.toLower().unicode() - 'a' + 10;
        if (c.unicode() > 127 || !c.isLetterOrNumber() || d < 0 || d >= base)
          return NAN;
        v = v * base + d;
      }
      return v;
    }
  }
  char buf[128];
  QByteArray big;
  char *p = buf;
  if (s.size() >= 127) {
    big.resize(s.size() + 1);
    p = big.data();
  }
  int len = 0, digits = 0;
  bool dot = false, exp = false;
  for (int i = 0; i < s.size(); ++i) {
    auto c = s[i].unicode();
    if (c >= '0' && c <= '9')
      digits++;
    else if (c == '.' && !dot && !exp)
      dot = true;
    else if ((c == 'e' || c == 'E') && digits && !exp) {
      exp = true;
      if (i + 1 == s.size())
        return NAN;
    } else if ((c == '+' || c == '-') &&
               (i == 0 || (exp && (s[i - 1] == 'e' || s[i - 1] == 'E')))) {
      if (exp && i + 1 == s.size())
        return NAN;
    } else {
      if (s == u"Infinity" || s == u"+Infinity")
        return INFINITY;
      if (s == u"-Infinity")
        return -INFINITY;
      return NAN;
    }
    p[len++] = char(c);
  }
  if (!digits)
    return NAN;
  const char *start = p;
  if (*start == '+')
    ++start;
  double v = 0;
  auto r = std::from_chars(start, p + len, v);
  if (r.ec == std::errc::result_out_of_range) {
    p[len] = 0;
    return strtod(start, nullptr);
  }
  return r.ec == std::errc() && r.ptr == p + len ? v : NAN;
}

QString formatNumber(double d) {
  if (d == 0)
    return QStringLiteral("0");
  if (std::isnan(d))
    return QStringLiteral("NaN");
  if (std::isinf(d))
    return d > 0 ? QStringLiteral("Infinity") : QStringLiteral("-Infinity");
  if (d == std::trunc(d) && std::fabs(d) < 1e15)
    return QString::number(qint64(d));
  char buf[40];
  auto r = std::to_chars(buf, buf + sizeof buf, std::fabs(d),
                         std::chars_format::scientific);
  auto text = std::string_view(buf, r.ptr - buf);
  auto e = text.find('e');
  std::string digits;
  for (char c : text.substr(0, e))
    if (c != '.')
      digits += c;
  int point = atoi(buf + e + 1) + 1, k = int(digits.size());
  std::string out;
  if (k <= point && point <= 21)
    out = digits + std::string(point - k, '0');
  else if (0 < point && point <= 21)
    out = digits.substr(0, point) + "." + digits.substr(point);
  else if (-6 < point && point <= 0)
    out = "0." + std::string(-point, '0') + digits;
  else {
    int x = point - 1;
    out = digits.substr(0, 1) + (k > 1 ? "." + digits.substr(1) : "") + "e" +
          (x < 0 ? "-" : "+") + std::to_string(std::abs(x));
  }
  return QString::fromLatin1((d < 0 ? "-" : "") + out);
}
