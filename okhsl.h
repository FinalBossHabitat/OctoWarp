#pragma once
#include <QColor>
#include <cmath>

// Hue, saturation and lightness as the eye sees them, after the published
// definition of Okhsl. The edge of sRGB is searched for instead of fitted.
namespace okhsl {
struct Triple {
  double a, b, c;
};
inline double toLinear(double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); }
inline double toGamma(double v) { return v <= .0031308 ? v * 12.92 : 1.055 * std::pow(v, 1 / 2.4) - .055; }
inline Triple labToLinear(double L, double a, double b) {
  double l = L + .3963377774 * a + .2158037573 * b, m = L - .1055613458 * a - .0638541728 * b, s = L - .0894841775 * a - 1.2914855480 * b;
  l = l * l * l;
  m = m * m * m;
  s = s * s * s;
  return {4.0767416621 * l - 3.3077115913 * m + .2309699292 * s, -1.2684380046 * l + 2.6097574011 * m - .3413193965 * s,
          -.0041960863 * l - .7034186147 * m + 1.7076147010 * s};
}
inline Triple linearToLab(Triple c) {
  double l = std::cbrt(.4122214708 * c.a + .5363325363 * c.b + .0514459929 * c.c),
         m = std::cbrt(.2119034982 * c.a + .6806995451 * c.b + .1073969566 * c.c),
         s = std::cbrt(.0883024619 * c.a + .2817188376 * c.b + .6299787005 * c.c);
  return {.2104542553 * l + .7936177850 * m - .0040720468 * s, 1.9779984951 * l - 2.4285922050 * m + .4505937099 * s,
          .0259040371 * l + .7827717662 * m - .8086757660 * s};
}
constexpr double k1 = .206, k2 = .03, k3 = (1 + k1) / (1 + k2);
inline double toe(double x) { return .5 * (k3 * x - k1 + std::sqrt((k3 * x - k1) * (k3 * x - k1) + 4 * k2 * k3 * x)); }
inline double toeBack(double x) { return (x * x + k1 * x) / (k3 * (x + k2)); }
template <class F> double farthest(double high, const F &inside) {
  // The edge bends inwards near blue, so it is looked for from outside.
  double low = 0;
  for (int i = 199; i > 0; --i)
    if (inside(high * i / 200)) {
      low = high * i / 200;
      high = high * (i + 1) / 200;
      break;
    }
  for (int i = 0; i < 30; ++i) {
    double mid = (low + high) / 2;
    (inside(mid) ? low : high) = mid;
  }
  return low;
}
struct Chroma {
  double zero, mid, most;
};
inline Chroma chroma(double L, double a, double b) {
  double steep = farthest(2, [&](double s) {
    auto c = labToLinear(1, s * a, s * b);
    return qMin(c.a, qMin(c.b, c.c)) >= -1e-4;
  });
  auto top = labToLinear(1, steep * a, steep * b);
  double tipL = std::cbrt(1 / qMax(top.a, qMax(top.b, top.c))), tipC = tipL * steep;
  double most = farthest(.5, [&](double C) {
    auto c = labToLinear(L, C * a, C * b);
    return qMin(c.a, qMin(c.b, c.c)) >= -1e-4 && qMax(c.a, qMax(c.b, c.c)) <= 1 + 1e-4;
  });
  double k = most / qMin(L * tipC / tipL, (1 - L) * tipC / (1 - tipL));
  double S = .11516993 + 1 / (7.44778970 + 4.15901240 * b + a * (-2.19557347 + 1.75198401 * b + a * (-2.13704948 - 10.02301043 * b + a * (-4.24894561 + 5.38770819 * b + 4.69891013 * a))));
  double T = .11239642 + 1 / (1.61320320 - .68124379 * b + a * (.40370612 + .90148123 * b + a * (-.27087943 + .61223990 * b + a * (.00299215 - .45399568 * b - .14661872 * a))));
  double x = L * S, y = (1 - L) * T;
  double mid = .9 * k * std::pow(1 / (1 / (x * x * x * x) + 1 / (y * y * y * y)), .25);
  x = L * .4;
  y = (1 - L) * .8;
  return {std::sqrt(1 / (1 / (x * x) + 1 / (y * y))), mid, most};
}
inline QColor toColor(double h, double s, double l) {
  if (l >= 1 || l <= 0)
    return l >= 1 ? QColor(Qt::white) : QColor(Qt::black);
  double a = std::cos(2 * M_PI * h), b = std::sin(2 * M_PI * h), L = toeBack(l), C = 0;
  auto c = chroma(L, a, b);
  if (s < .8) {
    double t = 1.25 * s, p = .8 * c.zero, q = 1 - p / c.mid;
    C = t * p / (1 - q * t);
  } else {
    double t = (s - .8) / .2, p = .2 * c.mid * c.mid * 1.5625 / c.zero, q = 1 - p / (c.most - c.mid);
    C = c.mid + t * p / (1 - q * t);
  }
  auto rgb = labToLinear(L, C * a, C * b);
  auto part = [](double v) { return float(qBound(0., toGamma(qMax(0., v)), 1.)); };
  return QColor::fromRgbF(part(rgb.a), part(rgb.b), part(rgb.c));
}
inline Triple fromColor(const QColor &color, double hue) {
  auto lab = linearToLab({toLinear(color.redF()), toLinear(color.greenF()), toLinear(color.blueF())});
  double C = std::hypot(lab.b, lab.c), l = qBound(0., toe(lab.a), 1.);
  if (C < 1e-4 || l > .9999 || l < 1e-4)
    return {hue, 0, l};
  double a = lab.b / C, b = lab.c / C, h = std::atan2(b, a) / (2 * M_PI), s;
  auto c = chroma(lab.a, a, b);
  if (C < c.mid) {
    double p = .8 * c.zero, q = 1 - p / c.mid;
    s = C / (p + q * C) * .8;
  } else {
    double p = .2 * c.mid * c.mid * 1.5625 / c.zero, q = 1 - p / (c.most - c.mid);
    s = .8 + .2 * (C - c.mid) / (p + q * (C - c.mid));
  }
  return {h < 0 ? h + 1 : h, qBound(0., s, 1.), l};
}
} // namespace okhsl
