#include "costumes/paint.h"
#include "base/addons.h"
#include "costumes/knots.h"
#include "costumes/strokes.h"
#include "costumes/vectortools.h"
#include "project/project.h"
#include <cmath>

// ---------------------------------------------------------------- canvas

PaintCanvas::PaintCanvas(PaintEditor *e) : QWidget(e), ui(e) {
  setMouseTracking(true);
  setFocusPolicy(Qt::StrongFocus);
  setMinimumSize(200, 150);
}
double PaintCanvas::scale() const {
  return zoom * qMin(width() / (page.width() + 20.), height() / (page.height() + 20.));
}
QTransform PaintCanvas::view() const {
  double s = scale();
  return QTransform(s, 0, 0, s, width() / 2. + pan.x(), height() / 2. + pan.y());
}
QPointF PaintCanvas::toDoc(QPointF p) const { return view().inverted().map(p); }
void PaintCanvas::load(const QByteArray &data, bool vec, QPointF center, double resolution) {
  finishEntry = restyleEntry = nullptr;
  editing = -1;
  if (entry)
    entry->deleteLater();
  floating = {};
  mode = None;
  marquee = {};
  auto keep = selected;
  selected.clear();
  bool same = vec == vector;
  vector = vec;
  if (vector) {
    doc = VecDoc::parse(data, center);
    if (same)
      for (int i : keep)
        if (i < doc.items.size())
          selected << i;
  } else {
    image = QImage(page * int(res), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    auto src = QImage::fromData(data);
    QPainter p(&image);
    p.setRenderHint(QPainter::SmoothPixmapTransform, resolution != res);
    double f = res / qMax(1., resolution);
    p.translate(page.width() - center.x() * f, page.height() - center.y() * f);
    p.scale(f, f);
    p.drawImage(0, 0, src);
  }
  update();
}
void PaintCanvas::emitChange() {
  if (vector) {
    QPointF center;
    auto data = doc.write(center);
    emit ui->edited(data, "svg", center, 1);
    return;
  }
  // Crop to what was drawn, as Scratch does.
  int l = image.width(), r = -1, t = image.height(), b = -1;
  for (int y = 0; y < image.height(); ++y) {
    auto row = reinterpret_cast<const QRgb *>(image.constScanLine(y));
    for (int x = 0; x < image.width(); ++x)
      if (qAlpha(row[x])) {
        l = qMin(l, x);
        r = qMax(r, x);
        t = qMin(t, y);
        b = y;
      }
  }
  QRect box = r < 0 ? QRect(page.width() - 1, page.height() - 1, 2, 2) : QRect(QPoint(l, t), QPoint(r, b));
  emit ui->edited(pngOf(image.copy(box)), "png", QPointF(page.width() - box.left(), page.height() - box.top()), 2);
}
void PaintCanvas::setTool(const QString &t) {
  finish();
  tool = t;
  nodes.clear();
  hover = -1;
  if (t != "select" && t != "reshape")
    selected.clear();
  setCursor(clearCursor(t == "select" || t == "reshape" ? Qt::ArrowCursor : t == "text" ? Qt::IBeamCursor : Qt::CrossCursor));
  update();
}
void PaintCanvas::finish() {
  if (auto f = std::exchange(finishEntry, nullptr))
    f();
  if (entry) {
    entry->deleteLater();
    entry = nullptr;
  }
  dropFloating();
}
QPen PaintCanvas::strokePen(const QRectF &box) const {
  if (!ui->hasStroke || !ui->width->value())
    return Qt::NoPen;
  return QPen(ui->brush(true, box), ui->width->value(), Qt::SolidLine, ui->cap, ui->join);
}
QPen PaintCanvas::linePen(const QRectF &box) const {
  return QPen(ui->hasStroke ? ui->brush(true, box) : QBrush(ui->fill), qMax(1, ui->width->value()), Qt::SolidLine, ui->cap, ui->join);
}
QVector<QPointF> PaintCanvas::stroke() const { return smoothed(trail, ui->smooth->value()); }
int PaintCanvas::hit(QPointF p) const {
  double slack = 3 / scale();
  for (int i = int(doc.items.size()) - 1; i >= 0; --i) {
    auto &item = doc.items[i];
    if (item.hidden)
      continue;
    if (item.kind == VecItem::Path) {
      double w = slack + (item.stroke.style() == Qt::NoPen ? 0 : item.stroke.widthF() * qMax(1., item.stroke.joinStyle() == Qt::MiterJoin ? item.stroke.miterLimit() : 1.));
      if (!item.path.controlPointRect().adjusted(-w, -w, w, w).contains(p))
        continue;
    }
    auto o = item.outline();
    if (o.contains(p) || o.intersects(QRectF(p.x() - slack, p.y() - slack, 2 * slack, 2 * slack)))
      return i;
  }
  return -1;
}
QSet<int> PaintCanvas::withGroup(int index) const {
  QSet<int> out{index};
  auto &g = doc.items[index].groups;
  if (!g.isEmpty())
    for (int i = 0; i < doc.items.size(); ++i)
      if (!doc.items[i].groups.isEmpty() && doc.items[i].groups.first() == g.first())
        out << i;
  return out;
}
QRectF PaintCanvas::selectionBox() const {
  if (!floating.isNull())
    return QRectF(floatPos, QSizeF(floating.size()) / res);
  QRectF r;
  for (int i : selected)
    r = r.united(doc.items[i].bounds());
  return r;
}
QVector<QPointF> PaintCanvas::handles(const QRectF &box) const {
  auto r = view().mapRect(box).adjusted(-4, -4, 4, 4);
  auto c = r.center();
  return {r.topLeft(),     {c.x(), r.top()},    r.topRight(),   {r.right(), c.y()},
          r.bottomRight(), {c.x(), r.bottom()}, r.bottomLeft(), {r.left(), c.y()},
          {c.x(), r.bottom() + 24}};
}
void PaintCanvas::loadGhosts() {
  ghosts = ui->onion && ui->onion->isChecked() && ui->ghosts ? ui->ghosts() : QVector<PaintEditor::Ghost>();
  update();
}
