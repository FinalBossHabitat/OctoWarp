#include "drawing/vector.h"
#include <cmath>

static QString colorName(QColor c) { return c.name(QColor::HexRgb); }
static QString matrix(const QTransform &m) {
  return QString("matrix(%1 %2 %3 %4 %5 %6)")
      .arg(m.m11(), 0, 'g', 8).arg(m.m12(), 0, 'g', 8).arg(m.m21(), 0, 'g', 8)
      .arg(m.m22(), 0, 'g', 8).arg(m.dx(), 0, 'g', 8).arg(m.dy(), 0, 'g', 8);
}
QByteArray VecDoc::write(QPointF &center, int decimals) const {
  auto box = bounds();
  if (items.isEmpty() || box.isEmpty())
    box = QRectF(-1, -1, 2, 2);
  box.adjust(-.5, -.5, .5, .5);
  center = -box.topLeft();
  QString defs, body;
  int next = 0;
  auto paint = [&](const QBrush &b, const char *attr) {
    QString key = QLatin1String(attr);
    if (b.style() == Qt::NoBrush)
      return QString(" %1=\"none\"").arg(key);
    if (auto g = b.gradient()) {
      auto id = QString("g%1").arg(++next);
      QString more = b.transform().isIdentity() ? QString() : " gradientTransform=\"" + matrix(b.transform()) + "\"";
      if (g->spread() != QGradient::PadSpread)
        more += g->spread() == QGradient::ReflectSpread ? " spreadMethod=\"reflect\"" : " spreadMethod=\"repeat\"";
      QString stops;
      for (auto &s : g->stops())
        stops += QString("<stop offset=\"%1\" stop-color=\"%2\" stop-opacity=\"%3\"/>")
                     .arg(svgNumber(s.first), colorName(s.second), svgNumber(s.second.alphaF()));
      if (g->type() == QGradient::RadialGradient) {
        auto r = static_cast<const QRadialGradient *>(g);
        defs += "<radialGradient" + more + QString(" id=\"%1\" gradientUnits=\"userSpaceOnUse\" cx=\"%2\" cy=\"%3\" r=\"%4\" fx=\"%5\" fy=\"%6\">%7</radialGradient>")
                    .arg(id, svgNumber(r->center().x()), svgNumber(r->center().y()), svgNumber(r->radius()),
                         svgNumber(r->focalPoint().x()), svgNumber(r->focalPoint().y()), stops);
      } else {
        auto l = static_cast<const QLinearGradient *>(g);
        defs += "<linearGradient" + more + QString(" id=\"%1\" gradientUnits=\"userSpaceOnUse\" x1=\"%2\" y1=\"%3\" x2=\"%4\" y2=\"%5\">%6</linearGradient>")
                    .arg(id, svgNumber(l->start().x()), svgNumber(l->start().y()), svgNumber(l->finalStop().x()),
                         svgNumber(l->finalStop().y()), stops);
      }
      return QString(" %1=\"url(#%2)\"").arg(key, id);
    }
    auto c = b.color();
    QString out = QString(" %1=\"%2\"").arg(key, colorName(c));
    if (c.alpha() < 255)
      out += QString(" %1-opacity=\"%2\"").arg(key, svgNumber(c.alphaF()));
    return out;
  };
  auto outline = [&](const VecItem &i) {
    if (i.stroke.style() == Qt::NoPen)
      return QString();
    auto out = paint(i.stroke.brush(), "stroke") + QString(" stroke-width=\"%1\" stroke-linecap=\"%2\" stroke-linejoin=\"%3\"")
                    .arg(svgNumber(i.stroke.widthF()),
                         i.stroke.capStyle() == Qt::RoundCap ? "round" : i.stroke.capStyle() == Qt::SquareCap ? "square" : "butt",
                         i.stroke.joinStyle() == Qt::RoundJoin ? "round" : i.stroke.joinStyle() == Qt::BevelJoin ? "bevel" : "miter");
    if (i.stroke.joinStyle() == Qt::MiterJoin && std::fabs(i.stroke.miterLimit() - 2) > 1e-6)
      out += QString(" stroke-miterlimit=\"%1\"").arg(svgNumber(i.stroke.miterLimit() * 2));
    return out;
  };
  QVector<int> open;
  for (auto &i : items) {
    int same = 0;
    while (same < open.size() && same < i.groups.size() && open[same] == i.groups[same])
      ++same;
    while (open.size() > same) {
      body += "</g>";
      open.removeLast();
    }
    while (open.size() < i.groups.size()) {
      open << i.groups[open.size()];
      auto name = groupNames.value(open.last());
      body += name.isEmpty() || decimals >= 0 ? QString("<g>") : "<g data-name=\"" + name.toHtmlEscaped() + "\">";
    }
    QString opacity = i.opacity < 1 ? QString(" opacity=\"%1\"").arg(svgNumber(i.opacity)) : QString();
    if (i.hidden)
      opacity += " display=\"none\"";
    if (!i.label.isEmpty() && decimals < 0)
      opacity += " data-name=\"" + i.label.toHtmlEscaped() + "\"";
    if (!i.blend.isEmpty()) {
      // Browsers read the style, the renderer of the stage the attribute.
      if (blendMode(i.blend) != QPainter::CompositionMode_SourceOver)
        opacity += " comp-op=\"" + i.blend + "\"";
      opacity += " style=\"mix-blend-mode:" + i.blend.toHtmlEscaped() + "\"";
    }
    if (i.kind == VecItem::Text && i.align)
      opacity += i.align == 1 ? " text-anchor=\"middle\"" : " text-anchor=\"end\"";
    if (!i.clip.isEmpty()) { // a drawing inside the drawing cuts at its edges
      auto r = i.clip.boundingRect();
      auto x = svgNumber(r.x()), y = svgNumber(r.y()), w = svgNumber(r.width()), h = svgNumber(r.height());
      body += "<svg x=\"" + x + "\" y=\"" + y + "\" width=\"" + w + "\" height=\"" + h + "\" viewBox=\"" + x + " " + y + " " + w + " " + h + "\">";
    }
    if (i.kind == VecItem::Path) {
      body += "<path d=\"" + (decimals < 0 ? pathData(i.path) : shortPathData(i.path, decimals)) + "\"" + paint(i.fill, "fill");
      if (i.path.fillRule() == Qt::OddEvenFill)
        body += " fill-rule=\"evenodd\"";
      body += outline(i) + opacity + "/>";
    } else if (i.kind == VecItem::Text) {
      body += QString("<text transform=\"%1\" font-family=\"%2\" font-size=\"%3\"%4%5%6%7 xml:space=\"preserve\">")
                  .arg(matrix(i.matrix), i.family.toHtmlEscaped(), svgNumber(i.fontSize), paint(i.fill, "fill"),
                       i.weight == 400 ? "" : i.weight == 700 ? " font-weight=\"bold\"" : QString(" font-weight=\"%1\"").arg(i.weight), i.italic ? " font-style=\"italic\"" : "", outline(i) + opacity);
      auto lines = i.text.split('\n');
      if (lines.size() == 1)
        body += i.text.toHtmlEscaped();
      else
        for (int k = 0; k < lines.size(); ++k)
          body += QString("<tspan x=\"0\" y=\"%1\">%2</tspan>").arg(svgNumber(k * i.lineHeight())).arg(lines[k].toHtmlEscaped());
      body += "</text>";
    } else {
      // Unwrap the original <svg> so that its contents scale with the group.
      auto raw = QString::fromUtf8(i.raw);
      static const QRegularExpression start("<svg[^>]*>");
      auto m = start.match(raw);
      auto end = raw.lastIndexOf("</svg>");
      static const QRegularExpression ns("xmlns:\\w+=(\"[^\"]*\"|'[^']*')");
      QString spaces;
      for (auto it = ns.globalMatch(m.captured()); it.hasNext();)
        spaces += " " + it.next().captured();
      if (m.hasMatch() && end > 0)
        body += "<g transform=\"" + matrix(i.matrix) + "\"" + spaces + opacity + ">" +
                raw.mid(m.capturedEnd(), end - m.capturedEnd()) + "</g>";
    }
    if (!i.clip.isEmpty())
      body += "</svg>";
  }
  for (int k = 0; k < open.size(); ++k)
    body += "</g>";
  return QString("<svg version=\"1.1\" xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" "
                 "width=\"%1\" height=\"%2\" viewBox=\"0 0 %1 %2\">%3<g transform=\"translate(%4 %5)\">%6</g></svg>")
      .arg(svgNumber(box.width()), svgNumber(box.height()), defs.isEmpty() ? "" : "<defs>" + defs + "</defs>",
           svgNumber(center.x()), svgNumber(center.y()), body)
      .toUtf8();
}
// The renderer knows masks but no clip paths. A white shape masks the same way.
