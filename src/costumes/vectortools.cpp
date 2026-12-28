#include "costumes/vectortools.h"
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
