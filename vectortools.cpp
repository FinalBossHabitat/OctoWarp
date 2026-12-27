#include "vectortools.h"
#include "addons.h"
#include <cmath>

// ---------------------------------------------------------------- SVG text

static QString shortNumber(double v, int decimals) {
  auto s = QString::number(v, 'f', decimals);
  if (s.contains('.')) {
    while (s.endsWith('0'))
      s.chop(1);
    if (s.endsWith('.'))
      s.chop(1);
  }
  if (s == "-0")
    return "0";
  if (s.startsWith("0."))
    s.remove(0, 1);
  else if (s.startsWith("-0."))
    s.remove(1, 1);
  return s;
}
static QString roundNumbers(const QString &s, int decimals) {
  static const QRegularExpression number("[-+]?(?:\\d+\\.?\\d*|\\.\\d+)(?:[eE][-+]?\\d+)?");
  QString out;
  qsizetype at = 0;
  for (auto it = number.globalMatch(s); it.hasNext();) {
    auto m = it.next();
    out += QStringView(s).mid(at, m.capturedStart() - at);
    auto n = shortNumber(m.captured().toDouble(), decimals);
    // Numbers that touched each other, as in "1.5.5" or "1-2", stay apart.
    if (!out.isEmpty() && (out.back().isDigit() || out.back() == '.') && n[0] != '-')
      out += ' ';
    out += n;
    at = m.capturedEnd();
  }
  return out + s.mid(at);
}
QByteArray tidySvg(const QByteArray &svg, int decimals) {
  auto s = QString::fromUtf8(svg);
  static const QRegularExpression comment("<!--(?!rotationCenter).*?-->", QRegularExpression::DotMatchesEverythingOption),
      junk("\\s(?:data-paper-data|data-name|sodipodi:[\\w-]+|inkscape:[\\w-]+)=(?:\"[^\"]*\"|'[^']*')"), gap(">\\s+<"),
      data("\\s(d|points)=(\"[^\"]*\"|'[^']*')"),
      plain("\\s(x|y|x1|x2|y1|y2|cx|cy|r|rx|ry|fx|fy|width|height|stroke-width|stroke-miterlimit|font-size|stroke-dashoffset)=\"([-+.\\d]+(?:e[-+]?\\d+)?)\"");
  s.remove(comment);
  s.remove(junk);
  if (!s.contains("<text"))
    s.replace(gap, "><");
  static const QRegularExpression arcs("[aA]");
  auto each = [&](const QRegularExpression &re, auto fn) {
    QString out;
    qsizetype at = 0;
    for (auto it = re.globalMatch(s); it.hasNext();) {
      auto m = it.next();
      out += QStringView(s).mid(at, m.capturedStart() - at);
      out += fn(m);
      at = m.capturedEnd();
    }
    s = out + s.mid(at);
  };
  // Arc flags may be written without separators, so arcs are left alone.
  each(data, [&](const QRegularExpressionMatch &m) {
    auto v = m.captured(2);
    return " " + m.captured(1) + "=" + (v.contains(arcs) ? v : roundNumbers(v, decimals));
  });
  each(plain, [&](const QRegularExpressionMatch &m) {
    return " " + m.captured(1) + "=\"" + shortNumber(m.captured(2).toDouble(), qMax(3, decimals)) + "\"";
  });
  return s.toUtf8();
}
static bool straight(QPointF a, QPointF b, QPointF p, double tolerance) {
  auto d = b - a;
  double len = std::hypot(d.x(), d.y());
  if (len < 1e-9)
    return QLineF(a, p).length() < tolerance;
  double along = QPointF::dotProduct(p - a, d) / len;
  return std::fabs((p.x() - a.x()) * d.y() - (p.y() - a.y()) * d.x()) / len < tolerance && along > -tolerance && along < len + tolerance;
}
static QPainterPath simplerPath(const QPainterPath &in, double tolerance) {
  QPainterPath out;
  out.setFillRule(in.fillRule());
  QVector<QPointF> run; // straight pieces waiting to be joined
  auto flush = [&] {
    for (qsizetype i = 1; i < run.size(); ++i) {
      qsizetype last = i;
      for (auto k = i + 1; k < run.size(); ++k) {
        bool all = true;
        for (auto j = i; j < k && all; ++j)
          all = straight(run[i - 1], run[k], run[j], tolerance);
        if (!all)
          break;
        last = k;
      }
      out.lineTo(run[last]);
      i = last;
    }
    run.clear();
  };
  for (int i = 0; i < in.elementCount(); ++i) {
    auto e = in.elementAt(i);
    if (e.type == QPainterPath::MoveToElement) {
      flush();
      out.moveTo(e);
      run = {QPointF(e)};
    } else if (e.type == QPainterPath::LineToElement) {
      if (run.isEmpty())
        run << out.currentPosition();
      if (QLineF(run.last(), e).length() > tolerance / 4 || i + 1 == in.elementCount())
        run << QPointF(e);
    } else {
      QPointF a = run.isEmpty() ? out.currentPosition() : run.last(), b = in.elementAt(i + 1), c = in.elementAt(i + 2);
      i += 2;
      if (straight(a, c, e, tolerance) && straight(a, c, b, tolerance)) {
        if (run.isEmpty())
          run << a;
        run << c;
      } else {
        flush();
        out.cubicTo(e, b, c);
      }
    }
  }
  flush();
  return out;
}
// Draws a costume with its rotation centre in the middle.
static QImage portrait(const QByteArray &svg, QPointF center, QSizeF half, double scale) {
  QImage img(QSize(int(std::ceil(half.width() * 2 * scale)), int(std::ceil(half.height() * 2 * scale))), QImage::Format_ARGB32_Premultiplied);
  img.fill(Qt::transparent);
  auto r = SvgArt::load(svg);
  auto box = r.box;
  QPainter p(&img);
  p.setRenderHint(QPainter::Antialiasing);
  p.scale(scale, scale);
  p.translate(half.width() - center.x() + box.x(), half.height() - center.y() + box.y());
  r.render(p, QRectF(QPointF(), box.size()));
  return img;
}
static bool looksSame(const QByteArray &a, QPointF ca, const QByteArray &b, QPointF cb) {
  QSvgRenderer r(readySvg(a));
  auto box = svgBox(a, r);
  QPointF corner = box.topLeft() - ca, far = box.bottomRight() - ca;
  QSizeF half(qMax(std::fabs(corner.x()), std::fabs(far.x())) + 2, qMax(std::fabs(corner.y()), std::fabs(far.y())) + 2);
  double scale = qBound(.1, 700 / qMax(half.width(), half.height()) / 2, 3.);
  auto x = portrait(a, ca, half, scale), y = portrait(b, cb, half, scale);
  if (x.size() != y.size() || x.isNull())
    return false;
  qint64 off = 0, drawn = 0;
  for (int i = 0; i < x.height(); ++i) {
    auto p = reinterpret_cast<const QRgb *>(x.constScanLine(i)), q = reinterpret_cast<const QRgb *>(y.constScanLine(i));
    for (int k = 0; k < x.width(); ++k) {
      drawn += qAlpha(p[k]) > 0;
      int d = qMax(qMax(std::abs(qRed(p[k]) - qRed(q[k])), std::abs(qGreen(p[k]) - qGreen(q[k]))),
                   qMax(std::abs(qBlue(p[k]) - qBlue(q[k])), std::abs(qAlpha(p[k]) - qAlpha(q[k]))));
      off += d > 40;
    }
  }
  return off <= qMax<qint64>(4, drawn / 400);
}
// Drops shapes that opaque ones above them cover completely.
static void dropCovered(VecDoc &doc) {
  auto all = doc.bounds();
  double scale = qBound(.1, 1000 / qMax(1., qMax(all.width(), all.height())), 4.);
  QSize size((all.size() * scale).toSize() + QSize(2, 2));
  QImage cover(size, QImage::Format_Alpha8);
  cover.fill(0);
  QVector<VecItem> kept;
  for (auto i = doc.items.size() - 1; i >= 0; --i) {
    auto &item = doc.items[i];
    auto area = QRectF((item.bounds().topLeft() - all.topLeft()) * scale, item.bounds().size() * scale).toAlignedRect().adjusted(-1, -1, 1, 1) & cover.rect();
    bool seen = area.isEmpty();
    if (!seen) {
      QImage one(area.size(), QImage::Format_ARGB32_Premultiplied);
      one.fill(Qt::transparent);
      QPainter p(&one);
      p.setRenderHint(QPainter::Antialiasing);
      p.translate(-area.topLeft());
      p.scale(scale, scale);
      p.translate(-all.topLeft());
      item.paint(p);
      p.end();
      for (int y = 0; y < one.height(); ++y) {
        auto row = reinterpret_cast<const QRgb *>(one.constScanLine(y));
        auto top = cover.scanLine(area.top() + y) + area.left();
        for (int x = 0; x < one.width(); ++x)
          if (qAlpha(row[x])) {
            seen |= top[x] < 255;
            if (qAlpha(row[x]) == 255)
              top[x] = 255;
          }
      }
    }
    if (seen)
      kept.prepend(item);
  }
  if (!kept.isEmpty())
    doc.items = kept;
}
QByteArray optimizeSvg(const QByteArray &svg, QPointF &center, int decimals, bool strong, bool dropHidden) {
  auto tidy = tidySvg(svg, decimals);
  auto best = tidy.size() < svg.size() && looksSame(svg, center, tidy, center) ? tidy : svg;
  if (!strong && !dropHidden)
    return best;
  auto doc = VecDoc::parse(svg, center);
  doc.items.removeIf([](const VecItem &i) {
    return i.opacity <= 0 || (i.kind == VecItem::Path && ((i.fill.style() == Qt::NoBrush && i.stroke.style() == Qt::NoPen) || i.path.isEmpty()));
  });
  if (dropHidden)
    dropCovered(doc);
  if (strong)
    for (auto &i : doc.items)
      if (i.kind == VecItem::Path)
        i.path = simplerPath(i.path, .04);
  QPointF moved;
  auto made = doc.write(moved, decimals);
  if (doc.items.isEmpty() || made.size() >= best.size() || !looksSame(svg, center, made, moved))
    return best;
  center = moved;
  return made;
}
QByteArray recolorSvg(const QByteArray &svg, const std::function<QColor(QColor)> &fn) {
  auto s = QString::fromUtf8(svg);
  static const QRegularExpression paint("(\\b(?:fill|stroke|stop-color|flood-color)\\s*[:=]\\s*[\"']?\\s*)(#[0-9a-fA-F]{3,6}\\b|rgb\\([^)]*\\)|[a-zA-Z]+)");
  QString out;
  qsizetype at = 0;
  for (auto it = paint.globalMatch(s); it.hasNext();) {
    auto m = it.next();
    auto name = m.captured(2);
    QColor c;
    if (name.startsWith("rgb")) {
      auto part = name.mid(4).chopped(1).split(',');
      auto v = [&](int i) { auto t = part.value(i).trimmed(); return qBound(0, int(t.endsWith('%') ? t.chopped(1).toDouble() * 2.55 : t.toDouble()), 255); };
      c = QColor(v(0), v(1), v(2));
    } else if (name != "none" && name != "url" && name != "inherit" && name != "currentColor")
      c = QColor(name);
    out += QStringView(s).mid(at, m.capturedStart() - at);
    out += c.isValid() && c.alpha() ? m.captured(1) + fn(c).name() : m.captured();
    at = m.capturedEnd();
  }
  return (out + s.mid(at)).toUtf8();
}
static const QRegularExpression &fontPattern() {
  static const QRegularExpression re("(font-family\\s*=\\s*)(\"[^\"]*\"|'[^']*')|(font-family\\s*:\\s*)([^;\"<]+)");
  return re;
}
QStringList svgFonts(const QByteArray &svg) {
  QStringList out;
  for (auto it = fontPattern().globalMatch(QString::fromUtf8(svg)); it.hasNext();) {
    auto m = it.next();
    auto name = m.captured(1).isEmpty() ? m.captured(4).trimmed() : m.captured(2).mid(1).chopped(1);
    name.remove('\'');
    if (!out.contains(name))
      out << name;
  }
  return out;
}
QByteArray refontSvg(const QByteArray &svg, const QString &from, const QString &to) {
  auto s = QString::fromUtf8(svg);
  QString out;
  qsizetype at = 0;
  for (auto it = fontPattern().globalMatch(s); it.hasNext();) {
    auto m = it.next();
    bool attribute = !m.captured(1).isEmpty();
    auto name = attribute ? m.captured(2).mid(1).chopped(1) : m.captured(4).trimmed();
    name.remove('\'');
    out += QStringView(s).mid(at, m.capturedStart() - at);
    out += !from.isEmpty() && name != from ? m.captured() : attribute ? m.captured(1) + '"' + to.toHtmlEscaped() + '"' : m.captured(3) + "'" + to.toHtmlEscaped() + "'";
    at = m.capturedEnd();
  }
  return (out + s.mid(at)).toUtf8();
}

// ---------------------------------------------------------------- shapes

static void through(QPainterPath &p, const QVector<QPointF> &pts) {
  for (qsizetype i = 0; i + 1 < pts.size(); ++i)
    p.quadTo(pts[i], (pts[i] + pts[i + 1]) / 2);
  p.lineTo(pts.last());
}
QPainterPath ribbon(const QVector<QPointF> &in, const QVector<double> &width) {
  QVector<QPointF> pts;
  QVector<double> half;
  for (qsizetype i = 0; i < in.size(); ++i)
    if (pts.isEmpty() || QLineF(pts.last(), in[i]).length() > .05) {
      pts << in[i];
      half << qMax(.02, width[i]);
    }
  QPainterPath out;
  out.setFillRule(Qt::WindingFill);
  if (pts.size() < 2) {
    if (!pts.isEmpty())
      out.addEllipse(pts[0], half[0], half[0]);
    return out;
  }
  bool ring = pts.size() > 3 && QLineF(pts.first(), pts.last()).length() < .1;
  QVector<QPointF> left, right;
  for (qsizetype i = 0; i < pts.size(); ++i) {
    auto a = i ? pts[i - 1] : ring ? pts[pts.size() - 2] : pts[0], b = i + 1 < pts.size() ? pts[i + 1] : ring ? pts[1] : pts.last();
    auto d = b - a;
    double len = std::hypot(d.x(), d.y());
    if (len < 1e-9)
      continue;
    QPointF n(-d.y() / len * half[i], d.x() / len * half[i]);
    left << pts[i] + n;
    right << pts[i] - n;
  }
  std::reverse(right.begin(), right.end());
  out.moveTo(left.first());
  through(out, left);
  if (ring) {
    out.closeSubpath();
    out.moveTo(right.first());
  } else
    out.lineTo(right.first());
  through(out, right);
  out.closeSubpath();
  if (!ring) {
    out.addEllipse(pts.first(), half.first(), half.first());
    out.addEllipse(pts.last(), half.last(), half.last());
    out.setFillRule(Qt::WindingFill);
    out = out.simplified();
    out.setFillRule(Qt::WindingFill);
  }
  return out;
}
QPainterPath flatNib(const QVector<QPointF> &trail, double width) {
  QVector<double> half;
  double run = 0, total = 0;
  for (qsizetype i = 1; i < trail.size(); ++i)
    total += QLineF(trail[i - 1], trail[i]).length();
  double soft = 1;
  for (qsizetype i = 0; i < trail.size(); ++i) {
    auto a = trail[qMax<qsizetype>(0, i - 1)], b = trail[qMin(trail.size() - 1, i + 1)];
    if (i)
      run += QLineF(trail[i - 1], trail[i]).length();
    // The pen is widest across its 45 degree edge.
    double want = .2 + .8 * std::fabs(std::sin(std::atan2(b.y() - a.y(), b.x() - a.x()) + M_PI / 4));
    soft = i ? soft * .6 + want * .4 : want;
    double end = qMin(1., qMin(run, total - run) / qMax(1., width) + .15);
    half << width / 2 * soft * end;
  }
  return ribbon(trail, half);
}
QVector<QPointF> smoothed(QVector<QPointF> p, int amount) {
  for (int n = 0; n < amount && p.size() > 2; ++n) {
    auto old = p;
    for (qsizetype i = 1; i + 1 < p.size(); ++i)
      p[i] = (old[i - 1] + old[i] * 2 + old[i + 1]) / 4;
  }
  return p;
}
QPainterPath stamps(const QVector<QPointF> &trail, double width, const QString &shape) {
  QPainterPath one, out;
  double r = qMax(1., width / 2);
  if (shape == "square")
    one.addRect(QRectF(-r, -r, 2 * r, 2 * r));
  else if (shape == "star") {
    QPolygonF star;
    for (int i = 0; i < 10; ++i) {
      double a = -M_PI / 2 + i * M_PI / 5, k = i % 2 ? r * .42 : r;
      star << QPointF(std::cos(a) * k, std::sin(a) * k);
    }
    one.addPolygon(star);
    one.closeSubpath();
  } else if (shape == "heart") {
    one.moveTo(0, r);
    one.cubicTo(-r * 1.6, 0, -r * .9, -r * 1.2, 0, -r * .4);
    one.cubicTo(r * .9, -r * 1.2, r * 1.6, 0, 0, r);
  } else
    one.addEllipse(QPointF(), r, r);
  out.setFillRule(Qt::WindingFill);
  double step = r * 2.6, left = 0;
  for (qsizetype i = 0; i < trail.size(); ++i) {
    if (!i) {
      out.addPath(one.translated(trail[0]));
      left = step;
      continue;
    }
    QLineF l(trail[i - 1], trail[i]);
    double at = left;
    for (; at <= l.length(); at += step)
      out.addPath(one.translated(l.pointAt(at / l.length())));
    left = at - l.length();
  }
  return out;
}
QPainterPath squareSweep(const QVector<QPointF> &trail, double width) {
  QPainterPath out;
  out.setFillRule(Qt::WindingFill);
  double r = width / 2;
  for (qsizetype i = 0; i < trail.size(); ++i) {
    auto a = trail[qMax<qsizetype>(0, i - 1)], b = trail[i];
    if (a.x() > b.x())
      std::swap(a, b);
    // The hull of the square at both ends.
    QPolygonF p;
    if (a.y() <= b.y())
      p << a + QPointF(-r, -r) << a + QPointF(r, -r) << b + QPointF(r, -r) << b + QPointF(r, r) << b + QPointF(-r, r) << a + QPointF(-r, r);
    else
      p << a + QPointF(-r, -r) << b + QPointF(-r, -r) << b + QPointF(r, -r) << b + QPointF(r, r) << a + QPointF(r, r) << a + QPointF(-r, r);
    out.addPolygon(p);
    out.closeSubpath();
  }
  return out;
}
const QVector<QPair<QString, QStringList>> &shapeGroups() {
  static const QVector<QPair<QString, QStringList>> groups = {
      {"Basic", {"triangle", "right", "diamond", "hexagon", "octagon", "trapezoid", "slanted", "half", "quarter", "ring", "pill"}},
      {"Symbols", {"heart", "star", "sparkle", "plus", "cross", "check", "bolt", "moon", "drop", "chevron", "both", "burst"}},
      {"Objects", {"cloud", "flower", "leaf", "house", "crown", "gear", "flag", "key", "tree"}},
      {"Speech", {"talk", "round", "think", "shout"}},
      {"Block shapes", {"stack", "hat", "reporter", "boolean", "cblock", "cap"}}};
  return groups;
}
QPainterPath shapeArt(const QString &name) {
  static const QHash<QString, QString> art = {
      {"triangle", "M50 0L100 87H0Z"},
      {"right", "M0 0L100 100H0Z"},
      {"diamond", "M50 0L100 50L50 100L0 50Z"},
      {"hexagon", "M25 0H75L100 43L75 86H25L0 43Z"},
      {"octagon", "M29 0H71L100 29V71L71 100H29L0 71V29Z"},
      {"trapezoid", "M25 0H75L100 60H0Z"},
      {"slanted", "M25 0H100L75 60H0Z"},
      {"half", "M0 50A50 50 0 0 1 100 50Z"},
      {"quarter", "M0 100V0A100 100 0 0 1 100 100Z"},
      {"ring", "M50 0A50 50 0 1 1 50 100A50 50 0 1 1 50 0ZM50 25A25 25 0 1 0 50 75A25 25 0 1 0 50 25Z"},
      {"pill", "M25 0H75A25 25 0 0 1 75 50H25A25 25 0 0 1 25 0Z"},
      {"heart", "M50 90C20 66 0 48 0 26C0 10 12 0 26 0C37 0 46 6 50 16C54 6 63 0 74 0C88 0 100 10 100 26C100 48 80 66 50 90Z"},
      {"star", "M50 0L62 36H100L69 58L81 95L50 72L19 95L31 58L0 36H38Z"},
      {"sparkle", "M50 0C54 34 66 46 100 50C66 54 54 66 50 100C46 66 34 54 0 50C34 46 46 34 50 0Z"},
      {"plus", "M34 0H66V34H100V66H66V100H34V66H0V34H34Z"},
      {"cross", "M20 0L50 30L80 0L100 20L70 50L100 80L80 100L50 70L20 100L0 80L30 50L0 20Z"},
      {"check", "M0 44L16 28L38 50L84 0L100 15L39 80Z"},
      {"bolt", "M55 0L5 58H40L28 100L82 38H46L66 0Z"},
      {"moon", "M64 0A50 50 0 1 0 100 74A42 42 0 0 1 64 0Z"},
      {"drop", "M40 0C54 24 80 46 80 68A40 38 0 0 1 0 68C0 46 26 24 40 0Z"},
      {"chevron", "M0 0H36L72 50L36 100H0L36 50Z"},
      {"both", "M0 30L30 0V18H70V0L100 30L70 60V42H30V60Z"},
      {"burst", "M50 0L60 21L79 9L78 32L100 35L85 52L98 71L76 71L74 94L55 81L40 100L33 78L11 83L18 61L0 48L20 38L13 16L36 22Z"},
      {"cloud", "M24 60A20 20 0 0 1 20 21A26 26 0 0 1 68 13A24 24 0 0 1 80 60Z"},
      {"flower", "M35 28A18 18 0 1 1 65 28A18 18 0 1 1 78 56A18 18 0 1 1 50 76A18 18 0 1 1 22 56A18 18 0 1 1 35 28Z"},
      {"leaf", "M0 100C0 40 30 0 100 0C100 70 60 100 14 92L6 100Z"},
      {"house", "M50 0L100 45H88V95H60V62H40V95H12V45H0Z"},
      {"crown", "M0 12L25 38L50 0L75 38L100 12L90 80H10Z"},
      {"gear", "M42 0H58L61 14L72 19L84 11L95 23L87 35L92 46L100 48V60L90 63L86 73L92 86L81 95L69 88L59 92L56 100H43L40 91L29 87L17 94L6 82L13 70L9 60L0 57V43L10 40L14 29L7 17L18 7L30 14L39 10ZM50 32A18 18 0 1 0 50 68A18 18 0 1 0 50 32Z"},
      {"flag", "M0 0H8V6C30 -6 50 18 80 6V54C50 66 30 42 8 54V100H0Z"},
      {"key", "M25 0A25 25 0 0 1 49 18H100V32H92V46H80V32H49A25 25 0 1 1 25 0ZM22 16A9 9 0 1 0 22 34A9 9 0 1 0 22 16Z"},
      {"tree", "M40 0L64 30H54L74 58H62L80 86H47V100H33V86H0L18 58H6L26 30H16Z"},
      {"talk", "M10 0H90A10 10 0 0 1 100 10V56A10 10 0 0 1 90 66H44L22 86V66H10A10 10 0 0 1 0 56V10A10 10 0 0 1 10 0Z"},
      {"round", "M50 0A50 34 0 1 1 42 67L18 86L22 62A50 34 0 0 1 50 0Z"},
      {"think", "M24 60A20 20 0 0 1 20 21A26 26 0 0 1 68 13A24 24 0 0 1 80 60ZM24 66A7 7 0 1 1 24 80A7 7 0 1 1 24 66ZM10 82A4 4 0 1 1 10 90A4 4 0 1 1 10 82Z"},
      {"shout", "M0 8L22 14L30 0L42 12L58 2L64 14L88 4L84 22L100 30L86 40L98 58L74 56L66 70L52 58L18 88L26 58L4 62L12 42L0 32L12 24Z"},
      {"stack", "M4 0H12L18 6H30L36 0H116A4 4 0 0 1 120 4V44A4 4 0 0 1 116 48H36L30 54H18L12 48H4A4 4 0 0 1 0 44V4A4 4 0 0 1 4 0Z"},
      {"hat", "M0 18C24 -6 64 -6 88 18H116A4 4 0 0 1 120 22V62A4 4 0 0 1 116 66H36L30 72H18L12 66H4A4 4 0 0 1 0 62Z"},
      {"reporter", "M20 0H100A20 20 0 0 1 100 40H20A20 20 0 0 1 20 0Z"},
      {"boolean", "M20 0H100L120 20L100 40H20L0 20Z"},
      {"cblock", "M4 0H12L18 6H30L36 0H116A4 4 0 0 1 120 4V36A4 4 0 0 1 116 40H52L46 46H34L28 40H20A4 4 0 0 0 16 44V64A4 4 0 0 0 20 68H116A4 4 0 0 1 120 72V84A4 4 0 0 1 116 88H36L30 94H18L12 88H4A4 4 0 0 1 0 84V4A4 4 0 0 1 4 0Z"},
      {"cap", "M4 0H12L18 6H30L36 0H116A4 4 0 0 1 120 4V44A4 4 0 0 1 116 48H4A4 4 0 0 1 0 44V4A4 4 0 0 1 4 0Z"}};
  return parsePathData(art.value(name, art["heart"]));
}
void outlineLines(QVector<VecItem> &items, QSet<int> &selected) {
  QVector<VecItem> next;
  QSet<int> now;
  for (int i = 0; i < items.size(); ++i) {
    auto item = items[i];
    bool line = selected.contains(i) && item.kind == VecItem::Path && item.stroke.style() != Qt::NoPen;
    if (line) {
      QPainterPathStroker s(item.stroke);
      s.setCurveThreshold(.1);
      auto edge = item;
      edge.path = s.createStroke(item.path).simplified();
      edge.fill = item.stroke.brush();
      edge.stroke = Qt::NoPen;
      item.stroke = Qt::NoPen;
      if (item.fill.style() != Qt::NoBrush) {
        now << int(next.size());
        next << item;
      }
      item = edge;
    }
    if (selected.contains(i))
      now << int(next.size());
    next << item;
  }
  items = next;
  selected = now;
}
void outlineText(QVector<VecItem> &items, const QSet<int> &selected) {
  for (int i : selected) {
    auto &item = items[i];
    if (item.kind != VecItem::Text)
      continue;
    QPainterPath p;
    p.setFillRule(Qt::WindingFill);
    double y = 0;
    for (auto &line : item.text.split('\n')) {
      p.addText(-QFontMetricsF(item.font()).horizontalAdvance(line) * item.align / 2, y, item.font(), line);
      y += item.fontSize * 1.2;
    }
    item.path = item.matrix.map(p);
    item.path.setFillRule(Qt::WindingFill);
    item.matrix = {};
    item.kind = VecItem::Path;
  }
}

// ---------------------------------------------------------------- line widths

namespace {
class WidthView : public QWidget {
public:
  struct Knot {
    int run;
    qsizetype at; // in the samples of its run
    double half;
  };
  explicit WidthView(const VecItem &item) : line(item) {
    setMinimumSize(520, 340);
    setMouseTracking(true);
    double half = item.stroke.widthF() / 2;
    for (int i = 0; i < item.path.elementCount(); ++i) {
      auto e = item.path.elementAt(i);
      if (e.type == QPainterPath::MoveToElement) {
        runs << QVector<QPointF>{QPointF(e)};
      } else if (e.type == QPainterPath::LineToElement) {
        QLineF l(runs.last().last(), e);
        for (int k = 1; k <= 8; ++k)
          runs.last() << l.pointAt(k / 8.);
      } else {
        QPainterPath c(runs.last().last());
        c.cubicTo(e, item.path.elementAt(i + 1), item.path.elementAt(i + 2));
        i += 2;
        for (int k = 1; k <= 16; ++k)
          runs.last() << c.pointAtPercent(k / 16.);
      }
      if (runs.last().size() == 1 || knots.size() < 60)
        knots << Knot{int(runs.size()) - 1, runs.last().size() - 1, half};
    }
    // Freehand lines have a point every few pixels; a few handles are enough.
    if (knots.size() > 12) {
      QVector<Knot> few;
      for (int r = 0; r < runs.size(); ++r) {
        auto n = runs[r].size() - 1;
        int count = int(qBound(qsizetype(2), n / 16, qsizetype(7)));
        for (int k = 0; k < count; ++k)
          few << Knot{r, n * k / (count - 1), half};
      }
      knots = few;
    }
  }
  QPainterPath result() const {
    QPainterPath out;
    out.setFillRule(Qt::WindingFill);
    for (int r = 0; r < runs.size(); ++r) {
      QVector<Knot> mine;
      for (auto &k : knots)
        if (k.run == r)
          mine << k;
      if (mine.isEmpty())
        continue;
      QVector<double> half;
      for (qsizetype i = 0; i < runs[r].size(); ++i) {
        qsizetype n = 0;
        while (n + 1 < mine.size() && mine[n + 1].at < i)
          ++n;
        auto &a = mine[n], &b = mine[qMin(n + 1, mine.size() - 1)];
        double t = b.at > a.at ? qBound(0., double(i - a.at) / double(b.at - a.at), 1.) : 0;
        half << a.half + (b.half - a.half) * t * t * (3 - 2 * t);
      }
      out.addPath(ribbon(runs[r], half));
    }
    out.setFillRule(Qt::WindingFill);
    return out;
  }

protected:
  QTransform view() const {
    auto b = line.path.boundingRect().adjusted(-20, -20, 20, 20);
    double s = qMin(width() / b.width(), height() / b.height());
    return QTransform::fromTranslate(-b.center().x(), -b.center().y()) * QTransform::fromScale(s, s) * QTransform::fromTranslate(width() / 2., height() / 2.);
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), theme().dark ? QColor("#262626") : QColor("#f2f2f2"));
    auto v = view();
    p.setPen(Qt::NoPen);
    p.setBrush(line.stroke.brush().color());
    p.drawPath(v.map(result()));
    double s = v.m11();
    for (int i = 0; i < knots.size(); ++i) {
      auto c = v.map(runs[knots[i].run][knots[i].at]);
      double r = qMax(7., knots[i].half * s);
      p.setBrush(Qt::NoBrush);
      p.setPen(QPen(QColor("#4c97ff"), i == active ? 2.4 : 1.4));
      p.drawEllipse(c, r, r);
      p.setBrush(Qt::white);
      p.drawEllipse(c, 4, 4);
    }
  }
  int nearest(QPointF p) const {
    int best = -1;
    double d = 1e9;
    for (int i = 0; i < knots.size(); ++i)
      if (double n = QLineF(view().map(runs[knots[i].run][knots[i].at]), p).length(); n < d) {
        d = n;
        best = i;
      }
    return best;
  }
  void mousePressEvent(QMouseEvent *e) override {
    active = nearest(e->position());
    mouseMoveEvent(e);
  }
  void mouseMoveEvent(QMouseEvent *e) override {
    if (!(e->buttons() & Qt::LeftButton))
      active = nearest(e->position());
    else if (active >= 0) {
      auto &k = knots[active];
      k.half = qBound(0., QLineF(view().map(runs[k.run][k.at]), e->position()).length() / view().m11(), 100.);
    }
    update();
  }

private:
  VecItem line;
  QVector<QVector<QPointF>> runs;
  QVector<Knot> knots;
  int active = -1;
};
} // namespace
bool editWidths(QWidget *parent, VecItem &item) {
  Modal m(parent, T("Line widths"), {580, 0});
  auto hint = new QLabel(T("Drag away from a point to make the line thicker there. The line becomes a shape."));
  hint->setObjectName("hint");
  hint->setWordWrap(true);
  m.body->addWidget(hint);
  auto v = new WidthView(item);
  m.body->addWidget(v, 1);
  m.buttons(T("Apply"));
  if (m.exec() != QDialog::Accepted)
    return false;
  item.path = v->result();
  item.fill = item.stroke.brush();
  item.stroke = Qt::NoPen;
  return true;
}

// ---------------------------------------------------------------- many costumes

namespace {
struct Art {
  QByteArray data;
  QString format;
  QPointF center;
  double resolution = 1;
};
QString sizeText(qint64 n) { return n < 1024 ? QString("%1 B").arg(n) : n < 1048576 ? QString("%1 KB").arg(n / 1024., 0, 'f', 1) : QString("%1 MB").arg(n / 1048576., 0, 'f', 2); }
QPixmap picture(const Art &a, QSize size) {
  QPixmap pm(size);
  pm.fill(theme().dark ? QColor("#262626") : QColor("#f2f2f2"));
  QPainter p(&pm);
  p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  auto fit = [&](QSizeF s) {
    s.scale(size - QSize(16, 16), Qt::KeepAspectRatio);
    return QRectF(QPointF((size.width() - s.width()) / 2, (size.height() - s.height()) / 2), s);
  };
  if (a.format == "svg") {
    auto r = SvgArt::load(a.data);
    if (r.valid && !r.box.isEmpty())
      r.render(p, fit(r.box.size()));
  } else if (auto img = QImage::fromData(a.data); !img.isNull())
    p.drawImage(fit(img.size()), img);
  return pm;
}
} // namespace

// A window with a preview and a choice of costumes, shared by the batch tools.
// change returns false for costumes it leaves alone.
static void batch(QWidget *parent, Project &project, int uid, int selected, const QString &title, bool copies,
                  const std::function<void(QFormLayout *, const std::function<void()> &)> &controls,
                  const std::function<bool(Art &)> &change,
                  const std::function<void(const std::function<void()> &)> &edit) {
  auto load = [&](const Obj &c) {
    Art a;
    a.format = c["dataFormat"].toString();
    a.center = {c["rotationCenterX"].toDouble(), c["rotationCenterY"].toDouble()};
    a.resolution = qMax(1., c["bitmapResolution"].toDouble(1));
    try {
      a.data = project.assets->get(assetKey(c));
    } catch (const QString &) {
    }
    return a;
  };
  Modal m(parent, title, {620, 0});
  auto looks = new QHBoxLayout;
  QLabel *views[2], *notes[2];
  for (int i : {0, 1}) {
    auto col = new QVBoxLayout;
    auto h = new QLabel(i ? T("After") : T("Before"));
    h->setObjectName("head");
    col->addWidget(h);
    views[i] = new QLabel;
    views[i]->setFixedSize(270, 190);
    col->addWidget(views[i]);
    notes[i] = new QLabel;
    notes[i]->setObjectName("hint");
    col->addWidget(notes[i]);
    looks->addLayout(col);
  }
  m.body->addLayout(looks);
  auto form = new QFormLayout;
  m.body->addLayout(form);
  auto list = project.targets[project.indexOf(uid)]["costumes"].toArray();
  auto first = selected >= 0 && selected < list.size() ? load(list[selected].toObject()) : Art{};
  views[0]->setPixmap(picture(first, views[0]->size()));
  notes[0]->setText(sizeText(first.data.size()));
  QTimer later;
  later.setSingleShot(true);
  later.setInterval(120);
  QObject::connect(&later, &QTimer::timeout, &m, [&] {
    auto a = first;
    change(a);
    views[1]->setPixmap(picture(a, views[1]->size()));
    notes[1]->setText(sizeText(a.data.size()));
  });
  controls(form, [&] { later.start(); });
  auto scope = new QComboBox;
  scope->addItems({T("This costume"), T("All costumes of this sprite"), T("All costumes in the project")});
  form->addRow(T("Apply to"), scope);
  auto result = new QComboBox;
  result->addItems({T("Replace the costume"), T("Add as a new costume")});
  if (copies) {
    form->addRow(T("Result"), result);
    QObject::connect(scope, &QComboBox::currentIndexChanged, &m, [&](int i) {
      result->setEnabled(i == 0);
      if (i)
        result->setCurrentIndex(0);
    });
  }
  m.buttons(T("Apply"));
  later.start();
  if (m.exec() != QDialog::Accepted)
    return;
  later.stop();
  struct Job {
    int target, index;
    Obj costume;
  };
  QVector<Job> jobs;
  for (int t = 0; t < project.targets.size(); ++t) {
    if (scope->currentIndex() < 2 && project.uids[t] != uid)
      continue;
    auto all = project.targets[t]["costumes"].toArray();
    for (int i = 0; i < all.size(); ++i)
      if (scope->currentIndex() > 0 || i == selected)
        jobs << Job{t, i, all[i].toObject()};
  }
  QProgressDialog wait(T("Working on the costumes..."), T("Cancel"), 0, int(jobs.size()), parent);
  wait.setWindowModality(Qt::WindowModal);
  wait.setMinimumDuration(400);
  qint64 before = 0, after = 0;
  int count = 0;
  QHash<QString, Obj> done; // the same drawing is often used many times
  for (int i = 0; i < jobs.size(); ++i) {
    wait.setValue(i);
    if (wait.wasCanceled())
      return;
    auto &c = jobs[i].costume;
    auto old = load(c), a = old;
    auto key = QString("%1|%2|%3").arg(assetKey(c)).arg(old.center.x()).arg(old.center.y());
    Obj made;
    if (done.contains(key))
      made = done[key];
    else if (!old.data.isEmpty() && change(a) && (a.data != old.data || a.center != old.center)) {
      made = makeCostume(*project.assets, "", a.data, a.format, a.center.x(), a.center.y(), int(a.resolution));
      // Zero and negative centres are valid here.
      made["rotationCenterX"] = a.center.x();
      made["rotationCenterY"] = a.center.y();
      before += old.data.size();
      after += a.data.size();
    }
    done[key] = made;
    if (made.isEmpty()) {
      c = {};
      continue;
    }
    made["name"] = c["name"];
    c = made;
    ++count;
  }
  wait.setValue(int(jobs.size()));
  if (count)
    edit([&] {
      for (auto &j : jobs) {
        if (j.costume.isEmpty())
          continue;
        auto all = project.targets[j.target]["costumes"].toArray();
        if (result->currentIndex() == 1) {
          QStringList names;
          for (auto v : all)
            names << v.toObject()["name"].toString();
          j.costume["name"] = uniqueIn(names, j.costume["name"].toString());
          all.insert(j.index + 1, j.costume);
        } else
          all[j.index] = j.costume;
        project.targets[j.target]["costumes"] = all;
      }
    });
  QMessageBox::information(parent, title, count ? T("%1 costumes changed: %2 before, %3 now.").arg(count).arg(sizeText(before), sizeText(after))
                                                : T("Nothing needed to change."));
}
static QSlider *slider(QFormLayout *f, const QString &label, int from, int to, int value, const std::function<void()> &changed) {
  auto row = new QHBoxLayout;
  auto s = new QSlider(Qt::Horizontal);
  s->setRange(from, to);
  s->setValue(value);
  s->setAccessibleName(label);
  auto n = new QLabel(QString::number(value));
  n->setFixedWidth(38);
  QObject::connect(s, &QSlider::valueChanged, n, [n, changed](int v) {
    n->setText(QString::number(v));
    changed();
  });
  row->addWidget(s);
  row->addWidget(n);
  f->addRow(label, row);
  return s;
}
QVector<PaintEditor::Ghost> Editor::ghosts() {
  QVector<PaintEditor::Ghost> out;
  auto list = target()["costumes"].toArray();
  int at = costumes->selected;
  auto n = [](const char *s, double other) { return addonValue("onion-skinning", s).toDouble(other); };
  bool tint = addonValue("onion-skinning", "mode").toString() == "tint";
  int back = int(n("previous", 1)), ahead = int(n("next", 1));
  // Far ones first, so that near ones are drawn over them.
  for (int d = qMax(back, ahead); d > 0; --d)
    for (int side : {-1, 1}) {
      int i = at + side * d;
      double opacity = (n("opacity", 25) - n("opacityStep", 10) * (d - 1)) / 100;
      if (d > (side < 0 ? back : ahead) || i < 0 || i >= list.size() || at < 0 || opacity <= 0)
        continue;
      auto c = list[i].toObject();
      try {
        auto data = project.assets->get(assetKey(c));
        QPointF center(c["rotationCenterX"].toDouble(), c["rotationCenterY"].toDouble());
        PaintEditor::Ghost g;
        if (c["dataFormat"] == "svg") {
          auto r = SvgArt::load(data);
          auto box = r.box;
          auto size = (box.size() * 2).toSize();
          if (size.isEmpty() || size.width() > 4000 || size.height() > 4000)
            continue;
          g.image = QImage(size, QImage::Format_ARGB32_Premultiplied);
          g.image.fill(Qt::transparent);
          QPainter p(&g.image);
          p.setRenderHint(QPainter::Antialiasing);
          r.render(p, QRectF(QPointF(), QSizeF(size)));
        } else {
          double k = qMax(1., c["bitmapResolution"].toDouble(1));
          auto img = QImage::fromData(data);
          g.image = img.scaled((QSizeF(img.size()) * 2 / k).toSize().expandedTo({1, 1})).convertToFormat(QImage::Format_ARGB32_Premultiplied);
          center /= k;
        }
        g.at = -center;
        g.opacity = opacity;
        g.previous = side < 0;
        if (tint) {
          QPainter p(&g.image);
          p.setCompositionMode(QPainter::CompositionMode_SourceAtop);
          p.fillRect(g.image.rect(), side < 0 ? QColor("#ff3b3b") : QColor("#3b6bff"));
        }
        out << g;
      } catch (const QString &) {
      }
    }
  return out;
}
void Editor::costumeTool(const QString &what) {
  int at = costumes->selected;
  auto run = [&](const QString &title, bool copies, auto controls, const std::function<bool(Art &)> &change) {
    batch(this, project, current, at, title, copies, controls, change, [&](const std::function<void()> &fn) {
      paintSignature.clear();
      edit(title, current, fn);
    });
  };
  if (what == "optimize") {
    QSlider *decimals = nullptr;
    QCheckBox *strong = nullptr, *hidden = nullptr;
    run(T("Optimize costumes"), true, [&](QFormLayout *f, const std::function<void()> &changed) {
      decimals = slider(f, T("Decimal places"), 0, 4, 2, changed);
      strong = new QCheckBox(T("Remove needless points"));
      strong->setChecked(true);
      hidden = new QCheckBox(T("Remove shapes that are fully covered"));
      f->addRow(strong);
      f->addRow(hidden);
      for (auto b : {strong, hidden})
        connect(b, &QCheckBox::toggled, b, changed);
      auto note = new QLabel(T("A costume that would look different is only tidied or left alone."));
      note->setObjectName("hint");
      f->addRow(note);
    }, [&](Art &a) {
      if (a.format != "svg")
        return false;
      auto next = optimizeSvg(a.data, a.center, decimals->value(), strong->isChecked(), hidden->isChecked());
      bool better = next.size() < a.data.size();
      if (better)
        a.data = next;
      return better;
    });
  } else if (what == "resize") {
    QSpinBox *percent = nullptr;
    QComboBox *anchor = nullptr;
    // The middle of all costumes of the sprite, measured from their centres.
    QRectF all;
    for (auto v : target()["costumes"].toArray()) {
      auto c = v.toObject();
      try {
        auto data = project.assets->get(assetKey(c));
        double k = qMax(1., c["bitmapResolution"].toDouble(1));
        auto size = c["dataFormat"] == "svg" ? svgBox(data, QSvgRenderer(readySvg(data))).size() : QSizeF(QImage::fromData(data).size()) / k;
        all = all.united(QRectF(QPointF(-c["rotationCenterX"].toDouble() / k, -c["rotationCenterY"].toDouble() / k), size));
      } catch (const QString &) {
      }
    }
    run(T("Resize costumes"), false, [&](QFormLayout *f, const std::function<void()> &changed) {
      percent = new QSpinBox;
      percent->setRange(5, 1000);
      percent->setValue(100);
      percent->setSuffix("%");
      percent->setButtonSymbols(QAbstractSpinBox::NoButtons);
      f->addRow(T("Size"), percent);
      anchor = new QComboBox;
      anchor->addItems({T("Rotation center"), T("Middle of all costumes of this sprite")});
      f->addRow(T("Keep in place"), anchor);
      connect(percent, &QSpinBox::valueChanged, percent, changed);
    }, [&](Art &a) {
      double k = percent->value() / 100.;
      if (k == 1)
        return false;
      auto fixed = anchor->currentIndex() ? all.center() : QPointF();
      if (a.format == "svg") {
        auto doc = VecDoc::parse(a.data, a.center);
        if (doc.items.isEmpty())
          return false;
        for (auto &i : doc.items)
          i.transform(QTransform::fromTranslate(-fixed.x(), -fixed.y()) * QTransform::fromScale(k, k) * QTransform::fromTranslate(fixed.x(), fixed.y()));
        a.data = doc.write(a.center);
        return true;
      }
      auto img = QImage::fromData(a.data);
      auto size = (QSizeF(img.size()) * k).toSize().expandedTo({1, 1});
      if (img.isNull() || size.width() > 8192 || size.height() > 8192)
        return false;
      a.center = a.center * k - fixed * a.resolution * (1 - k);
      a.data.clear();
      QBuffer b(&a.data);
      img.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).save(&b, "PNG");
      a.format = "png";
      return true;
    });
  } else if (what == "recolor") {
    QSlider *hue = nullptr, *sat = nullptr, *light = nullptr;
    run(T("Adjust colors"), true, [&](QFormLayout *f, const std::function<void()> &changed) {
      hue = slider(f, T("Color"), -180, 180, 0, changed);
      sat = slider(f, T("Saturation"), -100, 100, 0, changed);
      light = slider(f, T("Brightness"), -100, 100, 0, changed);
    }, [&](Art &a) {
      int dh = hue->value(), ds = sat->value(), dl = light->value();
      if (!dh && !ds && !dl)
        return false;
      auto fn = [=](QColor c) {
        float h, s, l, o;
        c.getHslF(&h, &s, &l, &o);
        h = h < 0 ? 0 : h + dh / 360.f;
        h -= std::floor(h);
        s = qBound(0.f, ds < 0 ? s * (1 + ds / 100.f) : s + (s > 0 ? (1 - s) * ds / 100.f : 0), 1.f);
        l = qBound(0.f, dl < 0 ? l * (1 + dl / 100.f) : l + (1 - l) * dl / 100.f, 1.f);
        return QColor::fromHslF(qMin(h, .9999f), s, l, o);
      };
      if (a.format == "svg") {
        a.data = recolorSvg(a.data, fn);
        return true;
      }
      auto img = QImage::fromData(a.data).convertToFormat(QImage::Format_ARGB32);
      if (img.isNull())
        return false;
      QHash<QRgb, QRgb> known;
      for (int y = 0; y < img.height(); ++y) {
        auto row = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x)
          if (qAlpha(row[x])) {
            auto it = known.find(row[x]);
            if (it == known.end())
              it = known.insert(row[x], fn(QColor::fromRgba(row[x])).rgba());
            row[x] = *it;
          }
      }
      a.data.clear();
      QBuffer b(&a.data);
      img.save(&b, "PNG");
      a.format = "png";
      return true;
    });
  } else if (what == "font") {
    QStringList used;
    for (auto &t : project.targets)
      for (auto v : t["costumes"].toArray())
        if (auto c = v.toObject(); c["dataFormat"] == "svg")
          try {
            for (auto &n : svgFonts(project.assets->get(assetKey(c))))
              if (!used.contains(n))
                used << n;
          } catch (const QString &) {
          }
    if (used.isEmpty()) {
      QMessageBox::information(this, T("Change font"), T("No costume contains text."));
      return;
    }
    QComboBox *from = nullptr, *to = nullptr;
    run(T("Change font"), false, [&](QFormLayout *f, const std::function<void()> &changed) {
      from = new QComboBox;
      from->addItem(T("Every font"), QString());
      for (auto &n : used)
        from->addItem(n, n);
      to = new QComboBox;
      to->addItems({"Sans Serif", "Serif", "Handwriting", "Marker", "Curly", "Pixel", "Scratch"});
      for (auto v : project.root["customFonts"].toArray())
        to->addItem(v.toObject()["family"].toString());
      f->addRow(T("Replace"), from);
      f->addRow(T("With"), to);
      connect(from, &QComboBox::currentIndexChanged, from, changed);
      connect(to, &QComboBox::currentTextChanged, to, changed);
    }, [&](Art &a) {
      if (a.format != "svg" || to->currentText().trimmed().isEmpty() || svgFonts(a.data).isEmpty())
        return false;
      a.data = refontSvg(a.data, from->currentData().toString(), to->currentText().trimmed());
      return true;
    });
  }
}

static const Korean texts{
    {"Vector tools", "벡터 도구"},
    {"Optimize costumes", "모양 최적화"},
    {"Resize costumes", "모양 크기 조절"},
    {"Adjust colors", "색 조절"},
    {"Change font", "글꼴 바꾸기"},
    {"Line widths", "선 굵기 조절"},
    {"Turn lines into shapes", "선을 도형으로"},
    {"Turn text into shapes", "글자를 도형으로"},
    {"Brush shape", "붓 모양"},
    {"Round brush", "둥근 붓"},
    {"Ribbon", "리본"},
    {"Circles", "원"},
    {"Squares", "사각형"},
    {"Stars", "별"},
    {"Hearts", "하트"},
    {"Square eraser", "사각 지우개"},
    {"Canvas color", "캔버스 색"},
    {"Same as the theme", "테마에 맞춤"},
    {"White", "흰색"}, {"Light gray", "밝은 회색"}, {"Gray", "회색"}, {"Dark gray", "어두운 회색"}, {"Black", "검은색"},
    {"Checkerboard", "체크무늬"},
    {"Choose a color...", "색 고르기..."},
    {"Drag away from a point to make the line thicker there. The line becomes a shape.", "점에서 바깥으로 끌면 그 부분이 굵어집니다. 선은 도형으로 바뀝니다."},
    {"Before", "전"},
    {"After", "후"},
    {"This costume", "이 모양"},
    {"All costumes of this sprite", "이 스프라이트의 모든 모양"},
    {"All costumes in the project", "프로젝트의 모든 모양"},
    {"Apply to", "적용 대상"},
    {"Apply", "적용"},
    {"Result", "결과"},
    {"Replace the costume", "원래 모양을 바꾸기"},
    {"Add as a new costume", "새 모양으로 추가"},
    {"Working on the costumes...", "모양을 처리하는 중..."},
    {"%1 costumes changed: %2 before, %3 now.", "모양 %1개를 바꿨습니다: %2 → %3"},
    {"Nothing needed to change.", "바꿀 것이 없습니다."},
    {"Decimal places", "소수점 자릿수"},
    {"Remove needless points", "필요 없는 점 지우기"},
    {"Remove shapes that are fully covered", "완전히 가려진 도형 지우기"},
    {"A costume that would look different is only tidied or left alone.", "모양이 달라질 수 있으면 숫자만 정리하거나 그대로 둡니다."},
    {"Rotation center", "회전 중심"},
    {"Middle of all costumes of this sprite", "이 스프라이트 모든 모양의 가운데"},
    {"Keep in place", "기준점"},
    {"No costume contains text.", "글자가 있는 모양이 없습니다."},
    {"Every font", "모든 글꼴"},
    {"Replace", "바꿀 글꼴"},
    {"With", "새 글꼴"},
    {"Select a line first.", "먼저 선을 선택하세요."},
    {"Select text first.", "먼저 글자를 선택하세요."},
};
