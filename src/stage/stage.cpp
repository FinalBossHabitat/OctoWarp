#include "stage/stage.h"
#include "stage/gpu.h"
#include "blocks/specs.h"
#include <cmath>

StageView::StageView(VM &v, QWidget *parent) : QWidget(parent), vm(v) {
  setMouseTracking(true);
  setFocusPolicy(Qt::StrongFocus);
  ask = new QWidget(this);
  ask->setObjectName("ask");
  ask->setAttribute(Qt::WA_StyledBackground);
  ask->setStyleSheet("QWidget#ask{background:white;border:2px solid #d9d9d9;border-radius:8px;}"
                     "QLabel{color:#575e75;font-weight:bold;}"
                     "QLineEdit{background:white;color:#575e75;border:1px solid #c6c6c6;border-radius:16px;padding:0 14px;}");
  auto l = new QVBoxLayout(ask);
  l->setContentsMargins(12, 10, 12, 10);
  askLabel = new QLabel;
  askLabel->setWordWrap(true);
  l->addWidget(askLabel);
  auto row = new QHBoxLayout;
  askEdit = new QLineEdit;
  askEdit->setAccessibleName(T("Answer"));
  row->addWidget(askEdit);
  auto ok = new QPushButton("✓");
  ok->setFixedSize(32, 32);
  ok->setAccessibleName(T("Submit answer"));
  ok->setStyleSheet("QPushButton{background:#4c97ff;color:white;border-radius:16px;border:0;padding:0;font-size:16px;}");
  row->addWidget(ok);
  l->addLayout(row);
  ask->hide();
  auto submit = [this] {
    vm.answerQuestion(askEdit->text());
    askEdit->clear();
    setFocus();
  };
  connect(askEdit, &QLineEdit::returnPressed, this, submit);
  connect(ok, &QPushButton::clicked, this, submit);
}
double StageView::scale() const {
  return qMin(width() / double(vm.opt.width), height() / double(vm.opt.height));
}
QPointF StageView::origin() const {
  double s = scale();
  return {(width() - vm.opt.width * s) / 2, (height() - vm.opt.height * s) / 2};
}
QPointF StageView::toStage(QPointF p) const { return (p - origin()) / scale(); }
void StageView::refresh() {
  if (vm.asking != asked) {
    asked = vm.asking;
    askLabel->setText(vm.question);
    askLabel->setVisible(!vm.question.isEmpty());
    ask->setVisible(asked);
    if (asked) {
      ask->adjustSize();
      resizeEvent(nullptr);
      askEdit->setFocus();
    }
  }
  if (gpu)
    gpu->lerp = lerp;
  redraw();
}
void StageView::useGpu(bool on, bool smoothEdges) {
  delete gpu;
  gpu = nullptr;
  auto system = QGuiApplication::platformName();
  if (!on || system == "offscreen" || system == "minimal")
    return;
  gpu = new GpuStage(vm, this, [this](QPainter &p) { paintAbove(p, true); });
  if (smoothEdges) {
    auto f = gpu->format();
    f.setSamples(4);
    gpu->setFormat(f);
  }
  connect(gpu, &GpuStage::failed, this, [this] { useGpu(false); });
  gpu->lower();
  resizeEvent(nullptr);
  gpu->show();
}
void StageView::redraw() { gpu ? gpu->update() : update(); }
QString StageView::card() const { return gpu ? gpu->card : QString(); }
void StageView::resizeEvent(QResizeEvent *) {
  double s = scale();
  auto o = origin();
  if (gpu) {
    gpu->setGeometry(rect());
    gpu->area = QRectF(o, QSizeF(vm.opt.width, vm.opt.height) * s);
    gpu->update();
  }
  int w = int(vm.opt.width * s) - 16;
  ask->resize(w, ask->sizeHint().height());
  ask->move(int(o.x()) + 8, int(o.y() + vm.opt.height * s) - ask->height() - 8);
}
QColor StageView::pickColor(QPoint global) {
  auto p = mapFromGlobal(global);
  if (!rect().contains(p))
    return {};
  auto s = toStage(p);
  auto img = vm.snapshot();
  QPoint at(int(s.x()), int(s.y()));
  return img.rect().contains(at) ? QColor(img.pixel(at)) : QColor();
}

// ---------------------------------------------------------------- drawing

void StageView::paintAbove(QPainter &p, bool corners) {
  double s = scale();
  auto o = origin();
  if (corners) { // cover what lies outside of the rounded stage
    QPainterPath out, in;
    out.addRect(rect());
    double r = editing && !filming ? 7 : 0;
    in.addRoundedRect(QRectF(o, QSizeF(vm.opt.width, vm.opt.height) * s), r, r);
    p.fillPath(out - in, theme().back);
  }
  p.translate(o);
  p.scale(s, s);
  drawAbove(p);
}
void StageView::drawAbove(QPainter &p) {
  for (auto &t : vm.order)
    if (t->visible && !t->bubble.text.isEmpty())
      drawBubble(p, *t);
  for (auto &m : vm.monitors)
    if (m.visible)
      drawMonitor(p, m);
  if (pointer) {
    p.save();
    p.translate(vm.mouseX + vm.opt.width / 2., vm.opt.height / 2. - vm.mouseY);
    p.setPen(QPen(Qt::white, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::black);
    p.drawPolygon(QPolygonF{{0, 0}, {0, 17}, {4, 13.5}, {7, 20}, {10, 18.5}, {7, 12.5}, {12.5, 12.5}});
    p.restore();
  }
}
QImage StageView::picture(QSize size) {
  QImage out(size, QImage::Format_RGB32);
  out.fill(Qt::white);
  if (vm.order.empty())
    return out;
  QPainter p(&out);
  p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  if (gpu && gpu->isVisible()) {
    filming = true; // without round corners
    auto shot = gpu->grabFramebuffer();
    filming = false;
    gpu->update();
    if (!shot.isNull()) {
      double r = shot.width() / double(qMax(1, gpu->width()));
      shot.setDevicePixelRatio(1);
      p.drawImage(QRectF(out.rect()), shot, QRectF(gpu->area.topLeft() * r, gpu->area.size() * r));
      return out;
    }
  }
  p.scale(size.width() / double(vm.opt.width), size.height() / double(vm.opt.height));
  vm.paint(p, size.width() / double(vm.opt.width));
  drawAbove(p);
  return out;
}
void StageView::paintEvent(QPaintEvent *) {
  if (gpu)
    return;
  QPainter p(this);
  p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  double s = scale();
  auto o = origin();
  QRectF area(o, QSizeF(vm.opt.width, vm.opt.height) * s);
  QPainterPath clip;
  bool round = editing;
  clip.addRoundedRect(area, round ? 7 : 0, round ? 7 : 0);
  p.setClipPath(clip);
  p.fillRect(area, Qt::white);
  if (vm.order.empty())
    return;
  p.save();
  p.translate(o);
  p.scale(s, s);
  vm.setPenScale(vm.opt.hqPen || vm.finePen ? s * devicePixelRatioF() : 1);
  vm.paint(p, s * devicePixelRatioF(), lerp);
  p.restore();
  paintAbove(p, false);
}
void StageView::drawBubble(QPainter &p, Target &t) {
  p.setFont(blockFont(14, 400));
  QFontMetricsF fm(p.font());
  auto text = t.bubble.text;
  auto box = fm.boundingRect(QRectF(0, 0, 170, 4000), Qt::TextWrapAnywhere, text);
  if (fm.horizontalAdvance(text) <= 170)
    box.setWidth(fm.horizontalAdvance(text));
  else
    box = fm.boundingRect(QRectF(0, 0, 170, 4000), Qt::TextWordWrap | Qt::TextWrapAnywhere, text);
  double w = qMax(50., box.width() + 1) + 20, h = box.height() + 20;
  auto b = t.stage() ? QRectF(0, 0, 0, 0) : vm.bounds(t);
  double W = vm.opt.width / 2., H = vm.opt.height / 2.;
  bool left = b.right() + w > W && b.left() - w >= -W;
  double x = left ? b.left() - w : b.right();
  double top = b.bottom() + h + 12; // y up
  x = qBound(-W, x, W - w);
  top = qBound(-H + h + 12, top, H);
  QRectF r(W + x, H - top, w, h);
  QPainterPath path;
  path.addRoundedRect(r, 16, 16);
  double tx = left ? r.right() - 22 : r.left() + 22, dir = left ? 1 : -1;
  if (t.bubble.think) {
    QPainterPath dots;
    dots.addEllipse(QPointF(tx, r.bottom() + 4), 6, 4);
    dots.addEllipse(QPointF(tx + dir * 9, r.bottom() + 9), 3.5, 2.6);
    path = path.united(dots);
  } else {
    QPainterPath tail;
    tail.moveTo(tx - dir * 8, r.bottom() - 2);
    tail.cubicTo(tx - dir * 6, r.bottom() + 7, tx + dir * 4, r.bottom() + 12, tx + dir * 9, r.bottom() + 11);
    tail.cubicTo(tx + dir * 9, r.bottom() + 6, tx + dir * 6, r.bottom() + 4, tx + dir * 6, r.bottom() - 2);
    tail.closeSubpath();
    path = path.united(tail);
  }
  p.setPen(QPen(QColor(0, 0, 0, 38), 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  p.setBrush(Qt::white);
  p.drawPath(path);
  p.setPen(Qt::NoPen);
  p.drawPath(path);
  p.setPen(QColor("#575e75"));
  p.drawText(r.adjusted(10, 10, -8, -8), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap | Qt::TextWrapAnywhere, text);
}
StageView::Box StageView::measure(const Monitor &m) {
  Box b;
  auto op = m.json["opcode"].toString();
  int data = dataKindOf(op);
  b.color = data >= 0 ? findCategory(dataKinds[data].category)->primary : categoryOf(op).primary;
  b.label = vm.monitorLabel(m);
  auto mode = m.mode();
  if (sizable(m)) {
    double w = m.size.width() > 0 ? m.size.width() : 100, h = m.size.height() > 0 ? m.size.height() : 200;
    b.outer = {m.pos, QSizeF(w, h)};
    b.plus = {m.pos.x() + 3, m.pos.y() + h - 21, 18, 18};
    b.grip = {m.pos.x() + w - 18, m.pos.y() + h - 18, 18, 18};
    b.ok = mode == "table" ? vm.monitorTable(m) != nullptr : vm.monitorList(m) != nullptr;
    return b;
  }
  auto v = vm.monitorValue(m, &b.ok);
  if (v.isNum()) {
    double n = v.raw();
    // Readouts keep six decimals, like Scratch.
    b.text = std::isfinite(n) ? formatNumber(std::round(n * 1e6) / 1e6) : formatNumber(n);
  } else
    b.text = v.str();
  if (mode == "large") {
    double w = qMax(48., QFontMetricsF(blockFont(16, 700)).horizontalAdvance(b.text) + 14);
    b.outer = {m.pos, QSizeF(qMin(w, double(vm.opt.width)), 26)};
    b.value = b.outer;
    return b;
  }
  QFontMetricsF fm(blockFont(12, 700));
  double lw = fm.horizontalAdvance(b.label);
  double vw = qMin(qMax(40., fm.horizontalAdvance(b.text) + 10), qMax(40., vm.opt.width - lw - 22));
  bool slider = mode == "slider";
  b.outer = {m.pos, QSizeF(lw + vw + 17, slider ? 40 : 23)};
  b.value = {m.pos.x() + lw + 12, m.pos.y() + 3, vw, 17};
  if (slider)
    b.slider = {m.pos.x() + 8, m.pos.y() + 24, b.outer.width() - 16, 12};
  return b;
}
void StageView::drawMonitor(QPainter &p, Monitor &m) {
  auto b = measure(m);
  if (!b.ok)
    return;
  auto mode = m.mode();
  p.save();
  p.setPen(QPen(mode == "large" ? b.color.darker(110) : QColor("#c4ccd9"), 1));
  p.setBrush(mode == "large" ? b.color : QColor("#e6f0ff"));
  p.drawRoundedRect(b.outer, 4, 4);
  if (mode == "large") {
    p.setFont(blockFont(16, 700));
    p.setPen(Qt::white);
    p.drawText(b.outer.adjusted(4, 0, -4, 0), Qt::AlignCenter | Qt::TextSingleLine,
               QFontMetricsF(p.font()).elidedText(b.text, Qt::ElideRight, b.outer.width() - 6));
  } else if (mode == "table")
    drawTable(p, m, b);
  else if (mode == "list") {
    auto l = vm.monitorList(m);
    auto r = b.outer;
    p.setClipRect(r, Qt::IntersectClip);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawRoundedRect(QRectF(r.left() + .5, r.top() + .5, r.width() - 1, 21), 4, 4);
    p.drawRoundedRect(QRectF(r.left() + .5, r.bottom() - 22, r.width() - 1, 21.500), 4, 4);
    p.setPen(QColor("#575e75"));
    p.setFont(blockFont(12, 700));
    QFontMetricsF fm(p.font());
    p.drawText(QRectF(r.left(), r.top(), r.width(), 22), Qt::AlignCenter, fm.elidedText(b.label, Qt::ElideRight, r.width() - 8));
    int count = int(l->items.size());
    p.drawText(QRectF(r.left(), r.bottom() - 22, r.width(), 22), Qt::AlignCenter, QString(T("length %1")).arg(count));
    if (editing) {
      p.drawText(b.plus, Qt::AlignCenter, "+");
      p.drawText(b.grip, Qt::AlignCenter, "=");
    }
    auto body = r.adjusted(0, 23, 0, -24);
    p.setClipRect(body, Qt::IntersectClip);
    double view = body.height(), total = count * 24. + 2;
    m.scroll = int(qBound(0., double(m.scroll), qMax(0., total - view)));
    if (!count) {
      p.setFont(blockFont(12, 400));
      p.drawText(body, Qt::AlignHCenter | Qt::AlignTop, T("(empty)"));
    }
    double num = QFontMetricsF(blockFont(12, 700)).horizontalAdvance(QString::number(qMax(1, count))) + 12;
    for (int i = m.scroll / 24; i < count; ++i) {
      double y = body.top() + 2 + i * 24 - m.scroll;
      if (y > body.bottom())
        break;
      p.setFont(blockFont(12, 700));
      p.setPen(QColor("#575e75"));
      p.drawText(QRectF(r.left(), y, num, 22), Qt::AlignCenter, QString::number(i + 1));
      QRectF cell(r.left() + num, y, r.width() - num - (total > view ? 12 : 5), 22);
      p.setPen(QPen(b.color.darker(110), 1));
      p.setBrush(b.color);
      p.drawRoundedRect(cell, 4, 4);
      p.setPen(Qt::white);
      p.setFont(blockFont(12, 400));
      p.drawText(cell.adjusted(5, 0, -4, 0), Qt::AlignVCenter | Qt::TextSingleLine,
                 QFontMetricsF(p.font()).elidedText(l->items[i].str().left(500), Qt::ElideRight, cell.width() - 9));
    }
    if (total > view) {
      double len = qMax(12., view * view / total);
      p.setPen(Qt::NoPen);
      p.setBrush(QColor(0, 0, 0, 90));
      p.drawRoundedRect(QRectF(r.right() - 7, body.top() + (view - len) * m.scroll / (total - view), 4, len), 2, 2);
    }
  } else {
    p.setFont(blockFont(12, 700));
    p.setPen(QColor("#575e75"));
    p.drawText(QRectF(b.outer.left() + 7, b.outer.top(), b.value.left() - b.outer.left(), 23), Qt::AlignVCenter, b.label);
    p.setPen(Qt::NoPen);
    p.setBrush(b.color);
    p.drawRoundedRect(b.value, 4, 4);
    p.setPen(Qt::white);
    p.drawText(b.value, Qt::AlignCenter | Qt::TextSingleLine,
               QFontMetricsF(p.font()).elidedText(b.text, Qt::ElideRight, b.value.width() - 4));
    if (mode == "slider") {
      double lo = m.json["sliderMin"].toDouble(0), hi = m.json["sliderMax"].toDouble(100);
      double f = hi > lo ? qBound(0., (vm.monitorValue(m).num() - lo) / (hi - lo), 1.) : 0;
      auto &r = b.slider;
      p.setPen(Qt::NoPen);
      p.setBrush(QColor("#b8c5d9"));
      p.drawRoundedRect(QRectF(r.left(), r.center().y() - 2, r.width(), 4), 2, 2);
      p.setBrush(QColor("#4c97ff"));
      p.drawRoundedRect(QRectF(r.left(), r.center().y() - 2, r.width() * f, 4), 2, 2);
      p.drawEllipse(QPointF(r.left() + r.width() * f, r.center().y()), 6, 6);
    }
  }
  p.restore();
}

void StageView::drawTable(QPainter &p, Monitor &m, const Box &b) {
  auto x = vm.monitorTable(m);
  auto r = b.outer;
  p.setClipRect(r, Qt::IntersectClip);
  p.setPen(Qt::NoPen);
  p.setBrush(Qt::white);
  p.drawRoundedRect(QRectF(r.left() + .5, r.top() + .5, r.width() - 1, 21), 4, 4);
  p.drawRoundedRect(QRectF(r.left() + .5, r.bottom() - 22, r.width() - 1, 21.5), 4, 4);
  p.setPen(QColor("#575e75"));
  p.setFont(blockFont(12, 700));
  QFontMetricsF fm(p.font());
  p.drawText(QRectF(r.left(), r.top(), r.width(), 22), Qt::AlignCenter, fm.elidedText(b.label, Qt::ElideRight, r.width() - 8));
  p.drawText(QRectF(r.left(), r.bottom() - 22, r.width(), 22), Qt::AlignCenter, QString("%1 × %2").arg(x->rows).arg(x->cols));
  if (editing) {
    p.drawText(b.plus, Qt::AlignCenter, "+");
    p.drawText(b.grip, Qt::AlignCenter, "=");
  }
  auto g = grid(m);
  m.scroll = qBound(0, m.scroll, int(qMax(0., x->rows * rowHeight - g.cells.height())));
  m.scrollX = qBound(0, m.scrollX, int(qMax(0., x->cols * g.width - g.cells.width())));
  int row0 = int(m.scroll / rowHeight), col0 = int(m.scrollX / g.width);
  p.save();
  p.setClipRect(QRectF(g.cells.left(), r.top() + 22, g.cells.width(), 16), Qt::IntersectClip);
  for (int c = col0; c < x->cols && g.cells.left() + c * g.width - m.scrollX < g.cells.right(); ++c)
    p.drawText(QRectF(g.cells.left() + c * g.width - m.scrollX, r.top() + 22, g.width, 16), Qt::AlignCenter, QString::number(c + 1));
  p.restore();
  p.setClipRect(QRectF(r.left(), g.cells.top(), r.width(), g.cells.height()), Qt::IntersectClip);
  for (int i = row0; i < x->rows && g.cells.top() + i * rowHeight - m.scroll < g.cells.bottom(); ++i)
    p.drawText(QRectF(r.left(), g.cells.top() + i * rowHeight - m.scroll, g.cells.left() - r.left(), rowHeight), Qt::AlignCenter, QString::number(i + 1));
  p.setClipRect(g.cells, Qt::IntersectClip);
  p.setFont(blockFont(12, 400));
  QFontMetricsF plain(p.font());
  for (int i = row0; i < x->rows && g.cells.top() + i * rowHeight - m.scroll < g.cells.bottom(); ++i)
    for (int c = col0; c < x->cols && g.cells.left() + c * g.width - m.scrollX < g.cells.right(); ++c) {
      QRectF cell(g.cells.left() + c * g.width - m.scrollX + 1, g.cells.top() + i * rowHeight - m.scroll + 1, g.width - 2, rowHeight - 2);
      p.setPen(Qt::NoPen);
      p.setBrush(b.color);
      p.drawRoundedRect(cell, 3, 3);
      p.setPen(Qt::white);
      p.drawText(cell.adjusted(4, 0, -3, 0), Qt::AlignVCenter | Qt::TextSingleLine,
                 plain.elidedText(x->at(i, c).str().left(200), Qt::ElideRight, cell.width() - 7));
    }
}
StageView::Grid StageView::grid(const Monitor &m) {
  auto x = vm.monitorTable(m);
  auto r = measure(m).outer;
  double num = QFontMetricsF(blockFont(12, 700)).horizontalAdvance(QString::number(qMax(1, x->rows))) + 10;
  QRectF cells(r.left() + num, r.top() + 38, r.width() - num - 5, r.height() - 38 - 24);
  return {cells, qMax(54., cells.width() / qMax(1, x->cols))};
}
void StageView::editCell(const QString &id, int row, int column) {
  auto find = [this, id]() -> Monitor * {
    for (auto &o : vm.monitors)
      if (o.id() == id && vm.monitorTable(o))
        return &o;
    return nullptr;
  };
  auto m = find();
  if (!m || row < 0 || column < 0 || row >= vm.monitorTable(*m)->rows || column >= vm.monitorTable(*m)->cols)
    return;
  delete rowEdit;
  auto g = grid(*m);
  auto e = new QLineEdit(vm.monitorTable(*m)->at(row, column).str(), this);
  rowEdit = e;
  QRectF r(g.cells.left() + column * g.width - m->scrollX, g.cells.top() + row * rowHeight - m->scroll, g.width, rowHeight);
  e->setStyleSheet("QLineEdit{background:white;color:#575e75;border-radius:4px;padding:0 4px;min-height:0;border:1px solid #0b7c7c;}");
  e->setGeometry(QRectF(r.topLeft() * scale() + origin(), r.size() * scale()).toAlignedRect());
  e->show();
  e->setFocus();
  e->selectAll();
  connect(e, &QLineEdit::editingFinished, this, [this, e, find, row, column] {
    if (rowEdit != e)
      return;
    rowEdit = nullptr;
    e->deleteLater();
    if (auto m = find())
      if (auto x = vm.monitorTable(*m); row < x->rows && column < x->cols)
        x->at(row, column) = Value::literal(e->text());
    emit monitorEdited();
    redraw();
  });
}

// ---------------------------------------------------------------- input

Monitor *StageView::monitorAt(QPointF p) {
  for (int i = int(vm.monitors.size()) - 1; i >= 0; --i) {
    auto &m = vm.monitors[i];
    if (!m.visible)
      continue;
    auto b = measure(m);
    if (b.ok && b.outer.contains(p))
      return &m;
  }
  return nullptr;
}
void StageView::slide(Monitor &m, double x) {
  auto b = measure(m);
  auto v = vm.monitorVar(m);
  if (!v || b.slider.width() <= 0)
    return;
  double lo = m.json["sliderMin"].toDouble(0), hi = m.json["sliderMax"].toDouble(100);
  double n = lo + qBound(0., (x - b.slider.left()) / b.slider.width(), 1.) * (hi - lo);
  v->value = Value(m.json["isDiscrete"].toBool(true) ? std::round(n) : std::round(n * 100) / 100);
  redraw();
}
void StageView::editRow(Monitor &m, int row) {
  auto l = vm.monitorList(m);
  if (!l || row < 0 || row >= int(l->items.size()))
    return;
  delete rowEdit;
  auto b = measure(m);
  auto e = new QLineEdit(l->items[row].str(), this);
  rowEdit = e;
  double y = b.outer.top() + 25 + row * 24 - m.scroll;
  QRectF r(QPointF(b.outer.left() + 22, y) * scale() + origin(), QSizeF(b.outer.width() - 28, 22) * scale());
  e->setStyleSheet("QLineEdit{background:white;color:#575e75;border-radius:4px;padding:0 4px;min-height:0;border:1px solid #e64d00;}");
  e->setGeometry(r.toAlignedRect());
  e->show();
  e->setFocus();
  e->selectAll();
  auto id = m.id();
  auto find = [this, id]() -> List * {
    for (auto &o : vm.monitors)
      if (o.id() == id)
        return vm.monitorList(o);
    return nullptr;
  };
  connect(e, &QLineEdit::editingFinished, this, [this, e, find, row] {
    if (rowEdit != e)
      return;
    rowEdit = nullptr;
    e->deleteLater();
    if (auto l = find(); l && row < int(l->items.size()))
      l->items[row] = Value::literal(e->text());
    redraw();
  });
}
void StageView::mousePressEvent(QMouseEvent *e) {
  setFocus();
  auto p = toStage(e->position());
  pressAt = p;
  moved = false;
  int button = e->button() == Qt::LeftButton ? 1 : e->button() == Qt::RightButton ? 2 : 4;
  if (e->button() == Qt::LeftButton)
    if (auto m = monitorAt(p)) {
      auto b = measure(*m);
      if (m->mode() == "slider" && b.slider.adjusted(-6, -3, 6, 5).contains(p)) {
        sliding = true;
        dragMonitor = m->id();
        slide(*m, p.x());
        return;
      }
      if (editing) {
        dragMonitor = m->id();
        sizing = b.grip.contains(p);
        grab = sizing ? p - b.outer.bottomRight() : p - m->pos;
        return;
      }
      return;
    }
  double x = p.x() - vm.opt.width / 2., y = vm.opt.height / 2. - p.y();
  vm.mouse(x, y, true, button);
  if (e->button() != Qt::LeftButton)
    return;
  auto t = vm.pick(x, y);
  if (t && (t->draggable || (editing && canDrag))) {
    dragging = t;
    grab = {t->x - x, t->y - y};
  } else
    vm.click(x, y);
}
void StageView::mouseMoveEvent(QMouseEvent *e) {
  auto p = toStage(e->position());
  if (!dragMonitor.isEmpty()) {
    for (auto &m : vm.monitors)
      if (m.id() == dragMonitor) {
        if (sliding)
          slide(m, p.x());
        else if (sizing) {
          moved = true;
          m.size = {qBound(100., p.x() - grab.x() - m.pos.x(), qMax(100., vm.opt.width - m.pos.x())),
                    qBound(70., p.y() - grab.y() - m.pos.y(), qMax(70., vm.opt.height - m.pos.y()))};
        } else {
          moved = true;
          auto size = measure(m).outer.size();
          m.pos = {qBound(0., p.x() - grab.x(), qMax(0., vm.opt.width - size.width())),
                   qBound(0., p.y() - grab.y(), qMax(0., vm.opt.height - size.height()))};
        }
      }
    redraw();
    return;
  }
  double x = p.x() - vm.opt.width / 2., y = vm.opt.height / 2. - p.y();
  pointer = false;
  vm.mouse(x, y, e->buttons() != Qt::NoButton);
  if (dragging) {
    if (!moved && QLineF(p, pressAt).length() < 3)
      return;
    // The sprite may have been a clone that was deleted meanwhile.
    for (auto &t : vm.order)
      if (t.get() == dragging) {
        if (!moved)
          vm.goLayer(dragging, int(vm.order.size()));
        moved = true;
        vm.moveTo(*dragging, std::round(x + grab.x()), std::round(y + grab.y()), true);
        redraw();
        return;
      }
    dragging = nullptr;
  }
}
void StageView::mouseReleaseEvent(QMouseEvent *e) {
  if (!dragMonitor.isEmpty()) {
    if (!moved && !sliding && !sizing)
      for (auto &m : vm.monitors)
        if (m.id() == dragMonitor && m.mode() == "table") {
          auto x = vm.monitorTable(m);
          auto b = measure(m);
          auto g = grid(m);
          if (b.plus.contains(pressAt) && (x->rows + 1) * qMax(1, x->cols) <= Table::limit) {
            x->resize(x->rows + 1, qMax(1, x->cols));
            m.scroll = int(qMax(0., x->rows * rowHeight - g.cells.height()));
            editCell(dragMonitor, x->rows - 1, 0);
          } else if (g.cells.contains(pressAt))
            editCell(dragMonitor, int((pressAt.y() - g.cells.top() + m.scroll) / rowHeight), int((pressAt.x() - g.cells.left() + m.scrollX) / g.width));
          break;
        }
    if (!moved && !sliding && !sizing)
      for (auto &m : vm.monitors)
        if (m.id() == dragMonitor && m.mode() == "list") {
          auto b = measure(m);
          auto l = vm.monitorList(m);
          if (b.plus.contains(pressAt)) {
            l->items.push_back(Value(QString()));
            m.scroll = INT_MAX / 2;
            m.scroll = int(qMax(0., double(l->items.size()) * 24 + 2 - (b.outer.height() - 47)));
            editRow(m, int(l->items.size()) - 1);
          } else if (pressAt.y() > b.outer.top() + 23 && pressAt.y() < b.outer.bottom() - 24)
            editRow(m, int((pressAt.y() - b.outer.top() - 25 + m.scroll) / 24));
          break;
        }
    dragMonitor.clear();
    sliding = sizing = false;
    emit monitorEdited();
    return;
  }
  int button = e->button() == Qt::LeftButton ? 1 : e->button() == Qt::RightButton ? 2 : 4;
  auto p = toStage(e->position());
  double x = p.x() - vm.opt.width / 2., y = vm.opt.height / 2. - p.y();
  vm.mouse(x, y, false, button);
  if (dragging && e->button() == Qt::LeftButton) {
    int uid = 0;
    for (auto &t : vm.order)
      if (t.get() == dragging)
        uid = t->sprite->uid;
    dragging = nullptr;
    if (moved && uid)
      emit targetMoved(uid);
    else
      vm.click(x, y);
  }
}
void StageView::mouseDoubleClickEvent(QMouseEvent *e) {
  auto p = toStage(e->position());
  if (editing && !monitorAt(p))
    if (auto t = vm.pick(p.x() - vm.opt.width / 2., vm.opt.height / 2. - p.y())) {
      emit targetClicked(t->sprite->uid);
      return;
    }
  mousePressEvent(e);
}
void StageView::wheelEvent(QWheelEvent *e) {
  if (auto m = monitorAt(toStage(e->position())); m && sizable(*m)) {
    auto by = (wheelPixels(e) * .6 / scale()).toPoint();
    if (e->modifiers() & Qt::ShiftModifier && !by.x())
      by = by.transposed();
    m->scroll = qMax(0, m->scroll - by.y());
    m->scrollX = qMax(0, m->scrollX - by.x());
    redraw();
    return;
  }
  // Scrolling presses the arrow keys, as in Scratch.
  auto key = e->angleDelta().y() > 0 ? "up arrow" : "down arrow";
  vm.startHats("event_whenkeypressed", key, nullptr, false);
  vm.startHats("event_whenkeypressed", "any", nullptr, false);
}
void StageView::contextMenuEvent(QContextMenuEvent *e) {
  auto m = editing ? monitorAt(toStage(e->pos())) : nullptr;
  if (!m)
    return;
  auto id = m->id();
  auto mode = m->mode();
  QMenu menu(this);
  bool var = vm.monitorVar(*m), table = vm.monitorTable(*m), list = table || vm.monitorList(*m);
  auto add = [&](const QString &label, const QString &what) {
    auto a = menu.addAction(label);
    a->setData(what);
    if (what == mode) {
      a->setCheckable(true);
      a->setChecked(true);
    }
  };
  if (!list) {
    add(T("Normal readout"), "default");
    add(T("Large readout"), "large");
    if (var) {
      add(T("Slider"), "slider");
      if (mode == "slider")
        add(T("Change slider range"), "range");
    }
  } else {
    add(T("Import"), "import");
    add(T("Export"), "export");
  }
  menu.addSeparator();
  add(T("Hide"), "hide");
  auto a = menu.exec(e->globalPos());
  if (!a)
    return;
  auto what = a->data().toString();
  m = nullptr;
  for (auto &o : vm.monitors)
    if (o.id() == id)
      m = &o;
  if (!m)
    return;
  if (what == "hide")
    m->visible = false;
  else if (what == "range") {
    Modal d(window(), T("Change slider range"), {320, 0});
    auto lo = new QLineEdit(QString::number(m->json["sliderMin"].toDouble()));
    auto hi = new QLineEdit(QString::number(m->json["sliderMax"].toDouble(100)));
    d.body->addWidget(new QLabel(T("Minimum value")));
    d.body->addWidget(lo);
    d.body->addWidget(new QLabel(T("Maximum value")));
    d.body->addWidget(hi);
    d.buttons();
    if (d.exec()) {
      double x = lo->text().toDouble(), y = hi->text().toDouble();
      m->json["sliderMin"] = qMin(x, y);
      m->json["sliderMax"] = qMax(x, y);
      m->json["isDiscrete"] = !lo->text().contains('.') && !hi->text().contains('.');
    }
  } else if (table && what == "import")
    importTable(window(), *vm.monitorTable(*m));
  else if (table && what == "export")
    exportTable(window(), *vm.monitorTable(*m));
  else if (what == "import") {
    auto file = QFileDialog::getOpenFileName(window(), T("Import list"), {}, T("Text files (*.txt *.csv *.tsv);;All files (*)"));
    QFile f(file);
    if (!file.isEmpty() && f.open(QIODevice::ReadOnly | QIODevice::Text)) {
      auto l = vm.monitorList(*m);
      l->items.clear();
      auto text = QString::fromUtf8(f.readAll());
      if (text.endsWith('\n'))
        text.chop(1);
      for (auto &line : text.split('\n'))
        l->items.push_back(Value::literal(line));
    }
  } else if (what == "export") {
    auto file = QFileDialog::getSaveFileName(window(), T("Export list"), vm.monitorLabel(*m) + ".txt", T("Text files (*.txt)"));
    QSaveFile f(file);
    if (!file.isEmpty() && f.open(QIODevice::WriteOnly)) {
      QStringList lines;
      for (auto &v : vm.monitorList(*m)->items)
        lines << v.str();
      f.write(lines.join('\n').toUtf8());
      f.commit();
    }
  } else
    m->json["mode"] = what;
  emit monitorEdited();
  redraw();
}
