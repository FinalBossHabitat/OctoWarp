#include "paint.h"
#include "addons.h"
#include "vectortools.h"
#include <QBuffer>
#include <cmath>

QVector<VecItem> PaintCanvas::clipItems;
QImage PaintCanvas::clipImage;

// ---------------------------------------------------------------- editor

QToolButton *PaintEditor::action(QBoxLayout *to, const QString &icon,
                                 const QString &label, std::function<void()> fn,
                                 bool vector) {
  auto b = new QToolButton;
  b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
  b->setText(label);
  b->setIconSize({22, 22});
  b->setFocusPolicy(Qt::NoFocus);
  b->setAccessibleName(label);
  connect(b, &QToolButton::clicked, this, fn);
  icons[b] = icon;
  if (vector)
    vectorOnly << b;
  to->addWidget(b);
  return b;
}
PaintEditor::PaintEditor(QWidget *parent) : QWidget(parent) {
  auto outer = new QVBoxLayout(this);
  outer->setContentsMargins(12, 10, 10, 10);
  empty = new QLabel(T("Add a costume to start drawing."));
  empty->setObjectName("hint");
  empty->setAlignment(Qt::AlignCenter);
  outer->addWidget(empty, 1);
  content = new QWidget;
  outer->addWidget(content, 1);
  canvas = new PaintCanvas(this);
  picker = new ColorPicker(this);
  picker->sampler = [this](QPoint g) {
    auto p = canvas->mapFromGlobal(g);
    if (canvas->rect().contains(p))
      return QColor(canvas->grab(QRect(p, QSize(1, 1))).toImage().pixel(0, 0));
    return sampler && addonOn("pick-colors-from-stage") ? sampler(g) : QColor();
  };
  auto l = new QVBoxLayout(content);
  l->setContentsMargins(0, 0, 0, 0);
  l->setSpacing(8);
  auto head = [](const QString &s) {
    auto h = new QLabel(s);
    h->setObjectName("head");
    h->setProperty("wideOnly", true);
    return h;
  };
  auto divider = [](QBoxLayout *to) {
    auto f = new QFrame;
    f->setFixedSize(1, 42);
    f->setProperty("wideOnly", true);
    f->setStyleSheet("background:rgba(128,128,128,0.35);");
    to->addSpacing(4);
    to->addWidget(f);
    to->addSpacing(4);
  };
  auto one = new QHBoxLayout;
  one->setSpacing(4);
  l->addLayout(one);
  one->addWidget(head(T("Costume")));
  name = new QLineEdit;
  name->setMinimumWidth(60);
  name->setMaximumWidth(128);
  name->setAccessibleName(T("Costume name"));
  connect(name, &QLineEdit::editingFinished, this, [this] { emit renamed(name->text()); });
  one->addWidget(name);
  one->addSpacing(8);
  action(one, "undo", T("Undo"), [this] { canvas->finish(); emit undoRequested(); });
  action(one, "redo", T("Redo"), [this] { emit redoRequested(); });
  divider(one);
  action(one, "group", T("Group"), [this] { canvas->group(); }, true);
  action(one, "ungroup", T("Ungroup"), [this] { canvas->ungroup(); }, true);
  divider(one);
  action(one, "forward", T("Forward"), [this] { canvas->reorder(1); }, true);
  action(one, "backward", T("Backward"), [this] { canvas->reorder(-1); }, true);
  action(one, "front", T("Front"), [this] { canvas->reorder(2); }, true);
  action(one, "back", T("Back"), [this] { canvas->reorder(-2); }, true);
  one->addStretch();
  auto two = new QHBoxLayout;
  two->setSpacing(4);
  l->addLayout(two);
  auto swatch = [&](const QString &label) {
    auto b = new QPushButton;
    b->setFixedSize(46, 32);
    b->setAccessibleName(label);
    b->setToolTip(label);
    b->setFocusPolicy(Qt::NoFocus);
    return b;
  };
  two->addWidget(head(T("Fill")));
  fillButton = swatch(T("Fill"));
  two->addWidget(fillButton);
  strokeBox = new QWidget;
  auto sb = new QHBoxLayout(strokeBox);
  sb->setContentsMargins(8, 0, 0, 0);
  sb->addWidget(head(T("Outline")));
  strokeButton = swatch(T("Outline"));
  sb->addWidget(strokeButton);
  two->addWidget(strokeBox);
  width = new QSpinBox;
  width->setRange(0, 100);
  width->setValue(4);
  width->setFixedWidth(64);
  width->setButtonSymbols(QAbstractSpinBox::NoButtons);
  width->setAccessibleName(T("Line width"));
  width->setToolTip(T("Line width"));
  two->addWidget(width);
  connect(fillButton, &QPushButton::clicked, this, [this] { pickColor(false); });
  connect(strokeButton, &QPushButton::clicked, this, [this] { pickColor(true); });
  connect(width, &QSpinBox::valueChanged, this, [this] {
    if (canvas->tool == "select" || canvas->tool == "reshape")
      canvas->applyStroke();
  });
  divider(two);
  action(two, "copy", T("Copy"), [this] { canvas->copy(); });
  action(two, "paste", T("Paste"), [this] { canvas->paste(); });
  divider(two);
  action(two, "trash", T("Delete"), [this] { canvas->removeSelected(); });
  divider(two);
  action(two, "fliph", T("Flip Horizontal"), [this] { canvas->flip(true); });
  action(two, "flipv", T("Flip Vertical"), [this] { canvas->flip(false); });
  two->addStretch();
  auto main = new QHBoxLayout;
  main->setSpacing(12);
  l->addLayout(main, 1);
  auto grid = new QGridLayout;
  grid->setSpacing(10);
  int n = 0;
  auto exclusive = new QButtonGroup(this);
  for (auto [key, label] : {std::pair{"select", T("Select")}, {"reshape", T("Reshape")}, {"brush", T("Brush")},
                            {"eraser", T("Eraser")}, {"fill", T("Fill")}, {"text", T("Text")}, {"line", T("Line")},
                            {"circle", T("Circle")}, {"rect", T("Rectangle")}}) {
    auto b = new QToolButton;
    b->setCheckable(true);
    b->setFixedSize(40, 40);
    b->setIconSize({24, 24});
    b->setToolTip(label);
    b->setAccessibleName(label);
    b->setFocusPolicy(Qt::NoFocus);
    connect(b, &QToolButton::clicked, this, [this, k = QString(key)] { setTool(k); });
    exclusive->addButton(b);
    tools[key] = b;
    icons[b] = key;
    grid->addWidget(b, n / 2, n % 2);
    ++n;
  }
  grid->setRowStretch(9, 1);
  main->addLayout(grid);
  auto right = new QVBoxLayout;
  main->addLayout(right, 1);
  right->addWidget(canvas, 1);
  auto foot = new QHBoxLayout;
  right->addLayout(foot);
  foot->setSpacing(4);
  convertButton = new QPushButton;
  convertButton->setObjectName("primary");
  connect(convertButton, &QPushButton::clicked, this, [this] {
    canvas->convert();
    refresh();
  });
  foot->addWidget(convertButton);
  if (addonOn("vector-tools")) {
    auto b = new QToolButton;
    b->setText(T("Vector tools"));
    b->setToolTip(T("Vector tools"));
    b->setObjectName("toolMenu");
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    b->setPopupMode(QToolButton::InstantPopup);
    b->setIconSize({20, 20});
    b->setFocusPolicy(Qt::NoFocus);
    icons[b] = "vector";
    buildVectorMenu(b);
    foot->addWidget(b);
  }
  foot->addStretch();
  auto toggle = [&](const char *addon, const char *setting, const QString &art, const QString &label) -> QToolButton * {
    if (!addonOn(addon))
      return nullptr;
    auto b = new QToolButton;
    b->setCheckable(true);
    b->setChecked(addonValue(addon, setting).toBool());
    b->setFixedSize(32, 32);
    b->setIconSize({20, 20});
    b->setToolTip(label);
    b->setAccessibleName(label);
    b->setFocusPolicy(Qt::NoFocus);
    icons[b] = art;
    connect(b, &QToolButton::toggled, this, [this] {
      canvas->loadGhosts();
      restyle();
    });
    foot->addWidget(b);
    return b;
  };
  snap = toggle("paint-snap", "enable-default", "snap", T("Snapping"));
  onion = toggle("onion-skinning", "default", "onion", T("Onion skinning"));
  for (auto [key, label, f] : {std::tuple{"zoomout", "Zoom out", 1 / 1.5}, {"equal", "Reset zoom", 0.}, {"zoomin", "Zoom in", 1.5}}) {
    auto b = new QToolButton;
    b->setFixedSize(32, 32);
    b->setIconSize({20, 20});
    b->setToolTip(T(label));
    b->setAccessibleName(T(label));
    b->setFocusPolicy(Qt::NoFocus);
    icons[b] = key;
    connect(b, &QToolButton::clicked, this, [this, f = f] { f > 0 ? canvas->zoomBy(f) : canvas->resetView(); });
    foot->addWidget(b);
  }
  setTool("select");
  clearCostume();
}
void PaintEditor::resizeEvent(QResizeEvent *e) { compactTools(this, e->size().width() < 650);
  bool narrow = e->size().width() < 520;
  convertButton->setProperty("narrow", narrow);
  width->setFixedWidth(narrow ? 44 : 64);
  if (auto b = findChild<QToolButton *>("toolMenu"))
    b->setToolButtonStyle(narrow ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon),
        b->setStyleSheet(narrow ? "padding:4px;" : "");
  refresh();
}
void PaintEditor::buildVectorMenu(QToolButton *button) {
  auto menu = new QMenu(button);
  button->setMenu(menu);
  connect(menu, &QMenu::aboutToShow, this, [this, menu] {
    menu->clear();
    auto add = [this](QMenu *m, const QString &label, const QString &what, bool on = true) {
      auto a = m->addAction(label, this, [this, what] { toolAction(what); });
      a->setEnabled(on);
      return a;
    };
    bool v = canvas->vector;
    add(menu, T("Optimize costumes") + "...", "optimize");
    add(menu, T("Resize costumes") + "...", "resize");
    add(menu, T("Adjust colors") + "...", "recolor");
    add(menu, T("Change font") + "...", "font");
    menu->addSeparator();
    add(menu, T("Line widths") + "...", "widths", v);
    add(menu, T("Turn lines into shapes"), "outline", v);
    add(menu, T("Turn text into shapes"), "textshape", v);
    menu->addSeparator();
    auto brushes = menu->addMenu(T("Brush shape"));
    brushes->setEnabled(v);
    for (auto [key, label] : {std::pair{"round", "Round brush"}, {"ribbon", "Ribbon"}, {"circle", "Circles"}, {"square", "Squares"}, {"star", "Stars"}, {"heart", "Hearts"}}) {
      auto a = add(brushes, T(label), QString("brush:") + key);
      a->setCheckable(true);
      a->setChecked(brush == key);
    }
    auto square = add(menu, T("Square eraser"), "eraser");
    square->setCheckable(true);
    square->setChecked(squareEraser);
    auto colors = menu->addMenu(T("Canvas color"));
    auto now = settings.value("canvas").toString();
    for (auto [key, label] : {std::pair{"", "Same as the theme"}, {"#ffffff", "White"}}) {
      auto a = add(colors, T(label), QString("canvas:") + key);
      a->setCheckable(true);
      a->setChecked(now == key);
    }
    add(colors, T("Choose a color..."), "canvas:?");
  });
}
void PaintEditor::toolAction(const QString &what) {
  canvas->finish();
  if (what == "widths")
    canvas->taper();
  else if (what == "outline" || what == "textshape")
    canvas->outline(what == "textshape");
  else if (what.startsWith("brush:")) {
    brush = what.mid(6);
    setTool("brush");
  } else if (what == "eraser") {
    squareEraser = !squareEraser;
    setTool("eraser");
  } else if (what.startsWith("canvas:")) {
    auto c = what.mid(7);
    if (c == "?") {
      auto chosen = QColorDialog::getColor(QColor(settings.value("canvas", "#ffffff").toString()), this, T("Canvas color"));
      if (!chosen.isValid())
        return;
      c = chosen.name();
    }
    settings.setValue("canvas", c);
    canvas->update();
  } else
    emit toolWanted(what);
}
void PaintEditor::restyle() {
  for (auto it = icons.begin(); it != icons.end(); ++it) {
    bool tool = it.key()->isCheckable() && it.key() != onion && it.key() != snap;
    if (it.key() == onion || it.key() == snap) {
      it.key()->setIcon(icon(it.value(), it.key()->isChecked() ? QColor(Qt::white) : QColor("#99aacc")));
      continue;
    }
    it.key()->setIcon(icon(it.value(), tool ? (it.key()->isChecked() ? QColor(Qt::white) : QColor("#99aacc"))
                                            : theme().accent));
  }
  auto paint = [](QPushButton *b, QColor c, bool none) {
    QPixmap pm(72, 54);
    pm.fill(none ? QColor(Qt::white) : c);
    if (none) {
      QPainter p(&pm);
      p.setRenderHint(QPainter::Antialiasing);
      p.setPen(QPen(QColor("#ff3355"), 6));
      p.drawLine(4, 50, 68, 4);
    }
    b->setIcon(pm);
    b->setIconSize({36, 26});
  };
  paint(fillButton, fill, fill.alpha() == 0);
  paint(strokeButton, stroke, !hasStroke);
}
void PaintEditor::setTool(const QString &t) {
  canvas->setTool(t);
  tools[t]->setChecked(true);
  restyle();
}
void PaintEditor::refresh() {
  bool v = canvas->vector;
  for (auto b : vectorOnly)
    b->setVisible(v);
  tools["reshape"]->setVisible(v);
  auto label = v ? T("Convert to Bitmap") : T("Convert to Vector");
  convertButton->setText(convertButton->property("narrow").toBool() ? QString() : label);
  convertButton->setToolTip(label);
  convertButton->setAccessibleName(label);
  convertButton->setIcon(icon(v ? "bitmap" : "vector", Qt::white));
  if (!v && canvas->tool == "reshape")
    setTool("select");
  restyle();
}
void PaintEditor::pickColor(bool outline) {
  picker->disconnect(this);
  connect(picker, &ColorPicker::picked, this, [this, outline](QColor c) {
    if (outline) {
      hasStroke = c.alpha() > 0;
      if (hasStroke) {
        stroke = c;
        if (!width->value())
          width->setValue(4);
      }
      canvas->applyStroke();
    } else {
      fill = c;
      canvas->applyFill();
    }
    restyle();
  });
  auto b = outline ? strokeButton : fillButton;
  picker->open(outline ? stroke : fill, b->mapToGlobal(QPoint(0, b->height() + 6)), true);
}
void PaintEditor::setCostume(const QString &n, const QByteArray &data, bool vector,
                             QPointF center, double resolution, bool fit) {
  empty->hide();
  content->show();
  name->setText(n);
  canvas->load(data, vector, center, resolution);
  canvas->loadGhosts();
  if (fit)
    canvas->fitView();
  refresh();
}
void PaintEditor::clearCostume() {
  content->hide();
  empty->show();
}

// ---------------------------------------------------------------- canvas

PaintCanvas::PaintCanvas(PaintEditor *e) : QWidget(e), ui(e) {
  setMouseTracking(true);
  setFocusPolicy(Qt::StrongFocus);
  setMinimumSize(200, 150);
}
double PaintCanvas::scale() const {
  return zoom * qMin(width() / 500., height() / 380.);
}
QTransform PaintCanvas::view() const {
  double s = scale();
  return QTransform(s, 0, 0, s, width() / 2. + pan.x(), height() / 2. + pan.y());
}
QPointF PaintCanvas::toDoc(QPointF p) const { return view().inverted().map(p); }
void PaintCanvas::load(const QByteArray &data, bool vec, QPointF center, double resolution) {
  finishEntry = nullptr;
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
    image = QImage(960, 720, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    auto src = QImage::fromData(data);
    QPainter p(&image);
    p.setRenderHint(QPainter::SmoothPixmapTransform, resolution != res);
    double f = res / qMax(1., resolution);
    p.translate(480 - center.x() * f, 360 - center.y() * f);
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
  QRect box = r < 0 ? QRect(479, 359, 2, 2) : QRect(QPoint(l, t), QPoint(r, b));
  QByteArray data;
  QBuffer out(&data);
  out.open(QIODevice::WriteOnly);
  image.copy(box).save(&out, "PNG");
  emit ui->edited(data, "png", QPointF(480 - box.left(), 360 - box.top()), 2);
}
void PaintCanvas::setTool(const QString &t) {
  finish();
  tool = t;
  if (t != "select" && t != "reshape")
    selected.clear();
  setCursor(t == "select" || t == "reshape" ? Qt::ArrowCursor : t == "text" ? Qt::IBeamCursor : Qt::CrossCursor);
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
QPen PaintCanvas::strokePen() const {
  if (!ui->hasStroke || !ui->width->value())
    return Qt::NoPen;
  return QPen(ui->stroke, ui->width->value(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
}
int PaintCanvas::hit(QPointF p) const {
  double slack = 3 / scale();
  for (int i = int(doc.items.size()) - 1; i >= 0; --i) {
    auto o = doc.items[i].outline();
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
void PaintCanvas::paintEvent(QPaintEvent *) {
  if (fitting) {
    fitting = false;
    QRectF box = doc.bounds();
    if (!vector) {
      auto in = QImage(image).createAlphaMask();
      auto r = QRegion(QBitmap::fromImage(in)).boundingRect();
      box = QRectF((QPointF(r.topLeft()) - QPointF(480, 360)) / res, QSizeF(r.size()) / res);
    }
    zoom = 1;
    pan = {};
    if (!box.isEmpty()) {
      zoom = qBound(1., .75 * qMin(width() / box.width(), height() / box.height()) / scale(), 6.);
      if (zoom > 1)
        pan = -box.center() * scale();
    }
  }
  QPainter p(this);
  p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  QPainterPath clip;
  clip.addRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 5, 5);
  p.setClipPath(clip);
  // The page follows the theme unless a colour was chosen for it.
  QColor page(ui->settings.value("canvas").toString()), cellA = theme().dark ? QColor("#262626") : QColor("#ffffff"),
      cellB = theme().dark ? QColor("#1c1c1c") : QColor("#e9eef7");
  if (page.isValid())
    cellA = cellB = page;
  p.fillRect(rect(), theme().dark ? QColor("#181818") : QColor("#d9e3f2"));
  auto v = view();
  auto stage = v.mapRect(QRectF(-240, -180, 480, 360));
  double cell = 8 * scale();
  while (cell < 6)
    cell *= 2;
  auto visible = stage.intersected(QRectF(rect()));
  p.fillRect(stage, cellA);
  p.setRenderHint(QPainter::Antialiasing, false);
  for (int iy = int((visible.top() - stage.top()) / cell); stage.top() + iy * cell < visible.bottom(); ++iy)
    for (int ix = int((visible.left() - stage.left()) / cell); stage.left() + ix * cell < visible.right(); ++ix)
      if ((ix + iy) & 1)
        p.fillRect(QRectF(stage.left() + ix * cell, stage.top() + iy * cell, cell, cell).intersected(stage), cellB);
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
  if (vector)
    doc.paint(p);
  else {
    p.drawImage(QRectF(-240, -180, 480, 360), image);
    if (!floating.isNull())
      p.drawImage(QRectF(floatPos, QSizeF(floating.size()) / res), floating);
  }
  if (above)
    spirits();
  if (mode == Draw && tool != "eraser" && vector) {
    VecItem i;
    if (tool == "brush" && ui->brush != "round") {
      p.setPen(Qt::NoPen);
      p.setBrush(ui->fill);
      p.drawPath(brushPath());
    } else if (tool == "brush") {
      p.setPen(QPen(ui->fill, qMax(1, ui->width->value()), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      p.drawPolyline(trail.constData(), int(trail.size()));
    } else {
      p.setPen(tool == "line" ? QPen(ui->hasStroke ? ui->stroke : ui->fill, qMax(1, ui->width->value()), Qt::SolidLine, Qt::RoundCap)
                              : strokePen());
      p.setBrush(tool == "line" ? QBrush(Qt::NoBrush) : QBrush(ui->fill));
      p.drawPath(shape(start, last, shift));
    }
  }
  if (mode == Draw && tool == "eraser" && vector) {
    p.fillPath(rubPath(), QColor(255, 120, 140, 110));
  }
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
  QColor blue("#4c97ff");
  if (tool == "reshape")
    for (int i : selected) {
      if (doc.items[i].kind != VecItem::Path)
        continue;
      auto path = v.map(doc.items[i].path);
      p.setPen(QPen(blue, 1.4));
      p.setBrush(Qt::NoBrush);
      p.drawPath(path);
      for (int k = 0; k < path.elementCount(); ++k) {
        auto e = path.elementAt(k);
        bool control = e.type == QPainterPath::CurveToElement ||
                       (e.type == QPainterPath::CurveToDataElement && k + 1 < path.elementCount() &&
                        path.elementAt(k - 1).type == QPainterPath::CurveToElement);
        p.setBrush(control ? QColor(blue.red(), blue.green(), blue.blue(), 110) : k == node ? blue : QColor(Qt::white));
        p.drawEllipse(QPointF(e), control ? 3 : 5, control ? 3 : 5);
      }
    }
  else if (auto box = selectionBox(); !box.isEmpty() && tool == "select") {
    p.setPen(QPen(blue, 1.4));
    p.setBrush(Qt::NoBrush);
    p.drawRect(v.mapRect(box).adjusted(-4, -4, 4, 4));
    auto h = handles(box);
    if (vector)
      p.drawLine(h[5], h[8]);
    p.setBrush(Qt::white);
    for (int i = 0; i < (vector ? 9 : 0); ++i)
      p.drawEllipse(h[i], 4.5, 4.5);
  }
  if (mode == Marquee) {
    p.setPen(QPen(blue, 1, Qt::DashLine));
    p.setBrush(QColor(76, 151, 255, 30));
    p.drawRect(v.mapRect(QRectF(start, last).normalized()));
  }
  p.setClipping(false);
  p.setPen(theme().border);
  p.setBrush(Qt::NoBrush);
  p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 5, 5);
}
QPainterPath PaintCanvas::brushPath() const {
  double w = qMax(1, ui->width->value());
  return ui->brush == "ribbon" ? flatNib(trail, w) : stamps(trail, w, ui->brush);
}
QPainterPath PaintCanvas::rubPath() const {
  double w = qMax(4, ui->width->value() * 3);
  if (ui->squareEraser)
    return squareSweep(trail, w);
  QPainterPath line;
  line.moveTo(trail.first());
  for (auto &q : trail)
    line.lineTo(q + QPointF(.001, 0));
  QPainterPathStroker s;
  s.setWidth(w);
  s.setCapStyle(Qt::RoundCap);
  s.setJoinStyle(Qt::RoundJoin);
  auto rub = s.createStroke(line);
  rub.setFillRule(Qt::WindingFill);
  return rub;
}
// Moves a drag so that the selection lines up with the page or other shapes.
QPointF PaintCanvas::snapped(QPointF d) {
  auto on = [](const char *s) { return addonValue("paint-snap", s).toBool(); };
  QRectF box;
  for (int i : selected)
    box |= before.items[i].bounds();
  box.translate(d);
  QVector<QPair<double, QLineF>> xs, ys; // where, and the guide to show
  auto addX = [&](double x, double top, double bottom) { xs << qMakePair(x, QLineF(x, top, x, bottom)); };
  auto addY = [&](double y, double left, double right) { ys << qMakePair(y, QLineF(left, y, right, y)); };
  if (on("pageCenter") || on("pageAxes")) {
    addX(0, -180, 180);
    addY(0, -240, 240);
  }
  if (on("pageEdges"))
    for (int s : {-1, 1}) {
      addX(s * 240, -180, 180);
      addY(s * 180, -240, 240);
    }
  for (int i = 0; i < before.items.size(); ++i) {
    if (selected.contains(i))
      continue;
    auto o = before.items[i].bounds();
    if (on("objectEdges")) {
      for (double x : {o.left(), o.right()})
        addX(x, qMin(o.top(), box.top()), qMax(o.bottom(), box.bottom()));
      for (double y : {o.top(), o.bottom()})
        addY(y, qMin(o.left(), box.left()), qMax(o.right(), box.right()));
    }
    if (on("objectCenters")) {
      addX(o.center().x(), qMin(o.top(), box.top()), qMax(o.bottom(), box.bottom()));
      addY(o.center().y(), qMin(o.left(), box.left()), qMax(o.right(), box.right()));
    }
  }
  double reach = qMax(1., addonValue("paint-snap", "threshold").toDouble(6)) / scale();
  auto settle = [&](const QVector<QPair<double, QLineF>> &to, std::initializer_list<double> from) {
    double best = reach, move = 0;
    const QLineF *guide = nullptr;
    for (auto &t : to)
      for (double f : from)
        if (double gap = std::fabs(t.first - f); gap < best) {
          best = gap;
          move = t.first - f;
          guide = &t.second;
        }
    if (guide)
      guides << *guide;
    return move;
  };
  auto c = box.center();
  bool middle = on("boxCenter");
  double mx = settle(xs, {box.left(), box.right(), middle ? c.x() : box.left()});
  double my = settle(ys, {box.top(), box.bottom(), middle ? c.y() : box.top()});
  return d + QPointF(mx, my);
}
void PaintCanvas::loadGhosts() {
  ghosts = ui->onion && ui->onion->isChecked() && ui->ghosts ? ui->ghosts() : QVector<PaintEditor::Ghost>();
  update();
}
void PaintCanvas::taper() {
  int at = -1;
  for (int i : selected)
    if (doc.items[i].kind == VecItem::Path && doc.items[i].stroke.style() != Qt::NoPen)
      at = i;
  if (at < 0) {
    QMessageBox::information(this, T("Line widths"), T("Select a line first."));
    return;
  }
  auto line = doc.items[at];
  if (!editWidths(this, line))
    return;
  if (doc.items[at].fill.style() != Qt::NoBrush) {
    doc.items[at].stroke = Qt::NoPen;
    doc.items.insert(++at, line);
  } else
    doc.items[at] = line;
  selected = {at};
  emitChange();
  update();
}
void PaintCanvas::outline(bool text) {
  bool any = std::any_of(selected.begin(), selected.end(), [&](int i) {
    auto &item = doc.items[i];
    return text ? item.kind == VecItem::Text : item.kind == VecItem::Path && item.stroke.style() != Qt::NoPen;
  });
  if (!any) {
    QMessageBox::information(this, T("Vector tools"), text ? T("Select text first.") : T("Select a line first."));
    return;
  }
  text ? outlineText(doc.items, selected) : outlineLines(doc.items, selected);
  emitChange();
  update();
}
QPainterPath PaintCanvas::shape(QPointF a, QPointF b, bool constrain) const {
  QPainterPath p;
  auto d = b - a;
  if (constrain) {
    if (tool == "line") {
      double step = M_PI / 4, angle = std::round(std::atan2(d.y(), d.x()) / step) * step, len = std::hypot(d.x(), d.y());
      d = QPointF(std::cos(angle), std::sin(angle)) * len;
    } else {
      double m = qMax(std::fabs(d.x()), std::fabs(d.y()));
      d = {std::copysign(m, d.x()), std::copysign(m, d.y())};
    }
  }
  if (tool == "line") {
    p.moveTo(a);
    p.lineTo(a + d);
  } else if (tool == "circle")
    p.addEllipse(QRectF(a, a + d).normalized());
  else
    p.addRect(QRectF(a, a + d).normalized());
  return p;
}
void PaintCanvas::mousePressEvent(QMouseEvent *e) {
  setFocus();
  shift = e->modifiers() & Qt::ShiftModifier;
  auto pos = e->position();
  bool hadEntry = entry;
  if (hadEntry)
    finish();
  start = last = toDoc(pos);
  if (e->button() == Qt::MiddleButton) {
    mode = Pan;
    last = pos;
    return;
  }
  if (e->button() != Qt::LeftButton)
    return;
  before = doc;
  beforeImage = image;
  changed = false;
  if (tool == "select") {
    auto box = selectionBox();
    if (!box.isEmpty() && vector) {
      auto h = handles(box);
      for (int i = 0; i < 9; ++i)
        if (QLineF(h[i], pos).length() < 9) {
          mode = i == 8 ? Rotate : Scale;
          handle = i;
          startBox = box;
          return;
        }
    }
    if (!vector) {
      if (!floating.isNull() && box.contains(start)) {
        mode = FloatMove;
        return;
      }
      dropFloating();
      mode = Marquee;
      return;
    }
    int i = hit(start);
    if (i < 0) {
      if (!shift)
        selected.clear();
      mode = Marquee;
    } else {
      auto g = withGroup(i);
      if (shift && selected.contains(i))
        selected -= g;
      else if (!selected.contains(i))
        selected = shift ? selected + g : g;
      mode = Move;
      auto &it = doc.items[i];
      if (it.kind == VecItem::Path && it.fill.style() == Qt::SolidPattern)
        ui->fill = it.fill.color();
      if (it.stroke.style() != Qt::NoPen) {
        ui->stroke = it.stroke.color();
        ui->hasStroke = true;
        QSignalBlocker lock(ui->width);
        ui->width->setValue(int(std::round(it.stroke.widthF())));
      }
      ui->restyle();
    }
  } else if (tool == "reshape") {
    node = -1;
    for (int i : selected)
      for (int k = 0; k < doc.items[i].path.elementCount(); ++k)
        if (QLineF(view().map(QPointF(doc.items[i].path.elementAt(k))), pos).length() < 8) {
          node = k;
          handle = i;
        }
    if (node >= 0)
      mode = Node;
    else {
      int i = hit(start);
      selected.clear();
      if (i >= 0 && doc.items[i].kind == VecItem::Path)
        selected << i;
    }
  } else if (tool == "fill") {
    if (vector) {
      int i = hit(start);
      if (i >= 0 && doc.items[i].kind != VecItem::Raw) {
        for (int k : withGroup(i).size() > 1 ? QSet<int>{i} : QSet<int>{i})
          doc.items[k].fill = ui->fill.alpha() ? QBrush(ui->fill) : QBrush(Qt::NoBrush);
        emitChange();
      }
    } else
      floodFill(toPixel(start).toPoint());
  } else if (tool == "text") {
    if (!hadEntry) {
      int i = vector ? hit(start) : -1;
      editText(start, i >= 0 && doc.items[i].kind == VecItem::Text ? i : -1);
    }
  } else {
    mode = Draw;
    trail = {start};
    if (!vector && (tool == "brush" || tool == "eraser"))
      mouseMoveEvent(e);
  }
  update();
}
void PaintCanvas::mouseMoveEvent(QMouseEvent *e) {
  auto pos = e->position();
  auto p = toDoc(pos);
  shift = e->modifiers() & Qt::ShiftModifier;
  if (mode == None)
    return;
  if (mode == Pan) {
    pan += pos - last;
    last = pos;
    update();
    return;
  }
  if (mode == Move) {
    auto d = p - start;
    guides.clear();
    if (!changed && std::hypot(d.x(), d.y()) * scale() < 3)
      return;
    changed = true;
    doc = before;
    if (ui->snap && ui->snap->isChecked())
      d = snapped(d);
    for (int i : selected)
      doc.items[i].transform(QTransform::fromTranslate(d.x(), d.y()));
  } else if (mode == Scale) {
    changed = true;
    static const int fx[] = {1, 0, -1, -1, -1, 0, 1, 1}, fy[] = {1, 1, 1, 0, -1, -1, -1, 0};
    QPointF anchor(fx[handle] > 0 ? startBox.right() : fx[handle] < 0 ? startBox.left() : startBox.center().x(),
                   fy[handle] > 0 ? startBox.bottom() : fy[handle] < 0 ? startBox.top() : startBox.center().y());
    auto from = start - anchor, to = p - anchor;
    if ((e->modifiers() & Qt::ControlModifier) && handle % 2 && addonOn("paint-skew") && !startBox.isEmpty()) {
      // An edge slides along itself while the opposite one stays.
      auto d = p - start;
      QTransform t;
      t.translate(anchor.x(), anchor.y());
      if (fy[handle])
        t.shear(d.x() / (start.y() - anchor.y()), 0);
      else
        t.shear(0, d.y() / (start.x() - anchor.x()));
      t.translate(-anchor.x(), -anchor.y());
      doc = before;
      for (int i : selected)
        doc.items[i].transform(t);
      update();
      return;
    }
    double sx = fx[handle] && std::fabs(from.x()) > .01 ? to.x() / from.x() : 1;
    double sy = fy[handle] && std::fabs(from.y()) > .01 ? to.y() / from.y() : 1;
    if (shift && fx[handle] && fy[handle])
      sx = sy = qMax(sx, sy);
    if (std::fabs(sx) < .01) sx = .01;
    if (std::fabs(sy) < .01) sy = .01;
    QTransform t;
    t.translate(anchor.x(), anchor.y());
    t.scale(sx, sy);
    t.translate(-anchor.x(), -anchor.y());
    doc = before;
    for (int i : selected)
      doc.items[i].transform(t);
  } else if (mode == Rotate) {
    changed = true;
    auto c = startBox.center();
    double a = std::atan2(p.y() - c.y(), p.x() - c.x()) - std::atan2(start.y() - c.y(), start.x() - c.x());
    a *= 180 / M_PI;
    if (shift)
      a = std::round(a / 45) * 45;
    QTransform t;
    t.translate(c.x(), c.y());
    t.rotate(a);
    t.translate(-c.x(), -c.y());
    doc = before;
    for (int i : selected)
      doc.items[i].transform(t);
  } else if (mode == Node) {
    changed = true;
    auto &path = doc.items[handle].path;
    auto src = before.items[handle].path;
    auto d = p - start;
    auto shiftPoint = [&](int k) {
      if (k >= 0 && k < src.elementCount())
        path.setElementPositionAt(k, src.elementAt(k).x + d.x(), src.elementAt(k).y + d.y());
    };
    auto e0 = src.elementAt(node);
    shiftPoint(node);
    bool anchor = e0.type != QPainterPath::CurveToElement &&
                  !(e0.type == QPainterPath::CurveToDataElement && src.elementAt(node - 1).type == QPainterPath::CurveToElement);
    if (anchor) {
      // Handles travel with their point, and closed ends stay joined.
      if (e0.type == QPainterPath::CurveToDataElement)
        shiftPoint(node - 1);
      if (node + 1 < src.elementCount() && src.elementAt(node + 1).type == QPainterPath::CurveToElement)
        shiftPoint(node + 1);
      int a = node, b = node;
      while (a > 0 && src.elementAt(a).type != QPainterPath::MoveToElement)
        --a;
      while (b + 1 < src.elementCount() && src.elementAt(b + 1).type != QPainterPath::MoveToElement)
        ++b;
      if (a != b && QPointF(src.elementAt(a)) == QPointF(src.elementAt(b))) {
        if (node == a) {
          shiftPoint(b);
          if (src.elementAt(b).type == QPainterPath::CurveToDataElement)
            shiftPoint(b - 1);
        } else if (node == b) {
          shiftPoint(a);
          if (src.elementAt(a + 1).type == QPainterPath::CurveToElement)
            shiftPoint(a + 1);
        }
      }
    }
  } else if (mode == FloatMove) {
    floatPos += p - last;
    last = p;
    changed = true;
  } else if (mode == Draw) {
    if (QLineF(trail.last(), p).length() * scale() >= 2)
      trail << p;
    if (!vector) {
      image = beforeImage;
      QPainter g(&image);
      g.setRenderHint(QPainter::Antialiasing, tool != "eraser");
      g.translate(480, 360);
      g.scale(res, res);
      if (tool == "brush" || tool == "eraser") {
        if (tool == "eraser")
          g.setCompositionMode(QPainter::CompositionMode_Clear);
        g.setPen(QPen(ui->fill, qMax(1, ui->width->value()) * (tool == "eraser" ? 3 : 1), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (tool == "eraser" && ui->squareEraser)
          g.fillPath(rubPath(), Qt::transparent);
        else if (trail.size() == 1)
          g.drawPoint(trail.first());
        else
          g.drawPolyline(trail.constData(), int(trail.size()));
      } else {
        g.setPen(tool == "line" ? QPen(ui->fill, qMax(1, ui->width->value()), Qt::SolidLine, Qt::RoundCap) : strokePen());
        g.setBrush(tool == "line" ? QBrush(Qt::NoBrush) : QBrush(ui->fill));
        g.drawPath(shape(start, p, shift));
      }
      changed = true;
    }
    last = p;
  } else
    last = p;
  update();
}
void PaintCanvas::mouseReleaseEvent(QMouseEvent *e) {
  auto was = mode;
  mode = None;
  guides.clear();
  auto p = toDoc(e->position());
  if (was == Marquee) {
    auto r = QRectF(start, p).normalized();
    if (vector) {
      if (r.width() * scale() > 3 || r.height() * scale() > 3)
        for (int i = 0; i < doc.items.size(); ++i)
          if (r.contains(doc.items[i].bounds()))
            selected += withGroup(i);
    } else {
      auto px = QRectF(toPixel(r.topLeft()), toPixel(r.bottomRight())).toAlignedRect().intersected(image.rect());
      if (px.width() > 3 && px.height() > 3) {
        floating = image.copy(px);
        floatPos = (QPointF(px.topLeft()) - QPointF(480, 360)) / res;
        QPainter g(&image);
        g.setCompositionMode(QPainter::CompositionMode_Clear);
        g.fillRect(px, Qt::transparent);
      }
    }
  } else if ((was == Move || was == Scale || was == Rotate || was == Node) && changed)
    emitChange();
  else if (was == Draw) {
    if (!vector) {
      if (changed)
        emitChange();
    } else if (tool == "eraser") {
      auto rub = rubPath().simplified();
      bool any = false;
      QVector<VecItem> next;
      for (auto i : doc.items) {
        if (i.kind != VecItem::Path || !i.outline().intersects(rub)) {
          next << i;
          continue;
        }
        any = true;
        // Outlines become shapes of their own so that both can be cut.
        if (i.stroke.style() != Qt::NoPen) {
          QPainterPathStroker ps(i.stroke);
          auto edge = i;
          edge.path = ps.createStroke(i.path).simplified().subtracted(rub);
          edge.fill = i.stroke.brush();
          edge.stroke = Qt::NoPen;
          i.stroke = Qt::NoPen;
          i.path = i.path.subtracted(rub);
          if (i.fill.style() != Qt::NoBrush && !i.path.isEmpty())
            next << i;
          if (!edge.path.isEmpty())
            next << edge;
          continue;
        }
        i.path = i.path.subtracted(rub);
        if (!i.path.isEmpty())
          next << i;
      }
      if (any) {
        doc.items = next;
        emitChange();
      }
    } else {
      VecItem i;
      if (tool == "brush" && ui->brush != "round") {
        i.path = brushPath();
        i.fill = ui->fill;
      } else if (tool == "brush") {
        // Midpoint smoothing keeps strokes light to edit.
        i.path.moveTo(trail.first());
        if (trail.size() < 3)
          i.path.lineTo(trail.last() + QPointF(.01, 0));
        else {
          for (int k = 1; k + 1 < trail.size(); k += 1)
            i.path.quadTo(trail[k], (trail[k] + trail[k + 1]) / 2);
          i.path.lineTo(trail.last());
        }
        i.stroke = QPen(ui->fill, qMax(1, ui->width->value()), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
      } else {
        i.path = shape(start, p, shift);
        if (QLineF(start, p).length() < 1) {
          update();
          return;
        }
        if (tool == "line")
          i.stroke = QPen(ui->hasStroke ? ui->stroke : ui->fill, qMax(1, ui->width->value()), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        else {
          i.fill = ui->fill.alpha() ? QBrush(ui->fill) : QBrush(Qt::NoBrush);
          i.stroke = strokePen();
        }
      }
      doc.items << i;
      if (tool != "brush")
        selected = {int(doc.items.size()) - 1};
      emitChange();
    }
  }
  update();
}
void PaintCanvas::wheelEvent(QWheelEvent *e) {
  if (e->modifiers() & Qt::ControlModifier) {
    auto p = toDoc(e->position());
    zoom = qBound(.4, zoom * std::exp(e->angleDelta().y() * .0015), 20.);
    pan += e->position() - view().map(p);
  } else
    pan += QPointF(e->modifiers() & Qt::ShiftModifier ? QPoint(e->angleDelta().y(), 0) : e->angleDelta()) * .5;
  update();
}
void PaintCanvas::keyPressEvent(QKeyEvent *e) {
  auto nudge = [&](double x, double y) {
    if (!floating.isNull())
      floatPos += QPointF(x, y);
    else if (!selected.isEmpty()) {
      for (int i : selected)
        doc.items[i].transform(QTransform::fromTranslate(x, y));
      emitChange();
    }
    update();
  };
  if (e->matches(QKeySequence::Copy))
    copy();
  else if (e->matches(QKeySequence::Cut)) {
    copy();
    removeSelected();
  } else if (e->matches(QKeySequence::Paste))
    paste();
  else if (e->matches(QKeySequence::SelectAll))
    selectAll();
  else if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace)
    removeSelected();
  else if (e->key() == Qt::Key_Left)
    nudge(-1, 0);
  else if (e->key() == Qt::Key_Right)
    nudge(1, 0);
  else if (e->key() == Qt::Key_Up)
    nudge(0, -1);
  else if (e->key() == Qt::Key_Down)
    nudge(0, 1);
  else if (e->key() == Qt::Key_Escape) {
    finish();
    selected.clear();
    update();
  } else
    QWidget::keyPressEvent(e);
}

// ---------------------------------------------------------------- actions

void PaintCanvas::applyFill() {
  if (selected.isEmpty() || !vector)
    return;
  for (int i : selected)
    if (doc.items[i].kind != VecItem::Raw)
      doc.items[i].fill = ui->fill.alpha() ? QBrush(ui->fill) : QBrush(Qt::NoBrush);
  emitChange();
  update();
}
void PaintCanvas::applyStroke() {
  if (selected.isEmpty() || !vector)
    return;
  for (int i : selected)
    if (doc.items[i].kind == VecItem::Path)
      doc.items[i].stroke = strokePen();
  emitChange();
  update();
}
void PaintCanvas::group() {
  if (selected.size() < 2)
    return;
  int id = 1;
  for (auto &i : doc.items)
    for (int g : i.groups)
      id = qMax(id, g + 1);
  // Members of a group sit together at the topmost member's level.
  QVector<VecItem> rest, members;
  int top = *std::max_element(selected.begin(), selected.end());
  int at = 0;
  for (int i = 0; i < doc.items.size(); ++i) {
    if (selected.contains(i)) {
      auto m = doc.items[i];
      m.groups.prepend(id);
      members << m;
    } else {
      rest << doc.items[i];
      if (i < top)
        at = int(rest.size());
    }
  }
  selected.clear();
  for (int k = 0; k < members.size(); ++k) {
    rest.insert(at + k, members[k]);
    selected << at + k;
  }
  doc.items = rest;
  emitChange();
  update();
}
void PaintCanvas::ungroup() {
  bool any = false;
  for (int i : selected)
    if (!doc.items[i].groups.isEmpty()) {
      doc.items[i].groups.removeFirst();
      any = true;
    }
  if (any)
    emitChange();
  update();
}
void PaintCanvas::reorder(int step) {
  if (selected.isEmpty())
    return;
  QVector<int> order(doc.items.size());
  std::iota(order.begin(), order.end(), 0);
  auto in = [&](int i) { return selected.contains(i); };
  if (step == 2)
    std::stable_partition(order.begin(), order.end(), [&](int i) { return !in(i); });
  else if (step == -2)
    std::stable_partition(order.begin(), order.end(), in);
  else if (step == 1) {
    for (int k = int(order.size()) - 2; k >= 0; --k)
      if (in(order[k]) && !in(order[k + 1]))
        std::swap(order[k], order[k + 1]);
  } else
    for (int k = 1; k < order.size(); ++k)
      if (in(order[k]) && !in(order[k - 1]))
        std::swap(order[k], order[k - 1]);
  QVector<VecItem> next;
  QSet<int> now;
  for (int k = 0; k < order.size(); ++k) {
    next << doc.items[order[k]];
    if (in(order[k]))
      now << k;
  }
  doc.items = next;
  selected = now;
  emitChange();
  update();
}
void PaintCanvas::copy() {
  if (!vector) {
    clipImage = floating.isNull() ? image : floating;
    clipItems.clear();
    if (addonOn("bitmap-copy"))
      QGuiApplication::clipboard()->setImage(clipImage);
    return;
  }
  auto list = QList<int>(selected.begin(), selected.end());
  std::sort(list.begin(), list.end());
  if (list.isEmpty())
    return;
  clipItems.clear();
  for (int i : list)
    clipItems << doc.items[i];
  // The same content can be pasted into a bitmap costume.
  VecDoc part;
  part.items = clipItems;
  auto b = part.bounds();
  clipImage = QImage((b.size() * res).toSize() + QSize(2, 2), QImage::Format_ARGB32_Premultiplied);
  clipImage.fill(Qt::transparent);
  QPainter p(&clipImage);
  p.setRenderHint(QPainter::Antialiasing);
  p.scale(res, res);
  p.translate(-b.topLeft());
  part.paint(p);
}
void PaintCanvas::paste() {
  if (vector) {
    auto items = clipItems;
    if (items.isEmpty() && !clipImage.isNull()) {
      QByteArray png;
      QBuffer out(&png);
      out.open(QIODevice::WriteOnly);
      clipImage.save(&out, "PNG");
      QSizeF s = QSizeF(clipImage.size()) / res;
      auto svg = QString("<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" viewBox=\"0 0 %1 %2\"><image width=\"%1\" height=\"%2\" xlink:href=\"data:image/png;base64,%3\"/></svg>")
                     .arg(s.width()).arg(s.height()).arg(QString::fromLatin1(png.toBase64()));
      items = VecDoc::parse(svg.toUtf8(), {s.width() / 2, s.height() / 2}).items;
    }
    if (items.isEmpty())
      return;
    selected.clear();
    for (auto &i : items) {
      if (!converting && !addonOn("disable-paste-offset"))
        i.transform(QTransform::fromTranslate(10, 10));
      i.groups.clear();
      doc.items << i;
      selected << int(doc.items.size()) - 1;
    }
    clipItems = items;
    ui->setTool("select");
    emitChange();
  } else {
    if (clipImage.isNull())
      return;
    ui->setTool("select");
    dropFloating();
    floating = clipImage;
    floatPos = -QPointF(clipImage.width(), clipImage.height()) / res / 2;
  }
  update();
}
void PaintCanvas::removeSelected() {
  if (!vector) {
    if (!floating.isNull())
      floating = {};
    else
      image.fill(Qt::transparent);
    emitChange();
    update();
    return;
  }
  if (tool == "reshape" && node >= 0 && selected.size() == 1) {
    // Rebuild the path without the chosen point.
    auto &src = doc.items[*selected.begin()].path;
    QPainterPath out;
    out.setFillRule(src.fillRule());
    for (int k = 0; k < src.elementCount(); ++k) {
      auto e = src.elementAt(k);
      if (e.type == QPainterPath::CurveToElement) {
        if (k + 2 != node) {
          if (k == node || k + 1 == node)
            out.lineTo(src.elementAt(k + 2));
          else
            out.cubicTo(e, src.elementAt(k + 1), src.elementAt(k + 2));
        }
        k += 2;
      } else if (k == node) {
        if (e.type == QPainterPath::MoveToElement && k + 1 < src.elementCount()) {
          int j = src.elementAt(k + 1).type == QPainterPath::CurveToElement ? k + 3 : k + 1;
          out.moveTo(src.elementAt(j));
          k = j;
        }
      } else if (e.type == QPainterPath::MoveToElement)
        out.moveTo(e);
      else
        out.lineTo(e);
    }
    src = out;
    node = -1;
    emitChange();
    update();
    return;
  }
  if (selected.isEmpty())
    return;
  QVector<VecItem> next;
  for (int i = 0; i < doc.items.size(); ++i)
    if (!selected.contains(i))
      next << doc.items[i];
  doc.items = next;
  selected.clear();
  emitChange();
  update();
}
void PaintCanvas::flip(bool horizontal) {
  if (!vector) {
    auto &img = floating.isNull() ? image : floating;
    img = img.flipped(horizontal ? Qt::Horizontal : Qt::Vertical);
    if (floating.isNull())
      emitChange();
    update();
    return;
  }
  auto which = selected;
  if (which.isEmpty())
    for (int i = 0; i < doc.items.size(); ++i)
      which << i;
  QRectF box;
  for (int i : which)
    box = box.united(doc.items[i].bounds());
  auto c = box.center();
  QTransform t;
  t.translate(c.x(), c.y());
  t.scale(horizontal ? -1 : 1, horizontal ? 1 : -1);
  t.translate(-c.x(), -c.y());
  for (int i : which)
    doc.items[i].transform(t);
  emitChange();
  update();
}
void PaintCanvas::convert() {
  finish();
  if (vector) {
    image = QImage(960, 720, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(480, 360);
    p.scale(res, res);
    doc.paint(p);
    p.end();
    vector = false;
    selected.clear();
    emitChange();
  } else {
    clipImage = image;
    clipItems.clear();
    vector = true;
    doc = {};
    converting = true;
    paste();
    converting = false;
    clipItems.clear();
    emitChange();
  }
  update();
}
void PaintCanvas::zoomBy(double f) {
  zoom = qBound(.4, zoom * f, 20.);
  pan *= f;
  update();
}
void PaintCanvas::resetView() {
  zoom = 1;
  pan = {};
  update();
}
void PaintCanvas::selectAll() {
  selected.clear();
  for (int i = 0; vector && i < doc.items.size(); ++i)
    selected << i;
  update();
}
void PaintCanvas::dropFloating() {
  if (floating.isNull())
    return;
  QPainter p(&image);
  p.drawImage(toPixel(floatPos), floating);
  p.end();
  floating = {};
  emitChange();
  update();
}
void PaintCanvas::floodFill(QPoint at) {
  if (!image.rect().contains(at))
    return;
  QRgb target = image.pixel(at), paint = qPremultiply(ui->fill.rgba());
  auto bits = reinterpret_cast<QRgb *>(image.bits());
  int w = image.width(), h = image.height();
  target = bits[at.y() * w + at.x()];
  auto close = [&](QRgb c) {
    // Tolerate antialiased edges.
    return std::abs(qRed(c) - qRed(target)) + std::abs(qGreen(c) - qGreen(target)) +
               std::abs(qBlue(c) - qBlue(target)) + std::abs(qAlpha(c) - qAlpha(target)) < 80;
  };
  if (target == paint)
    return;
  std::vector<bool> seen(size_t(w) * h);
  std::vector<QPoint> stack{at};
  while (!stack.empty()) {
    auto p = stack.back();
    stack.pop_back();
    int x = p.x();
    while (x > 0 && !seen[p.y() * w + x - 1] && close(bits[p.y() * w + x - 1]))
      --x;
    for (; x < w && !seen[p.y() * w + x] && close(bits[p.y() * w + x]); ++x) {
      seen[p.y() * w + x] = true;
      for (int y : {p.y() - 1, p.y() + 1})
        if (y >= 0 && y < h && !seen[y * w + x] && close(bits[y * w + x]))
          stack.push_back({x, y});
    }
  }
  for (size_t i = 0; i < seen.size(); ++i)
    if (seen[i])
      bits[i] = paint;
  emitChange();
}
void PaintCanvas::editText(QPointF at, int index) {
  auto e = new QLineEdit(this);
  entry = e;
  e->setPlaceholderText(T("Type text"));
  e->setAccessibleName(T("Text"));
  double size = 24;
  QString family = "Sans Serif";
  if (index >= 0) {
    auto &i = doc.items[index];
    e->setText(i.text);
    size = i.fontSize * std::sqrt(std::fabs(i.matrix.determinant()));
    family = i.family;
    at = i.matrix.map(QPointF(0, 0));
  }
  VecItem probe;
  probe.family = family;
  auto font = probe.font();
  font.setPixelSize(qMax(8, int(size * scale())));
  e->setFont(font);
  e->setStyleSheet(QString("QLineEdit{background:transparent;color:%1;border:1px dashed #4c97ff;border-radius:0;padding:0;min-height:0;font-weight:normal;font-size:%2px;}")
                       .arg(ui->fill.name()).arg(font.pixelSize()));
  auto s = view().map(at);
  QFontMetrics fm(font);
  auto fit = [e, s, fm] {
    e->setGeometry(int(s.x()) - 2, int(s.y()) - fm.ascent() - 3, qMax(90, fm.horizontalAdvance(e->text()) + 16), fm.height() + 6);
  };
  fit();
  connect(e, &QLineEdit::textChanged, this, fit);
  connect(e, &QLineEdit::returnPressed, this, [this] { finish(); });
  finishEntry = [this, e, at, index, family, size] {
    auto text = e->text();
    if (index >= 0) {
      if (text == doc.items[index].text)
        return;
      if (text.isEmpty())
        doc.items.remove(index);
      else
        doc.items[index].text = text;
    } else {
      if (text.isEmpty())
        return;
      VecItem i;
      i.kind = VecItem::Text;
      i.text = text;
      i.family = family;
      i.fontSize = size;
      i.fill = ui->fill;
      i.matrix = QTransform::fromTranslate(at.x(), at.y());
      if (vector)
        doc.items << i;
      else {
        QPainter p(&image);
        p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
        p.translate(480, 360);
        p.scale(res, res);
        i.paint(p);
      }
    }
    emitChange();
    update();
  };
  e->show();
  e->setFocus();
}
