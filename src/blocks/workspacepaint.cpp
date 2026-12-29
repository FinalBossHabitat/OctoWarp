#include "blocks/workspace.h"
#include "base/addons.h"
#include <cmath>

// ---------------------------------------------------------------- painting

QRectF Workspace::zoomButton(int i) const {
  return QRectF(width() - 57, height() - 146 + i * 44, 36, 36);
}
QRectF Workspace::vBar() const {
  auto r = contentBounds();
  QRectF c(canvasRect());
  double view = c.height() / zoom;
  r.adjust(0, -view * .85, 0, view * .85);
  double f = view / qMax(view, r.height()), t = (scroll.y() - r.top()) / qMax(1., r.height());
  double len = qMax(30., c.height() * f);
  return {c.right() - 8, qBound(2., t * c.height(), c.height() - len - 2), 6, len};
}
QRectF Workspace::hBar() const {
  auto r = contentBounds();
  QRectF c(canvasRect());
  double view = c.width() / zoom;
  r.adjust(-view * .85, 0, view * .85, 0);
  double f = view / qMax(view, r.width()), t = (scroll.x() - r.left()) / qMax(1., r.width());
  double len = qMax(30., c.width() * f);
  return {qBound(c.left() + 2, c.left() + t * c.width(), c.right() - len - 2),
          c.bottom() - 7, len, 6};
}
QRectF Workspace::flyBar() const {
  double h = height();
  double len = qMax(30., h * h / qMax(h, flyHeight));
  double span = qMax(1., flyHeight + 40 - h);
  return {double(paletteWidth() - 9), 2 + (h - len - 4) * qMin(1., flyScroll / span), 6, len};
}
void Workspace::drawScrollbars(QPainter &p) {
  p.setPen(Qt::NoPen);
  auto c = theme().scrollbar;
  c.setAlpha(210);
  p.setBrush(c);
  for (auto r : {vBar(), hBar(), flyBar()})
    p.drawRoundedRect(r, 3, 3);
}
void Workspace::drawCanvas(QPainter &p) {
  auto c = canvasRect();
  p.save();
  p.setClipRect(c);
  p.fillRect(c, theme().workspace);
  if (grid) {
    double step = 40 * zoom;
    while (step < 14)
      step *= 2;
    double ox = std::fmod(-scroll.x() * zoom, step), oy = std::fmod(-scroll.y() * zoom, step);
    // One dot is drawn once and then repeated.
    double size = qMax(1.5, 2 * zoom), ratio = devicePixelRatioF();
    int box = int(std::ceil(size * ratio)) + 1;
    static QPixmap dot;
    static QString drawnAs;
    if (auto as = QString("%1 %2 %3").arg(size).arg(ratio).arg(theme().grid.rgba()); as != drawnAs) {
      drawnAs = as;
      dot = QPixmap(box, box);
      dot.fill(Qt::transparent);
      QPainter q(&dot);
      q.setRenderHint(QPainter::Antialiasing);
      q.setPen(Qt::NoPen);
      q.setBrush(theme().grid);
      q.drawEllipse(QPointF(box / 2., box / 2.), size * ratio / 2, size * ratio / 2);
    }
    QVector<QPainter::PixmapFragment> dots;
    for (double x = c.left() + ox - step; x < c.right(); x += step)
      for (double y = c.top() + oy - step; y < c.bottom(); y += step)
        dots << QPainter::PixmapFragment::create(QPointF(std::round(x * ratio), std::round(y * ratio)) / ratio,
                                                 QRectF(0, 0, box, box), 1 / ratio, 1 / ratio);
    p.drawPixmapFragments(dots.constData(), int(dots.size()), dot);
  }
  if (!watermark.isNull()) {
    auto s = watermark.size().scaled(60, 60, Qt::KeepAspectRatio);
    p.setOpacity(.4);
    p.drawImage(QRectF(QPointF(c.right() - 14 - s.width(), c.top() + 20), s), watermark);
    p.setOpacity(1);
  }
  QRectF visible(toWorld(c.topLeft()), QSizeF(c.size()) / zoom);
  if (showAreas)
    for (auto &s : scripts) {
      auto &shown = preview && s->root == previewRoot ? preview : s;
      auto r = areaOf(*shown);
      if (r.isEmpty() || !r.intersects(visible))
        continue;
      auto tint = s->head->cat->primary;
      tint.setAlpha(150);
      p.setPen(QPen(tint, 1.5));
      tint.setAlpha(38);
      p.setBrush(tint);
      p.drawRoundedRect(QRectF(toScreen(r.topLeft()), r.size() * zoom), 14 * zoom, 14 * zoom);
    }
  for (auto &n : notes) { // connectors go beneath blocks
    if (n.block.isEmpty() || n.above)
      continue;
    if (auto s = scriptOf(n.block)) {
      auto v = s->find(n.block);
      auto a = s->pos + v->pos + QPointF(v->w, 20), b = n.rect.topLeft() + QPointF(0, 16);
      if (!QRectF(a, b).normalized().adjusted(-4, -4, 4, 4).intersects(visible))
        continue;
      p.setPen(QPen(QColor("#bca903"), 1.4));
      p.drawLine(toScreen(a), toScreen(b));
    }
  }
  p.save();
  // Whole pixels keep the text crisp while scrolling.
  double ratio = devicePixelRatioF();
  auto origin = (QPointF(c.topLeft()) - scroll * zoom) * ratio;
  p.translate(QPointF(std::round(origin.x()), std::round(origin.y())) / ratio);
  p.scale(zoom, zoom);
  for (auto &s : scripts) {
    if (preview && s->root == previewRoot)
      continue;
    if (s->bounds.adjusted(-34, 0, 0, 0).translated(s->pos).intersects(visible)) {
      s->paint(p, s->find(flash) ? flash : s->find(selected) ? selected : QString(),
               glow.contains(s->root), visible.translated(-s->pos));
      s->paintFolds(p, visible.translated(-s->pos));
      p.setBrush(Qt::NoBrush);
      p.setPen(QPen(runningColor, 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      for (auto &id : std::as_const(running))
        if (auto b = s->find(id))
          p.drawPath(b->path.translated(s->pos + b->pos));
    }
  }
  if (preview)
    preview->paint(p);
  if (target.kind == Target::Input) {
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(Qt::white, 4));
    p.drawPath(reporterPath(target.shape, target.highlight.width(),
                            target.highlight.height())
                   .translated(target.highlight.topLeft()));
  }
  p.restore();
  for (auto &n : notes) {
    auto r = commentScreen(n);
    if (!r.intersects(QRectF(c)))
      continue;
    p.setPen(QPen(QColor("#bca903"), 1));
    p.setBrush(QColor("#fef49c"));
    p.drawRoundedRect(r, 4, 4);
    double head = 32 * zoom;
    QPainterPath top;
    top.addRoundedRect(QRectF(r.left(), r.top(), r.width(), head), 4, 4);
    p.fillPath(top, QColor("#e4db8c"));
    drawIcon(p, n.minimized ? "forward" : "backward",
             {r.left() + 6 * zoom, r.top() + 6 * zoom, 20 * zoom, 20 * zoom}, QColor("#575e75"));
    drawIcon(p, "close",
             {r.right() - 26 * zoom, r.top() + 7 * zoom, 18 * zoom, 18 * zoom}, QColor("#575e75"));
    p.setPen(QColor("#575e75"));
    p.setFont(blockFont(14 * zoom, 400));
    if (n.minimized)
      p.drawText(QRectF(r.left() + 32 * zoom, r.top(), r.width() - 62 * zoom, head),
                 Qt::AlignVCenter | Qt::TextSingleLine,
                 QFontMetricsF(p.font()).elidedText(n.text.section('\n', 0, 0), Qt::ElideRight, r.width() - 62 * zoom));
    else {
      p.save();
      p.setClipRect(r.adjusted(8 * zoom, head, -8 * zoom, -4));
      p.drawText(r.adjusted(10 * zoom, head + 8 * zoom, -10 * zoom, 4000),
                 Qt::TextWordWrap, n.text.isEmpty() ? T("Say something...") : n.text);
      p.restore();
      if (n.above)
        continue; // as large as its text
      p.setPen(QPen(QColor("#bca903"), 1.4));
      for (int k = 4; k <= 10; k += 3)
        p.drawLine(QPointF(r.right() - k, r.bottom() - 3), QPointF(r.right() - 3, r.bottom() - k));
    }
  }
  for (int i = 0; i < 3; ++i) {
    auto r = zoomButton(i);
    p.setPen(QPen(theme().border, 1.6));
    p.setBrush(theme().dark ? (hoverZoom == i ? QColor("#333333") : QColor("#111111"))
                            : (hoverZoom == i ? QColor("#e9eef2") : QColor(Qt::white)));
    p.drawEllipse(r);
    auto fg = theme().dark ? QColor("#aaaaaa") : theme().text;
    drawIcon(p, i == 0 ? "zoomin" : i == 1 ? "zoomout" : "equal", r.adjusted(9, 9, -9, -9), fg);
  }
  p.restore();
}
void Workspace::drawPalette(QPainter &p) {
  auto &t = theme();
  int h = height();
  p.save();
  p.setClipRect(QRect(0, 0, paletteWidth(), h));
  p.fillRect(0, 0, paletteWidth(), h, t.toolbox);
  p.save();
  p.setClipRect(QRect(columnW, 0, flyW, h));
  p.translate(columnW, -std::round(flyScroll * devicePixelRatioF()) / devicePixelRatioF());
  p.scale(flyZoom, flyZoom);
  double top = flyScroll / flyZoom - 60, bottom = (flyScroll + h) / flyZoom + 60;
  for (auto &f : fly) {
    if (f.y + f.h < top || f.y > bottom)
      continue;
    if (f.kind == FlyItem::Heading) {
      bool note = f.category == "note";
      p.setFont(blockFont(note ? 16 : 18.6, note ? 400 : 700));
      p.setPen(note ? t.toolboxText : t.dark ? QColor(Qt::white) : t.text);
      p.drawText(QRectF(11, f.y, 340, f.h), Qt::AlignVCenter, f.text);
    } else if (f.kind == FlyItem::Button) {
      p.setPen(QPen(t.border, 1.5));
      p.setBrush(t.dark ? QColor("#1e1e1e") : QColor(Qt::white));
      p.drawRoundedRect(QRectF(11, f.y + 4, 330, 48), 6, 6);
      p.setFont(blockFont(16, 500));
      p.setPen(t.text);
      p.drawText(QRectF(11, f.y + 4, 330, 48), Qt::AlignCenter, f.text);
    } else {
      p.save();
      p.translate(0, f.y);
      if (f.check) {
        bool on = monitorShown && monitorShown(f.checkOp, f.checkId, f.params);
        QRectF box(10, f.script->pos.y() + f.script->head->h / 2 - 10, 20, 20);
        p.setPen(QPen(on ? t.accent : t.dark ? QColor("#888888") : QColor("#c6c6c6"), 1.5));
        p.setBrush(on ? t.accent : t.dark ? QColor("#1e1e1e") : QColor(Qt::white));
        p.drawRoundedRect(box, 4, 4);
        if (on) {
          p.setPen(QPen(Qt::white, 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
          p.drawPolyline(QPolygonF{box.topLeft() + QPointF(5, 10), box.topLeft() + QPointF(9, 14),
                                   box.topLeft() + QPointF(15, 6)});
        }
      }
      f.script->paint(p, {}, false);
      p.restore();
    }
  }
  p.restore();
  p.fillRect(0, 0, columnW, h, t.toolbox);
  auto list = visibleCategories();
  double step = categoryStep(list.size()), most = qMax(0., list.size() * step - (h - 54));
  if (columnFor != category) { // keep the current one in sight
    columnFor = category;
    for (int i = 0; i < list.size(); ++i)
      if (list[i]->id == category)
        columnScroll = qBound((i + 1) * step - (h - 54), columnScroll, i * step);
  }
  columnScroll = qBound(0., columnScroll, most);
  for (int i = 0; i < list.size(); ++i) {
    QRectF r(0, i * step - columnScroll, columnW - 1, step);
    if (r.bottom() < 0 || r.top() > h - 54)
      continue;
    auto c = list[i];
    if (c->id == category)
      p.fillRect(r, t.toolboxSelected);
    p.setPen(QPen(c->tertiary, 1));
    p.setBrush(c->primary);
    p.drawEllipse(QPointF(r.center().x(), r.top() + step * .5 - 7.5), 9.5, 9.5);
    p.setPen(t.toolboxText);
    p.setFont(blockFont(10.4, 400));
    p.drawText(QRectF(0, r.top() + step * .5 + 3, columnW, 16), Qt::AlignCenter,
               QFontMetrics(p.font()).elidedText(T(c->name), Qt::ElideRight, columnW - 2));
  }
  p.fillRect(QRect(0, h - 54, columnW, 54), t.accent);
  drawIcon(p, "extension", QRectF(18, h - 41, 27, 27), Qt::white);
  p.setPen(t.border);
  p.drawLine(columnW - 1, 0, columnW - 1, h - 54);
  p.drawLine(paletteWidth() - 1, 0, paletteWidth() - 1, h);
  p.restore();
}
void Workspace::paintEvent(QPaintEvent *e) {
  QPainter p(this);
  p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing |
                   QPainter::SmoothPixmapTransform);
  if (e->region().intersects(canvasRect()))
    drawCanvas(p);
  if (e->region().intersects(QRect(0, 0, paletteWidth(), height())))
    drawPalette(p);
  drawScrollbars(p);
  drawHoveredBlock(p);
  // Round corners. Painting over them is far cheaper than clipping to them.
  QPainterPath corners, inside;
  inside.setFillRule(Qt::WindingFill);
  inside.addRoundedRect(QRectF(rect()), 7, 7);
  inside.addRect(0, 0, 20, 20);
  corners.addRect(QRectF(rect()));
  static QPainterPath cut;
  static QSize cutFor;
  if (cutFor != size()) {
    cutFor = size();
    cut = corners.subtracted(inside);
  }
  p.fillPath(cut, theme().back);
  if (!report.block.isEmpty()) {
    auto s = scriptOf(report.block);
    QRectF anchor;
    if (s) {
      auto v = s->find(report.block);
      anchor = QRectF(toScreen(s->pos + v->pos), QSizeF(v->w, v->h) * zoom);
    } else
      for (auto &f : fly)
        if (f.script && f.script->root == report.block)
          anchor = QRectF(columnW + f.script->pos.x() * flyZoom,
                          (f.y + f.script->pos.y()) * flyZoom - flyScroll,
                          f.script->head->w * flyZoom, f.script->head->h * flyZoom);
    if (!anchor.isNull()) {
      p.setFont(blockFont(13, 500));
      auto text = report.text.isEmpty() ? " " : report.text;
      auto box = QFontMetricsF(p.font()).boundingRect(QRectF(0, 0, 300, 400), Qt::TextWordWrap, text);
      QRectF r(0, 0, qMax(44., box.width() + 26), box.height() + 16);
      r.moveCenter({anchor.center().x(), anchor.bottom() + 12 + r.height() / 2});
      QPainterPath path;
      path.addRoundedRect(r, 5, 5);
      QPainterPath tip;
      tip.addPolygon(QPolygonF{{r.center().x() - 8, r.top() + 1}, {r.center().x(), r.top() - 8},
                               {r.center().x() + 8, r.top() + 1}, {r.center().x() - 8, r.top() + 1}});
      p.setPen(QPen(theme().border, 1));
      p.setBrush(theme().dark ? QColor("#111111") : QColor(Qt::white));
      p.drawPath(path.united(tip));
      p.setPen(theme().text);
      p.drawText(r, Qt::AlignCenter | Qt::TextWordWrap, text);
    }
  }
  if (dragView && mode == Dragging) {
    p.setClipping(false);
    p.save();
    p.translate(canvasRect().topLeft());
    p.scale(zoom, zoom);
    p.translate(-scroll);
    p.save();
    p.translate(3, 5);
    p.setOpacity(.25);
    for (auto &b : dragView->all)
      p.fillPath(b->path.translated(dragView->pos + b->pos), Qt::black);
    p.restore();
    dragView->paint(p);
    p.restore();
  }
}
void Workspace::drawHoveredBlock(QPainter &p) {
  if (mode != Idle || hoverFly < 0 || hoverFly >= int(fly.size()) || !fly[size_t(hoverFly)].script)
    return;
  auto &f = fly[size_t(hoverFly)];
  p.save();
  p.setClipRect(QRect(columnW, 0, width() - columnW, height()), Qt::IntersectClip);
  p.translate(columnW, -flyScroll + f.y * flyZoom);
  p.scale(flyZoom, flyZoom);
  p.save();
  p.translate(3, 5);
  p.setOpacity(.25);
  for (auto &b : f.script->all)
    p.fillPath(b->path.translated(f.script->pos + b->pos), Qt::black);
  p.restore();
  f.script->paint(p, {}, false);
  p.restore();
}
QImage Workspace::picture(const std::vector<ScriptP> &of) const {
  QRectF all;
  for (auto &s : of)
    all |= s->bounds.translated(s->pos);
  if (all.isEmpty())
    return {};
  all.adjust(-12, -12, 12, 12);
  // Twice the size stays sharp, as long as the picture does not get enormous.
  double times = qMin(2., qMin(16000 / qMax(all.width(), all.height()), std::sqrt(6e7 / (all.width() * all.height()))));
  QImage out((all.size() * times).toSize().expandedTo({1, 1}), QImage::Format_ARGB32_Premultiplied);
  if (out.isNull())
    return {};
  out.fill(Qt::transparent);
  QPainter p(&out);
  p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
  p.scale(times, times);
  p.translate(-all.topLeft());
  for (auto &s : of)
    s->paint(p);
  return out;
}
void Workspace::resizeEvent(QResizeEvent *) {
  closeEditor();
  clampScroll();
  flyScroll = qBound(0., flyScroll, qMax(0., flyHeight - height() + 40));
}
