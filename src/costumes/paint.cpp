#include "costumes/paint.h"
#include "base/addons.h"
#include <cmath>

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
// The rows with the name, the colours and what can be done with a selection.
void PaintEditor::buildCommands(QVBoxLayout *l) {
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
  windowButton = action(one, "popout", T("Big window"), [this] { emit windowWanted(); });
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
  width->setRange(0, 9999);
  width->setValue(4);
  width->setFixedWidth(64);
  width->setButtonSymbols(QAbstractSpinBox::NoButtons);
  width->setAccessibleName(T("Line width"));
  width->setToolTip(T("Line width"));
  two->addWidget(width);
  connect(fillButton, &QPushButton::clicked, this, [this] { pickColor(0); });
  connect(strokeButton, &QPushButton::clicked, this, [this] { pickColor(1); });
  connect(width, &QSpinBox::valueChanged, this, [this] {
    if (canvas->tool == "select" || canvas->tool == "reshape")
      canvas->applyStroke();
  });
  divider(two);
  action(two, "copy", T("Copy"), [this] { canvas->copy(); });
  action(two, "cut", T("Cut"), [this] {
    canvas->copy();
    canvas->removeSelected();
  });
  action(two, "paste", T("Paste"), [this] { canvas->paste(); });
  divider(two);
  action(two, "trash", T("Delete"), [this] { canvas->removeSelected(); });
  divider(two);
  action(two, "fliph", T("Flip Horizontal"), [this] { canvas->flip(true); });
  action(two, "flipv", T("Flip Vertical"), [this] { canvas->flip(false); });
  two->addStretch();
}
void PaintEditor::buildTools(QHBoxLayout *to) {
  auto grid = new QGridLayout;
  grid->setSpacing(10);
  int n = 0;
  auto exclusive = new QButtonGroup(this);
  for (auto [key, label] : {std::pair{"select", T("Select")}, {"reshape", T("Reshape")}, {"brush", T("Brush")},
                            {"eraser", T("Eraser")}, {"pen", T("Outline Pen")}, {"fill", T("Fill")}, {"text", T("Text")}, {"line", T("Line")},
                            {"circle", T("Circle")}, {"rect", T("Rectangle")}, {"polygon", T("Polygon and star")}}) {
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
    icons[b] = key == QString("pen") ? "outlinepen" : key;
    grid->addWidget(b, n / 2, n % 2);
    ++n;
  }
  grid->setRowStretch(9, 1);
  to->addLayout(grid);
}
// Below the canvas: conversion, switches and zoom.
void PaintEditor::buildFooter(QHBoxLayout *foot) {
  convertButton = new QPushButton;
  convertButton->setObjectName("primary");
  connect(convertButton, &QPushButton::clicked, this, [this] {
    canvas->convert();
    refresh();
  });
  foot->addWidget(convertButton);
  auto button = [&](const QString &art, const QString &label) {
    auto b = new QToolButton;
    b->setFixedSize(32, 32);
    b->setIconSize({20, 20});
    b->setToolTip(label);
    b->setAccessibleName(label);
    b->setFocusPolicy(Qt::NoFocus);
    icons[b] = art;
    foot->addWidget(b);
    return b;
  };
  foot->addStretch();
  auto toggle = [&](const char *addon, const char *setting, const QString &art, const QString &label) -> QToolButton * {
    if (!addonOn(addon))
      return nullptr;
    auto b = button(art, label);
    b->setCheckable(true);
    b->setChecked(addonValue(addon, setting).toBool());
    connect(b, &QToolButton::toggled, this, [this] {
      canvas->loadGhosts();
      restyle();
    });
    return b;
  };
  snap = toggle("paint-snap", "enable-default", "snap", T("Snapping"));
  onion = toggle("onion-skinning", "default", "onion", T("Onion skinning"));
  if (onion) {
    onion->setToolTip(T("Onion skinning") + "\n" + T("Right-click for options"));
    onion->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(onion, &QWidget::customContextMenuRequested, this, [this](QPoint p) { onionMenu(onion->mapToGlobal(p)); });
  }
  auto page = button("canvas", T("Canvas color"));
  page->setObjectName("bare");
  page->setPopupMode(QToolButton::InstantPopup);
  page->setMenu(canvasMenu(page));
  for (auto [key, label, f] : {std::tuple{"zoomout", "Zoom out", 1 / 1.5}, {"equal", "Reset zoom", 0.}, {"zoomin", "Zoom in", 1.5}}) {
    connect(button(key, T(label)), &QToolButton::clicked, this, [this, f = f] { f > 0 ? canvas->zoomBy(f) : canvas->resetView(); });
  }
}
// Vector tools and layers, right of the canvas.
void PaintEditor::buildSide(QHBoxLayout *to) {
  side = new QWidget;
  auto sideColumn = new QVBoxLayout(side);
  sideColumn->setContentsMargins(0, 0, 0, 0);
  sideColumn->setSpacing(6);
  to->addWidget(side);
  if (addonOn("vector-tools")) {
    sideTabs = new QWidget;
    auto tabs = new QHBoxLayout(sideTabs);
    tabs->setContentsMargins(0, 0, 0, 0);
    tabs->setSpacing(4);
    auto both = new QButtonGroup(this);
    for (auto [to, label, isLayers] : {std::tuple{&toolsTab, "Tools", false}, {&layersTab, "Layers", true}}) {
      auto b = *to = new QToolButton;
      b->setText(T(label));
      b->setProperty("textOnly", true);
      b->setCheckable(true);
      b->setFocusPolicy(Qt::NoFocus);
      b->setMinimumHeight(28);
      b->setStyleSheet("font-weight:bold;font-size:12px;");
      b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
      both->addButton(b);
      tabs->addWidget(b);
      connect(b, &QToolButton::clicked, this, [this, on = isLayers] {
        settings.setValue("layers", on);
        showSide(on);
      });
    }
    sideColumn->addWidget(sideTabs);
    buildVectorTools(sideColumn);
  }
  layers = new LayerTree(canvas, this);
  sideColumn->addWidget(layers, 1);
  showSide(!vectorTools || settings.value("layers", false).toBool());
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
  buildCommands(l);
  buildOptions(l);
  auto main = new QHBoxLayout;
  main->setSpacing(12);
  l->addLayout(main, 1);
  buildTools(main);
  auto right = new QVBoxLayout;
  main->addLayout(right, 1);
  right->addWidget(canvas, 1);
  auto foot = new QHBoxLayout;
  right->addLayout(foot);
  foot->setSpacing(4);
  buildFooter(foot);
  buildSide(main);
  setTool("select");
  clearCostume();
}
void PaintEditor::resizeEvent(QResizeEvent *e) {
  compactTools(this, e->size().width() < 650);
  bool narrow = e->size().width() < 520;
  convertButton->setProperty("narrow", narrow);
  width->setFixedWidth(narrow ? 44 : 64);
  refresh();
}
// ---------------------------------------------------------------- options

QBrush PaintEditor::brush(bool outline, const QRectF &box) const {
  auto a = outline ? stroke : fill, b = outline ? stroke2 : fill2;
  int kind = outline ? strokeKind : fillKind;
  if (!kind || box.isNull())
    return a.alpha() ? QBrush(a) : QBrush(Qt::NoBrush);
  auto c = box.center();
  QGradientStops stops{{0, a}, {1, b}};
  if (kind == 3) {
    QRadialGradient g(c, qMax(1., qMax(box.width(), box.height()) / 2), c);
    g.setStops(stops);
    g.setInterpolationMode(QGradient::ComponentInterpolation); // as browsers do
    return g;
  }
  QLinearGradient g = kind == 1 ? QLinearGradient(box.left(), c.y(), qMax(box.right(), box.left() + 1), c.y())
                                : QLinearGradient(c.x(), box.top(), c.x(), qMax(box.bottom(), box.top() + 1));
  g.setStops(stops);
  g.setInterpolationMode(QGradient::ComponentInterpolation); // as browsers do
  return g;
}
void PaintEditor::adopt(const VecItem &item) {
  auto take = [](const QBrush &b, QColor &one, QColor &two, int &kind) {
    auto g = b.gradient();
    if (!g || g->stops().isEmpty()) {
      one = b.color();
      kind = 0;
      return;
    }
    one = g->stops().first().second;
    two = g->stops().last().second;
    int k = 3;
    if (g->type() == QGradient::LinearGradient) {
      auto d = static_cast<const QLinearGradient *>(g)->finalStop() - static_cast<const QLinearGradient *>(g)->start();
      k = std::fabs(d.x()) >= std::fabs(d.y()) ? 1 : 2;
    }
    kind = k;
  };
  if (item.kind != VecItem::Raw) {
    if (item.fill.style() != Qt::NoBrush)
      take(item.fill, fill, fill2, fillKind);
    else
      fill.setAlpha(0);
    hasStroke = item.stroke.style() != Qt::NoPen && item.stroke.widthF() > 0;
  }
  if (item.kind != VecItem::Raw && hasStroke) {
    take(item.stroke.brush(), stroke, stroke2, strokeKind);
    join = item.stroke.joinStyle();
    cap = item.stroke.capStyle();
    QSignalBlocker lock(width);
    width->setValue(int(std::round(item.stroke.widthF())));
  }
  if (item.kind == VecItem::Text) {
    QSignalBlocker quiet(family);
    lastFamily = item.family;
    listFonts();
    bold->setChecked(item.bold);
    italic->setChecked(item.italic);
    align = item.align;
  }
  showOptions();
  restyle();
}
// Scratch's own fonts and those stored in the project, like in TurboWarp.
void PaintEditor::listFonts() {
  QSignalBlocker quiet(family);
  family->clear();
  auto put = [&](const QString &label, const QString &name) {
    VecItem probe;
    probe.family = name;
    auto f = probe.font();
    f.setPixelSize(14);
    family->addItem(label, name);
    family->setItemData(family->count() - 1, f, Qt::FontRole);
  };
  for (auto f : {"Sans Serif", "Serif", "Handwriting", "Marker", "Curly", "Pixel"})
    put(T(f), f);
  auto own = fonts ? fonts() : QStringList();
  if (!own.isEmpty())
    family->insertSeparator(family->count());
  for (auto &f : own)
    put(f, f);
  if (!lastFamily.isEmpty() && family->findData(lastFamily) < 0)
    put(lastFamily, lastFamily);
  family->insertSeparator(family->count());
  family->addItem(T("Upload font..."), "\nupload");
  family->addItem(T("Manage fonts..."), "\nmanage");
  family->setCurrentIndex(qMax(0, family->findData(lastFamily)));
}
void PaintEditor::useFont(const QString &name) {
  lastFamily = name;
  listFonts();
  canvas->restyleText();
}
void PaintEditor::showOptions() {
  for (auto &o : options)
    o.box->setVisible(o.when(canvas->tool, canvas->vector));
  for (int i = 0; i < 3; ++i) {
    aligns[i]->setChecked(i == align);
    joins[i]->setChecked(joins[i]->property("value").toInt() == int(join));
  }
  for (auto b : caps)
    b->setChecked((b->property("value").toInt() == int(Qt::RoundCap)) == (cap == Qt::RoundCap));
  restyle();
}
void PaintEditor::buildOptions(QVBoxLayout *to) {
  optionRow = new QWidget;
  optionRow->setMinimumHeight(34);
  auto flow = new FlowLayout(optionRow, 8);
  auto fit = optionRow->sizePolicy();
  fit.setHeightForWidth(true);
  optionRow->setSizePolicy(fit);
  to->addWidget(optionRow);
  using When = std::function<bool(const QString &, bool)>;
  auto box = [&](const QString &label, const When &when) {
    auto w = new QWidget;
    auto l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(4);
    if (!label.isEmpty()) {
      auto h = new QLabel(label);
      h->setObjectName("head");
      l->addWidget(h);
    }
    flow->addWidget(w);
    options << Option{w, when};
    return l;
  };
  auto in = [](const QString &names) { // tools of vector and bitmap costumes
    return [list = names.split(' ')](const QString &t, bool) { return list.contains(t); };
  };
  auto small = [&](QBoxLayout *l, const QString &art, const QString &tip, bool check, const std::function<void()> &fn) {
    auto b = new QToolButton;
    b->setFixedSize(30, 30);
    b->setIconSize({18, 18});
    b->setToolTip(tip);
    b->setAccessibleName(tip);
    b->setFocusPolicy(Qt::NoFocus);
    b->setCheckable(check);
    icons[b] = art;
    connect(b, &QToolButton::clicked, this, [this, fn] {
      fn();
      showOptions();
      restyle();
    });
    l->addWidget(b);
    return b;
  };
  auto number = [&](QBoxLayout *l, const QString &tip, int from, int upTo, int value) {
    auto n = new QSpinBox;
    n->setRange(from, upTo);
    n->setValue(value);
    n->setFixedWidth(56);
    n->setButtonSymbols(QAbstractSpinBox::NoButtons);
    n->setAccessibleName(tip);
    n->setToolTip(tip);
    connect(n, &QSpinBox::valueChanged, canvas, [this] { canvas->update(); });
    l->addWidget(n);
    return n;
  };
  auto choice = [&](QBoxLayout *l, const QString &tip, const QStringList &names) {
    auto c = new QComboBox;
    c->addItems(names);
    c->setAccessibleName(tip);
    c->setToolTip(tip);
    c->setFocusPolicy(Qt::NoFocus);
    l->addWidget(c);
    return c;
  };
  // Combining shapes
  auto l = box({}, [](const QString &t, bool v) { return v && t == "select"; });
  for (auto [key, label] : {std::pair{"merge", "Merge"}, {"mask", "Mask"}, {"subtract", "Subtract"}, {"exclude", "Exclude"}})
    small(l, key, T(label), false, [this, k = QString(key)] { canvas->combine(k); });
  small(l, "center", T("Center"), false, [this] { canvas->center(); });
  // Points
  l = box({}, [](const QString &t, bool v) { return v && t == "reshape"; });
  small(l, "curved", T("Curved"), false, [this] { canvas->bend(true); });
  small(l, "pointed", T("Pointed"), false, [this] { canvas->bend(false); });
  // Brush and eraser
  l = box({}, in("brush"));
  auto brushes = choice(l, T("Brush shape"), {});
  for (auto [key, label] : {std::pair{"round", "Round brush"}, {"box", "Square brush"}, {"ribbon", "Ribbon"}, {"shape", "Shape brush"}, {"circle", "Circles"}, {"square", "Squares"}, {"star", "Stars"}, {"heart", "Hearts"}})
    brushes->addItem(T(label), key);
  connect(brushes, &QComboBox::currentIndexChanged, this, [this, brushes] {
    nib = brushes->currentData().toString();
    brushSize->setEnabled(nib != "shape");
  });
  brushes->setItemData(brushes->findData("shape"), T("Draw an outline: it becomes a clean, filled shape"), Qt::ToolTipRole);
  l = box({}, in("eraser"));
  auto erasers = choice(l, T("Eraser shape"), {T("Round eraser"), T("Square eraser")});
  connect(erasers, &QComboBox::currentIndexChanged, this, [this](int i) { squareEraser = i; });
  l = box(T("Size"), in("brush"));
  brushSize = number(l, T("Brush size"), 1, 999, 6);
  l = box(T("Size"), in("eraser"));
  eraserSize = number(l, T("Eraser size"), 1, 999, 20);
  l = box(T("Smoothing"), in("brush eraser pen"));
  smooth = number(l, T("Smoothing"), 0, 100, 4);
  // Shapes
  l = box(T("Corner size"), in("rect"));
  corner = number(l, T("Corner size"), 0, 200, 0);
  l = box(T("Sides"), in("polygon"));
  sides = number(l, T("Sides"), 3, 60, 5);
  l = box(T("Spoke ratio"), in("polygon"));
  spoke = number(l, T("Spoke ratio"), 5, 100, 100);
  spoke->setSuffix("%");
  spoke->setFixedWidth(70);
  l = box({}, [](const QString &t, bool v) { return !v && QStringList{"circle", "rect", "polygon"}.contains(t); });
  auto filling = choice(l, T("Shape style"), {T("Filled"), T("Outlined")});
  connect(filling, &QComboBox::currentIndexChanged, this, [this](int i) { hollow = i; });
  // Text
  When text = [this](const QString &t, bool) { return t == "text" || (t == "select" && canvas->hasText()); };
  l = box({}, text);
  family = choice(l, T("Font"), {});
  family->setFixedWidth(150);
  family->setMaxVisibleItems(16);
  connect(family, &QComboBox::activated, this, [this] {
    auto chosen = family->currentData().toString();
    if (chosen.startsWith('\n')) { // an action, not a font
      QSignalBlocker quiet(family);
      family->setCurrentIndex(qMax(0, family->findData(lastFamily)));
      emit fontsWanted(chosen == "\nupload");
      return;
    }
    lastFamily = chosen;
    canvas->restyleText();
  });
  listFonts();
  bold = small(l, "bold", T("Bold"), true, [this] { canvas->restyleText(); });
  italic = small(l, "italic", T("Italic"), true, [this] { canvas->restyleText(); });
  l = box({}, text);
  int side_ = 0;
  for (auto [key, label] : {std::pair{"alignleft", "Align left"}, {"aligncenter", "Align center"}, {"alignright", "Align right"}}) {
    aligns << small(l, key, T(label), true, [this, side_] {
      align = side_;
      canvas->restyleText();
    });
    ++side_;
  }
  // Corners and ends of lines
  When lines = [](const QString &t, bool v) { return t == "line" || (v && (t == "reshape" || t == "pen")); };
  l = box({}, lines);
  for (auto [key, label, value] : {std::tuple{"joinmiter", "Spiked corners", Qt::MiterJoin}, {"joinround", "Rounded corners", Qt::RoundJoin}, {"joinbevel", "Beveled corners", Qt::BevelJoin}}) {
    joins << small(l, key, T(label), true, [this, value = value] {
      join = value;
      canvas->restroke();
    });
    joins.last()->setProperty("value", int(value));
  }
  l = box({}, lines);
  for (auto [key, label, value] : {std::tuple{"capround", "Rounded ends", Qt::RoundCap}, {"capflat", "Squared ends", Qt::FlatCap}}) {
    caps << small(l, key, T(label), true, [this, value = value] {
      cap = value;
      canvas->restroke();
    });
    caps.last()->setProperty("value", int(value));
  }
  auto hint = new QLabel(T("Draw a line. Start or end on the end of another line to join them."));
  hint->setObjectName("hint");
  box({}, in("pen"))->addWidget(hint);
}
// The tools for vector costumes stand beside the canvas.
void PaintEditor::buildVectorTools(QBoxLayout *to) {
  vectorTools = new QWidget;
  auto l = new QVBoxLayout(vectorTools);
  l->setContentsMargins(0, 0, 0, 0);
  l->setSpacing(2);
  to->addWidget(vectorTools, 1);
  auto add = [&](const QString &art, const QString &label, const QString &tip, const QString &what, bool vector) {
    auto b = action(l, art, label, [this, what] { if (!what.isEmpty()) toolAction(what); }, vector);
    b->setIconSize({18, 18});
    b->setStatusTip(tip);
    b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    return b;
  };
  add("optimize", T("Optimize"), T("Optimize costumes"), "optimize", false);
  add("resize", T("Resize"), T("Resize costumes"), "resize", false);
  add("colors", T("Colors"), T("Adjust colors"), "recolor", false);
  add("text", T("Fonts"), T("Change font"), "font", false);
  add("widths", T("Widths"), T("Line widths"), "widths", true);
  add("outlineshape", T("Lines to shapes"), T("Turn lines into shapes"), "outline", true);
  add("textshape", T("Text to shapes"), T("Turn text into shapes"), "textshape", true);
  auto blend = add("blend", T("Blending"), T("Blend mode"), {}, true);
  blend->setPopupMode(QToolButton::InstantPopup);
  auto modes = new QMenu(blend);
  blend->setMenu(modes);
  for (auto [key, label] : {std::pair{"", "Normal"}, {"multiply", "Multiply"}, {"darken", "Darken"}, {"color-burn", "Color burn"}, {"screen", "Screen"}, {"lighten", "Lighten"}, {"color-dodge", "Color dodge"}, {"overlay", "Overlay"}, {"soft-light", "Soft light"}, {"hard-light", "Hard light"}, {"difference", "Difference"}, {"exclusion", "Exclusion"}})
    modes->addAction(T(label), this, [this, k = QString(key)] { canvas->blend(k); });
  auto page = add("canvas", T("Canvas color"), T("Canvas color"), {}, false);
  page->setPopupMode(QToolButton::InstantPopup);
  page->setMenu(canvasMenu(page));
  l->addStretch();
}
void PaintEditor::showSide(bool on) {
  bool v = canvas->vector;
  layers->setVisible(on && v);
  if (vectorTools) {
    vectorTools->setVisible(!on || !v);
    (on ? layersTab : toolsTab)->setChecked(true);
    sideTabs->setVisible(v);
  }
  side->setVisible(v || vectorTools);
  if (on && v)
    side->setFixedWidth(QWidget::width() < 700 ? 150 : 190);
  else {
    side->setMinimumWidth(0);
    side->setMaximumWidth(QWIDGETSIZE_MAX);
  }
}
QMenu *PaintEditor::canvasMenu(QWidget *owner) {
  auto m = new QMenu(owner);
  connect(m, &QMenu::aboutToShow, this, [this, m] {
    m->clear();
    auto now = settings.value("canvas").toString();
    bool known = false;
    auto add = [&](const QString &key, const QString &label, const QColor &show) {
      auto a = m->addAction(label, this, [this, key] { toolAction("canvas:" + key); });
      if (show.isValid()) {
        QPixmap art(32, 32);
        art.fill(Qt::transparent);
        QPainter p(&art);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor("#808080"), 2));
        p.setBrush(show);
        p.drawRoundedRect(3, 3, 26, 26, 6, 6);
        a->setIcon(art);
      }
      if (now == key) {
        auto f = a->font();
        f.setBold(true);
        a->setFont(f);
        known = true;
      }
    };
    add("", T("Same as the theme"), theme().dark ? QColor("#262626") : QColor("#ffffff"));
    for (auto [key, label] : {std::pair{"#ffffff", "White"}, {"#c0c0c0", "Light gray"}, {"#707070", "Gray"}, {"#303030", "Dark gray"}, {"#000000", "Black"}, {"#00b140", "Green"}, {"#2f6fde", "Blue"}})
      add(key, T(label), QColor(key));
    if (!known)
      add(now, now.toUpper(), QColor(now));
    m->addSeparator();
    add("?", T("Choose a color..."), {});
    auto checks = m->addAction(T("Checkerboard"), this, [this](bool on) {
      settings.setValue("canvasChecks", on);
      canvas->update();
    });
    checks->setCheckable(true);
    checks->setChecked(settings.value("canvasChecks", true).toBool());
  });
  return m;
}
void PaintEditor::onionMenu(QPoint at) {
  QMenu m(this);
  auto id = QStringLiteral("onion-skinning");
  auto changed = [this] {
    canvas->loadGhosts();
    canvas->update();
  };
  auto set = [this, id, changed](const QString &key, const QJsonValue &v) {
    setAddonValue(id, key, v);
    if (!onion->isChecked())
      onion->setChecked(true); // which also loads the pictures
    else
      changed();
  };
  auto show = m.addAction(T("Onion skinning"), onion, &QToolButton::toggle);
  show->setCheckable(true);
  show->setChecked(onion->isChecked());
  m.addSeparator();
  auto numbers = [&](const QString &label, const QString &key, const QVector<int> &list, const QString &unit) {
    int now = addonValue(id, key).toInt();
    auto sub = m.addMenu(label + "  " + QString::number(now) + unit);
    for (int n : list) {
      auto a = sub->addAction(QString::number(n) + unit, this, [set, key, n] { set(key, n); });
      a->setCheckable(true);
      a->setChecked(n == now);
    }
  };
  numbers(T("Previous costumes"), "previous", {0, 1, 2, 3, 4, 5, 10}, {});
  numbers(T("Next costumes"), "next", {0, 1, 2, 3, 4, 5, 10}, {});
  numbers(T("Opacity"), "opacity", {10, 15, 25, 35, 50, 75, 100}, "%");
  numbers(T("Fade per costume"), "opacityStep", {0, 5, 10, 15, 20, 30}, "%");
  auto either = [&](const QString &label, const QString &key, const QVector<QPair<QString, QString>> &list) {
    auto sub = m.addMenu(label);
    for (auto &[value, name] : list) {
      auto a = sub->addAction(name, this, [set, key, value] { set(key, value); });
      a->setCheckable(true);
      a->setChecked(addonValue(id, key).toString() == value);
    }
  };
  either(T("Position"), "layering", {{"front", T("In front")}, {"behind", T("Behind")}});
  either(T("Look"), "mode", {{"merge", T("Original colors")}, {"tint", T("Tinted")}});
  m.addSeparator();
  auto start = m.addAction(T("On from the start"), this, [id] { setAddonValue(id, "default", !addonValue(id, "default").toBool()); });
  start->setCheckable(true);
  start->setChecked(addonValue(id, "default").toBool());
  m.exec(at);
}
void PaintEditor::setPage(QSize size) { canvas->page = size; }
void PaintEditor::toolAction(const QString &what) {
  canvas->finish();
  if (what == "widths")
    canvas->taper();
  else if (what == "outline" || what == "textshape")
    canvas->outline(what == "textshape");
  else if (what.startsWith("canvas:")) {
    auto c = what.mid(7);
    if (c == "?") {
      pickColor(4);
      return;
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
  fillButton->setIcon(gradientSample(gradients(false) ? fillKind : 0, fill, fill2, {36, 26}));
  strokeButton->setIcon(hasStroke ? gradientSample(gradients(true) ? strokeKind : 0, stroke, stroke2, {36, 26}) : colorSample(stroke, {36, 26}, true));
  for (auto b : {fillButton, strokeButton})
    b->setIconSize({36, 26});
}
void PaintEditor::setTool(const QString &t) {
  canvas->setTool(t);
  // Something without a colour cannot be drawn with.
  if (!fill.alpha() && (t == "brush" || t == "text" || t == "fill" || ((t == "circle" || t == "rect" || t == "polygon") && !hasStroke)))
    fill = QColor("#9966ff");
  if (t == "line" || t == "pen") {
    if (!hasStroke && !stroke.alpha())
      stroke = Qt::black;
    hasStroke = true;
    if (!width->value()) {
      QSignalBlocker quiet(width);
      width->setValue(4);
    }
  }
  tools[t]->setChecked(true);
  showOptions();
  restyle();
}
void PaintEditor::refresh() {
  bool v = canvas->vector;
  for (auto b : vectorOnly)
    b->setVisible(v);
  tools["reshape"]->setVisible(v);
  tools["pen"]->setVisible(v);
  if (layers)
    showSide(!vectorTools || layersTab->isChecked());
  showOptions();
  auto label = v ? T("Convert to Bitmap") : T("Convert to Vector");
  convertButton->setText(convertButton->property("narrow").toBool() ? QString() : label);
  convertButton->setToolTip(label);
  convertButton->setAccessibleName(label);
  convertButton->setIcon(icon(v ? "bitmap" : "vector", Qt::white));
  if (!v && (canvas->tool == "reshape" || canvas->tool == "pen"))
    setTool("select");
  restyle();
}
void PaintEditor::pickColor(int which) {
  picker->disconnect(this);
  if (which == 4) { // the page
    connect(picker, &ColorPicker::picked, this, [this](QColor c) {
      settings.setValue("canvas", c.name());
      canvas->update();
    });
    picker->open(QColor(settings.value("canvas", "#ffffff").toString()), QCursor::pos());
    return;
  }
  auto use = [this, which](int kind, QColor a, QColor b) {
    if (which) {
      hasStroke = kind || a.alpha() > 0;
      if (hasStroke) {
        stroke = a;
        if (!width->value())
          width->setValue(4);
      }
    } else
      fill = a;
    if (gradients(which)) {
      (which ? strokeKind : fillKind) = kind;
      (which ? stroke2 : fill2) = b;
    }
    which ? canvas->applyStroke() : canvas->applyFill();
    showOptions();
    restyle();
  };
  auto b = which ? strokeButton : fillButton;
  auto at = b->mapToGlobal(QPoint(0, b->height() + 6));
  if (gradients(which)) {
    connect(picker, &ColorPicker::pairPicked, this, use);
    picker->openPair(which ? strokeKind : fillKind, which && !hasStroke ? QColor(0, 0, 0, 0) : which ? stroke : fill, which ? stroke2 : fill2, at);
  } else {
    connect(picker, &ColorPicker::picked, this, [use](QColor c) { use(0, c, c); });
    picker->open(which ? stroke : fill, at, true, true);
  }
}
// Whether the tool in use can paint with two colors.
bool PaintEditor::gradients(bool outline) const {
  auto &t = canvas->tool;
  bool v = canvas->vector, shape = QStringList{"circle", "rect", "polygon"}.contains(t);
  if (outline)
    return v && (shape || t == "select" || t == "pen" || t == "line");
  return shape || (v && (t == "fill" || t == "select"));
}
void PaintEditor::setCostume(const QString &n, const QByteArray &data, bool vector,
                             QPointF center, double resolution, bool fit) {
  empty->hide();
  content->show();
  name->setText(n);
  if (fit)
    canvas->forget();
  canvas->load(data, vector, center, resolution);
  canvas->loadGhosts();
  if (fit)
    canvas->fitView();
  refresh();
}
void PaintEditor::finish() { canvas->finish(); }
void PaintEditor::focusCanvas() { canvas->setFocus(); }
void PaintEditor::paste() {
  if (!content->isHidden())
    canvas->paste();
}
void PaintEditor::setAway(bool on) {
  icons[windowButton] = on ? "popin" : "popout";
  windowButton->setText(on ? T("Put back") : T("Big window"));
  windowButton->setAccessibleName(windowButton->text());
  compactTools(this, size().width() < 650);
  restyle();
}
void PaintEditor::clearCostume() {
  content->hide();
  empty->show();
}

static const Korean texts{
    {"Big window", "큰 창"}, {"Put back", "되돌리기"},
    {"Upload font...", "글꼴 업로드..."}, {"Manage fonts...", "글꼴 관리..."},
    {"Merge", "합치기"}, {"Mask", "겹친 부분만"}, {"Subtract", "빼기"}, {"Exclude", "겹친 부분 제외"}, {"Center", "가운데로"},
    {"Combine shapes", "도형 합치기"}, {"Select two or more shapes first.", "먼저 도형을 두 개 이상 선택하세요."},
    {"Select a shape first.", "먼저 도형을 선택하세요."}, {"Select something first.", "먼저 무언가를 선택하세요."},
    {"Curved", "곡선"}, {"Pointed", "꺾은선"}, {"Square brush", "네모 붓"}, {"Eraser shape", "지우개 모양"}, {"Round eraser", "둥근 지우개"},
    {"Smoothing", "부드럽게"}, {"Corner size", "모서리 크기"}, {"Sides", "변의 수"}, {"Spoke ratio", "꼭짓점 비율"},
    {"Polygon and star", "다각형과 별"}, {"Swap colors", "두 색 바꾸기"}, {"Cut", "잘라내기"}, {"Brush size", "붓 크기"}, {"Eraser size", "지우개 크기"},
    {"Shape style", "도형 스타일"}, {"Filled", "채움"}, {"Outlined", "윤곽선만"}, {"Bold", "굵게"}, {"Italic", "기울임"},
    {"Align left", "왼쪽 정렬"}, {"Align center", "가운데 정렬"}, {"Align right", "오른쪽 정렬"},
    {"Solid", "단색"}, {"Left to right", "왼쪽에서 오른쪽"}, {"Top to bottom", "위에서 아래"}, {"From the center", "가운데에서 바깥"},
    {"Fill style", "채우기 방식"}, {"Outline style", "윤곽선 방식"}, {"Second color", "두 번째 색"},
    {"Spiked corners", "뾰족한 모서리"}, {"Rounded corners", "둥근 모서리"}, {"Beveled corners", "깎인 모서리"},
    {"Rounded ends", "둥근 끝"}, {"Squared ends", "각진 끝"},
    {"Outline Pen", "테두리 펜"}, {"Draw a line. Start or end on the end of another line to join them.", "끌어서 선을 그리세요. 다른 선의 끝에서 시작하거나 끝내면 이어집니다."},
    {"Optimize", "최적화"}, {"Resize", "크기 조절"}, {"Colors", "색상 조정"}, {"Fonts", "글꼴"}, {"Widths", "점별 굵기"},
    {"Lines to shapes", "선을 면으로"}, {"Text to shapes", "텍스트를 면으로"}, {"Blending", "블렌딩"}, {"Blend mode", "블렌딩 모드"},
    {"Normal", "표준"}, {"Multiply", "곱하기"}, {"Darken", "어둡게"}, {"Color burn", "색상 번"}, {"Screen", "스크린"}, {"Lighten", "밝게"},
    {"Color dodge", "색상 닷지"}, {"Overlay", "오버레이"}, {"Soft light", "소프트 라이트"}, {"Hard light", "하드 라이트"},
    {"Difference", "차이"}, {"Exclusion", "제외"},
    {"Vector Optimizer", "벡터 최적화"}, {"Open the vector optimizer", "벡터 최적화 창 열기"},
};
