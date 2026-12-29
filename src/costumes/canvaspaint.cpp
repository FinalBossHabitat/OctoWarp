#include "costumes/paint.h"
#include "base/addons.h"
#include "costumes/knots.h"
#include <cmath>

// Zooms in on a small costume that was just opened.
void PaintCanvas::fitCostume() {
  fitting = false;
  QRectF box = doc.bounds();
  if (!vector) {
    auto in = QImage(image).createAlphaMask();
    auto r = QRegion(QBitmap::fromImage(in)).boundingRect();
    box = QRectF((QPointF(r.topLeft()) - middle()) / res, QSizeF(r.size()) / res);
  }
  zoom = 1;
  pan = {};
  if (!box.isEmpty()) {
    zoom = qBound(1., .75 * qMin(width() / box.width(), height() / box.height()) / scale(), 6.);
    if (zoom > 1)
      pan = -box.center() * scale();
  }
}
// The page and what surrounds it.
void PaintCanvas::drawSheet(QPainter &p) const {
  // The page follows the theme unless a colour was chosen for it.
  bool dark = theme().dark, checks = ui->settings.value("canvasChecks", true).toBool();
  QColor chosen(ui->settings.value("canvas").toString()), cellA = dark ? QColor("#2b2b2b") : QColor("#ffffff"),
      cellB = dark ? QColor("#1f1f1f") : QColor("#e9eef7");
  if (chosen.isValid()) {
    cellA = chosen;
    int l = chosen.lightness();
    cellB = l < 40 ? QColor::fromHsl(qMax(0, chosen.hslHue()), chosen.hslSaturation(), l + 18) : chosen.darker(l > 200 ? 108 : 114);
  }
  auto v = view();
  auto stage = v.mapRect(sheet());
  // The squares cover the whole view, so they stay when the page gets small.
  double cell = 8 * scale();
  while (cell < 6)
    cell *= 2;
  auto fill = [&](const QRectF &r, QColor a, QColor b) {
    p.fillRect(r, a);
    if (!checks)
      return;
    QImage tile(2, 2, QImage::Format_RGB32);
    tile.fill(a);
    tile.setPixelColor(1, 0, b);
    tile.setPixelColor(0, 1, b);
    QBrush squares(tile);
    squares.setTransform(QTransform::fromTranslate(stage.left(), stage.top()).scale(cell, cell));
    p.fillRect(r, squares);
  };
  p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform, false);
  fill(rect(), dark ? QColor("#202020") : QColor("#dbe4f1"), dark ? QColor("#151515") : QColor("#cbd7e8"));
  fill(stage.intersected(QRectF(rect())), cellA, cellB);
  p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  p.setPen(QPen(dark ? QColor("#4a4a4a") : QColor("#a9b8cf"), 1));
  p.setBrush(Qt::NoBrush);
  p.drawRect(stage);
}
// What is being drawn in a vector costume, in its coordinates.
void PaintCanvas::drawStroke(QPainter &p) const {
  if (mode == Draw && tool != "eraser") {
    if (tool == "brush" && ui->nib == "shape") {
      p.setPen(QPen(ui->fill, 3 / scale(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      p.setBrush(Qt::NoBrush);
      p.drawPolygon(QPolygonF(trail));
    } else if (tool == "brush" && ui->nib != "round") {
      p.setPen(Qt::NoPen);
      p.setBrush(ui->fill);
      p.drawPath(brushPath());
    } else if (tool == "brush") {
      p.setPen(QPen(ui->fill, ui->brushSize->value(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      auto points = stroke();
      p.drawPolyline(points.constData(), int(points.size()));
    } else if (tool == "pen") {
      QPolygonF line(trail);
      p.setPen(continued.first >= 0 ? doc.items[continued.first].stroke : linePen(line.boundingRect()));
      p.setBrush(Qt::NoBrush);
      p.drawPolyline(line);
    } else {
      auto path = shape(start, last, shift);
      auto box = path.boundingRect();
      p.setPen(tool == "line" ? linePen(box) : strokePen(box));
      p.setBrush(tool == "line" ? QBrush(Qt::NoBrush) : ui->brush(false, box));
      p.drawPath(path);
    }
  }
  if (tool == "pen" && (mode == None || mode == Draw)) {
    // Shows where the line would be joined or closed.
    auto end = lineEnd(last);
    if (auto at = end.first >= 0 ? endPoint(end) : trailCloses(last) ? trail.first() : QPointF(); end.first >= 0 || trailCloses(last)) {
      QPen ring(QColor("#4c97ff"), 2);
      ring.setCosmetic(true);
      p.setPen(ring);
      p.setBrush(Qt::white);
      p.drawEllipse(at, 6 / scale(), 6 / scale());
    }
  }
  if (mode == Draw && tool == "eraser")
    p.fillPath(rubPath(), QColor(255, 120, 140, 110));
}
// The marks of the selection, the points and the frame that selects.
void PaintCanvas::drawSelection(QPainter &p) const {
  QColor blue("#4c97ff");
  auto v = view();
  // What a click would take.
  if (mode == None && vector && hover >= 0 && hover < doc.items.size() && editing < 0 && !selected.contains(hover)) {
    p.setPen(QPen(blue, 1.6));
    p.setBrush(Qt::NoBrush);
    for (int i : tool == "select" ? withGroup(hover) : QSet<int>{hover}) {
      auto &item = doc.items[i];
      p.drawPath(v.map(item.kind == VecItem::Path ? item.path : item.outline()));
    }
  }
  if (tool == "reshape") {
    for (int i : selected) {
      if (i >= doc.items.size() || doc.items[i].kind != VecItem::Path)
        continue;
      p.setPen(QPen(blue, 1.4));
      p.setBrush(Qt::NoBrush);
      p.drawPath(v.map(doc.items[i].path));
      auto all = strands(doc.items[i].path);
      // Only chosen points show their handles.
      eachKnot(all, [&](Knot &k, int n, Strand &) {
        if (!nodes.contains({i, n}))
          return;
        auto at = v.map(k.at);
        for (auto end : {k.in, k.out})
          if (end != k.at) {
            p.setPen(QPen(blue, 1.2));
            p.drawLine(at, v.map(end));
            p.setBrush(Qt::white);
            p.drawEllipse(v.map(end), 4, 4);
          }
      });
      eachKnot(all, [&](Knot &k, int n, Strand &) {
        bool on = nodes.contains({i, n});
        p.setPen(QPen(on ? QColor(Qt::white) : blue, 1.6));
        p.setBrush(on ? blue : QColor(Qt::white));
        p.drawEllipse(v.map(k.at), on ? 6 : 5, on ? 6 : 5);
      });
    }
  } else if (auto box = selectionBox(); !box.isEmpty() && tool == "select" && mode != Rotate) { // as in Scratch, nothing is around it while it turns
    p.setPen(QPen(blue, 1.4));
    p.setBrush(Qt::NoBrush);
    p.drawRect(v.mapRect(box));
    if (vector) {
      auto h = handles(box);
      // An arrow to both sides hangs below, to turn it.
      p.setPen(QPen(blue, 2, Qt::SolidLine, Qt::FlatCap));
      p.drawLine(h[5], h[8]);
      QPainterPath bow(h[8] + QPointF(-7, -2));
      bow.quadTo(h[8] + QPointF(0, 5), h[8] + QPointF(7, -2));
      p.setPen(QPen(blue, 2.6, Qt::SolidLine, Qt::FlatCap));
      p.drawPath(bow);
      p.setPen(QPen(blue, 1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      p.setBrush(blue);
      for (int side : {-1, 1})
        p.drawPolygon(QPolygonF{h[8] + QPointF(side * 9, -5), h[8] + QPointF(side * 9, 1), h[8] + QPointF(side * 3.5, -5)});
      p.setPen(Qt::NoPen);
      for (int i = 0; i < 8; ++i) {
        p.setBrush(QColor(0, 0, 0, 30));
        p.drawEllipse(h[i], 5.5, 5.5);
        p.setBrush(blue);
        p.drawEllipse(h[i], 4, 4);
      }
    }
  }
  if (mode == Marquee) {
    p.setPen(QPen(blue, 1, Qt::DashLine));
    p.setBrush(QColor(76, 151, 255, 30));
    p.drawRect(v.mapRect(QRectF(start, last).normalized()));
  }
}
void PaintCanvas::paintEvent(QPaintEvent *) {
  if (mode == None)
    QTimer::singleShot(0, ui, &PaintEditor::followSelection);
  if (ui->layers && vector && mode == None)
    QTimer::singleShot(0, ui->layers, &LayerTree::follow);
  if (fitting)
    fitCostume();
  QPainter p(this);
  p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  QPainterPath clip;
  clip.addRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 5, 5);
  p.setClipPath(clip);
  drawSheet(p);
  auto v = view();
  p.setRenderHint(QPainter::Antialiasing);
  p.save();
  p.setTransform(v, true);
  auto spirits = [&] {
    for (auto &g : std::as_const(ghosts)) {
      p.setOpacity(g.opacity);
      p.drawImage(QRectF(g.at, QSizeF(g.image.size()) / res), g.image);
    }
    p.setOpacity(1);
  };
  bool above = addonValue("onion-skinning", "layering").toString() == "front";
  if (!above)
    spirits();
  if (vector && editing >= 0 && editing < doc.items.size()) {
    auto rest = doc;
    rest.items.remove(editing);
    rest.paint(p);
  } else if (vector)
    doc.paint(p);
  else {
    p.drawImage(sheet(), image);
    if (!floating.isNull())
      p.drawImage(QRectF(floatPos, QSizeF(floating.size()) / res), floating);
  }
  if (above)
    spirits();
  if (vector)
    drawStroke(p);
  p.restore();
  p.setPen(QPen(QColor("#ff4c97"), 1));
  for (auto &g : std::as_const(guides))
    p.drawLine(v.map(g));
  // Rotation centre
  auto c = v.map(QPointF());
  p.setPen(QPen(QColor(150, 160, 190, 150), 1));
  p.setBrush(Qt::NoBrush);
  p.drawEllipse(c, 6, 6);
  p.drawLine(c - QPointF(9, 0), c + QPointF(9, 0));
  p.drawLine(c - QPointF(0, 9), c + QPointF(0, 9));
  drawSelection(p);
  p.setClipping(false);
  p.setPen(theme().border);
  p.setBrush(Qt::NoBrush);
  p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 5, 5);
}
