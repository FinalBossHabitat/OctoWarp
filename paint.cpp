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
  buildOptions(l);
  auto main = new QHBoxLayout;
  main->setSpacing(12);
  l->addLayout(main, 1);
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
  side = new QWidget;
  auto sideColumn = new QVBoxLayout(side);
  sideColumn->setContentsMargins(0, 0, 0, 0);
  sideColumn->setSpacing(6);
  main->addWidget(side);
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
  if (onion) {
    onion->setToolTip(T("Onion skinning") + "\n" + T("Right-click for options"));
    onion->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(onion, &QWidget::customContextMenuRequested, this, [this](QPoint p) { onionMenu(onion->mapToGlobal(p)); });
  }
  auto page = new QToolButton;
  page->setFixedSize(32, 32);
  page->setIconSize({20, 20});
  page->setToolTip(T("Canvas color"));
  page->setAccessibleName(T("Canvas color"));
  page->setFocusPolicy(Qt::NoFocus);
  page->setObjectName("bare");
  page->setPopupMode(QToolButton::InstantPopup);
  page->setMenu(canvasMenu(page));
  icons[page] = "canvas";
  foot->addWidget(page);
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
void PaintEditor::clearCostume() {
  content->hide();
  empty->show();
}

// ---------------------------------------------------------------- points

namespace {
struct Knot {
  QPointF in, at, out;
  int index;
};
struct Strand {
  QVector<Knot> knots;
  bool closed = false;
  int twin = -1; // the last point of a closed line lies on its first
};
QVector<Strand> strands(const QPainterPath &p) {
  QVector<Strand> out;
  for (int k = 0; k < p.elementCount(); ++k) {
    QPointF e = p.elementAt(k);
    auto type = p.elementAt(k).type;
    if (type == QPainterPath::MoveToElement)
      out << Strand{{{e, e, e, k}}};
    else if (type == QPainterPath::LineToElement)
      out.last().knots << Knot{e, e, e, k};
    else {
      out.last().knots.last().out = e;
      QPointF at = p.elementAt(k + 2);
      out.last().knots << Knot{p.elementAt(k + 1), at, at, k + 2};
      k += 2;
    }
  }
  for (auto &s : out)
    if (s.knots.size() > 2 && QLineF(s.knots.first().at, s.knots.last().at).length() < .001) {
      auto end = s.knots.takeLast();
      s.knots.first().in = end.in;
      s.twin = end.index;
      s.closed = true;
    }
  return out;
}
QPainterPath joined(const QVector<Strand> &all, Qt::FillRule rule) {
  QPainterPath p;
  p.setFillRule(rule);
  for (auto &s : all) {
    p.moveTo(s.knots.first().at);
    auto to = [&](const Knot &a, const Knot &b) {
      if (a.out == a.at && b.in == b.at)
        p.lineTo(b.at);
      else
        p.cubicTo(a.out, b.in, b.at);
    };
    for (qsizetype k = 1; k < s.knots.size(); ++k)
      to(s.knots[k - 1], s.knots[k]);
    if (s.closed) {
      to(s.knots.last(), s.knots.first());
      p.closeSubpath();
    }
  }
  return p;
}
// Runs through all points; a point keeps its number when the path is rebuilt.
template <class F> void eachKnot(QVector<Strand> &all, const F &fn) {
  int n = 0;
  for (auto &s : all)
    for (auto &k : s.knots)
      fn(k, n++, s);
}
} // namespace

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
  QByteArray data;
  QBuffer out(&data);
  out.open(QIODevice::WriteOnly);
  image.copy(box).save(&out, "PNG");
  emit ui->edited(data, "png", QPointF(page.width() - box.left(), page.height() - box.top()), 2);
}
void PaintCanvas::setTool(const QString &t) {
  finish();
  tool = t;
  nodes.clear();
  hover = -1;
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
void PaintCanvas::paintEvent(QPaintEvent *) {
  if (ui->layers && vector && mode == None)
    QTimer::singleShot(0, ui->layers, &LayerTree::follow);
  if (fitting) {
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
  QPainter p(this);
  p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  QPainterPath clip;
  clip.addRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 5, 5);
  p.setClipPath(clip);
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
  if (mode == Draw && tool != "eraser" && vector) {
    VecItem i;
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
  if (tool == "pen" && vector && (mode == None || mode == Draw)) {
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
// Least-squares fit of one Bezier curve (Schneider 1990). Says whether it stays close enough,
// and where it strays most.
static bool fitOne(const QPointF *pts, int n, QPointF t1, QPointF t2, double error, QPointF *p, int &split) {
  auto dot = [](QPointF a, QPointF b) { return QPointF::dotProduct(a, b); };
  auto a = pts[0], b = pts[n - 1];
  double far = QLineF(a, b).length();
  split = n / 2;
  p[0] = a;
  p[3] = b;
  if (n == 2) {
    p[1] = a + t1 * far / 3;
    p[2] = b + t2 * far / 3;
    return true;
  }
  QVector<double> u(n, 0);
  for (int i = 1; i < n; ++i)
    u[i] = u[i - 1] + QLineF(pts[i - 1], pts[i]).length();
  double length = u[n - 1];
  for (auto &x : u)
    x /= length;
  for (int round = 0; round < 8; ++round) {
    double c00 = 0, c01 = 0, c11 = 0, x0 = 0, x1 = 0;
    for (int i = 0; i < n; ++i) {
      double s = u[i], r = 1 - s, b0 = r * r * r, b1 = 3 * s * r * r, b2 = 3 * s * s * r, b3 = s * s * s;
      auto v1 = t1 * b1, v2 = t2 * b2, rest = pts[i] - a * (b0 + b1) - b * (b2 + b3);
      c00 += dot(v1, v1);
      c01 += dot(v1, v2);
      c11 += dot(v2, v2);
      x0 += dot(v1, rest);
      x1 += dot(v2, rest);
    }
    double det = c00 * c11 - c01 * c01;
    double l1 = std::fabs(det) > 1e-12 ? (x0 * c11 - x1 * c01) / det : 0, l2 = std::fabs(det) > 1e-12 ? (c00 * x1 - c01 * x0) / det : 0;
    if (l1 < far * 1e-3 || l2 < far * 1e-3 || l1 > length * 2 || l2 > length * 2)
      l1 = l2 = qMax(far, length * .5) / 3;
    p[1] = a + t1 * l1;
    p[2] = b + t2 * l2;
    double worst = 0;
    for (int i = 1; i + 1 < n; ++i) {
      double s = u[i], r = 1 - s;
      auto at = p[0] * (r * r * r) + p[1] * (3 * s * r * r) + p[2] * (3 * s * s * r) + p[3] * (s * s * s);
      auto off = at - pts[i];
      if (double d = dot(off, off); d > worst) {
        worst = d;
        split = i;
      }
      // One Newton step towards the nearest place on the curve.
      auto d1 = ((p[1] - p[0]) * (r * r) + (p[2] - p[1]) * (2 * s * r) + (p[3] - p[2]) * (s * s)) * 3;
      auto d2 = ((p[2] - p[1] * 2 + p[0]) * r + (p[3] - p[2] * 2 + p[1]) * s) * 6;
      if (double below = dot(d1, d1) + dot(off, d2); std::fabs(below) > 1e-12)
        u[i] = qBound(0., s - dot(off, d1) / below, 1.);
    }
    if (worst <= error * error)
      return true;
    if (worst > error * error * 36)
      break;
  }
  return false;
}
// As few curves as possible through the points. Directions are taken over the distance
// "reach", so that the steps of the mouse from pixel to pixel do not count as bends.
static void fitCurve(QPainterPath &out, const QPointF *pts, int n, QPointF t1, QPointF t2, double error, double reach = 0) {
  auto unit = [](QPointF v) { double l = std::hypot(v.x(), v.y()); return l > 0 ? v / l : v; };
  auto direction = [&](int i) { // from the point before to the point after
    int from = i - 1, to = i + 1;
    while (from > 0 && QLineF(pts[from], pts[i]).length() < reach)
      --from;
    while (to < n - 1 && QLineF(pts[to], pts[i]).length() < reach)
      ++to;
    auto d = pts[to] - pts[from];
    return unit(std::hypot(d.x(), d.y()) > 1e-9 ? d : pts[i] - pts[i - 1]);
  };
  struct Break {
    int at;
    QPointF along;
  };
  QVector<Break> breaks{{0, t1}, {n - 1, -t2}};
  QPointF p[4];
  int split = 0;
  for (qsizetype k = 0; k + 1 < breaks.size();) {
    auto a = breaks[k], b = breaks[k + 1];
    if (fitOne(pts + a.at, b.at - a.at + 1, a.along, -b.along, error, p, split))
      ++k;
    else
      breaks.insert(k + 1, {a.at + split, direction(a.at + split)});
  }
  // Splitting leaves points that are not needed in the end.
  for (bool again = true; again;) {
    again = false;
    for (qsizetype k = 1; k + 1 < breaks.size();) {
      auto a = breaks[k - 1], b = breaks[k + 1];
      if (fitOne(pts + a.at, b.at - a.at + 1, a.along, -b.along, error, p, split)) {
        breaks.removeAt(k);
        again = true;
      } else
        ++k;
    }
  }
  for (qsizetype k = 0; k + 1 < breaks.size(); ++k) {
    auto a = breaks[k], b = breaks[k + 1];
    fitOne(pts + a.at, b.at - a.at + 1, a.along, -b.along, error, p, split);
    out.cubicTo(p[1], p[2], p[3]);
  }
}
// A drawn line with few points: corners stay corners, straight stretches become straight.
static QPainterPath curveThrough(const QVector<QPointF> &trail, double error) {
  QVector<QPointF> pts;
  for (auto p : trail)
    if (pts.isEmpty() || QLineF(pts.last(), p).length() > 1e-6)
      pts << p;
  QPainterPath out;
  if (pts.isEmpty())
    return out;
  out.moveTo(pts.first());
  int n = int(pts.size());
  if (n < 2)
    return out;
  auto unit = [](QPointF v) { double l = std::hypot(v.x(), v.y()); return l > 0 ? v / l : v; };
  auto away = [&](int i, int step, double reach, int end) { // the point that far along
    int k = i;
    while (k != end && QLineF(pts[k], pts[i]).length() < reach)
      k += step;
    return pts[k];
  };
  auto turn = [&](int i, double reach) {
    auto a = unit(pts[i] - away(i, -1, reach, 0)), b = unit(away(i, 1, reach, n - 1) - pts[i]);
    return std::acos(qBound(-1., QPointF::dotProduct(a, b), 1.));
  };
  double reach = error * 7;
  QVector<int> corners{0};
  for (int i = 1; i + 1 < n;) {
    if (turn(i, reach) < 1 || turn(i, reach / 2) < .7) {
      ++i;
      continue;
    }
    // The sharpest place of this bend.
    int best = i, k = i;
    double most = 0;
    for (; k + 1 < n && QLineF(pts[k], pts[i]).length() < reach; ++k)
      if (double t = turn(k, reach) + turn(k, reach / 2); t > most) {
        most = t;
        best = k;
      }
    if (QLineF(pts[best], pts.first()).length() > reach / 2 && QLineF(pts[best], pts.last()).length() > reach / 2)
      corners << best;
    i = qMax(k, i + 1);
  }
  corners << n - 1;
  for (int c = 0; c + 1 < corners.size(); ++c) {
    int from = corners[c], to = corners[c + 1];
    auto a = pts[from], b = pts[to], d = unit(b - a);
    double off = 0, along = 0;
    bool forward = QLineF(a, b).length() > error; // not when it comes back to where it began
    for (int i = from; i <= to; ++i) {
      auto v = pts[i] - a;
      double s = QPointF::dotProduct(v, d);
      off = qMax(off, std::fabs(v.x() * d.y() - v.y() * d.x()));
      forward = forward && s > along - error && s < QLineF(a, b).length() + error;
      along = qMax(along, s);
    }
    if (forward && off <= error * .75) {
      out.lineTo(b);
      continue;
    }
    // How far to look for the directions of the ends depends on the line. The best of a few.
    QPainterPath best;
    for (double r : {1.5, 3., 6.}) {
      QPainterPath one(a);
      fitCurve(one, pts.constData() + from, to - from + 1, unit(away(from, 1, r * error, to) - a), unit(away(to, -1, r * error, from) - b), error, r * error);
      if (best.isEmpty() || one.elementCount() < best.elementCount())
        best = one;
    }
    out.connectPath(best);
  }
  return out;
}
static QPainterPath refit(const QPainterPath &path, double error);
// The shape brush: makes a clean shape of a roughly drawn outline. An ellipse or a
// polygon if it is close to one, else a smooth outline that keeps its corners.
namespace {
using Points = QVector<QPointF>;
double apart(QPointF a, QPointF b) { return std::hypot(a.x() - b.x(), a.y() - b.y()); }
double dot(QPointF a, QPointF b) { return QPointF::dotProduct(a, b); }
QPointF unit(QPointF v) {
  double l = std::hypot(v.x(), v.y());
  return l > 0 ? v / l : v;
}
double toSide(QPointF p, QPointF a, QPointF b) {
  auto d = b - a;
  double n = dot(d, d);
  return apart(p, a + d * (n > 0 ? qBound(0., dot(p - a, d) / n, 1.) : 0));
}
double toRing(QPointF p, const Points &ring) {
  double best = 1e300;
  for (qsizetype i = 0; i < ring.size(); ++i)
    best = qMin(best, toSide(p, ring[i], ring[(i + 1) % ring.size()]));
  return best;
}
double areaOf(const Points &ring) {
  double sum = 0;
  for (qsizetype i = 0; i < ring.size(); ++i) {
    auto a = ring[i], b = ring[(i + 1) % ring.size()];
    sum += a.x() * b.y() - b.x() * a.y();
  }
  return std::fabs(sum) / 2;
}
bool crossesItself(const Points &ring) {
  auto side = [](QPointF a, QPointF b, QPointF c) { return (b.x() - a.x()) * (c.y() - a.y()) - (b.y() - a.y()) * (c.x() - a.x()); };
  auto n = ring.size();
  for (qsizetype i = 0; i < n; ++i)
    for (qsizetype j = i + 2; j < n; ++j) {
      if (!i && j == n - 1)
        continue;
      auto a = ring[i], b = ring[i + 1], c = ring[j], d = ring[(j + 1) % n];
      if (side(a, b, c) * side(a, b, d) < 0 && side(c, d, a) * side(c, d, b) < 0)
        return true;
    }
  return false;
}
// Points at even distances along the closed outline.
Points evenly(const Points &ring, int count) {
  double length = 0;
  for (qsizetype i = 0; i < ring.size(); ++i)
    length += apart(ring[i], ring[(i + 1) % ring.size()]);
  Points out;
  double passed = 0;
  for (qsizetype i = 0; i < ring.size() && out.size() < count; ++i) {
    auto a = ring[i], b = ring[(i + 1) % ring.size()];
    double l = apart(a, b);
    for (double at; out.size() < count && (at = length * double(out.size()) / count) < passed + l;)
      out << a + (b - a) * ((at - passed) / l);
    passed += l;
  }
  while (out.size() < count)
    out << ring.first();
  return out;
}
// The numbers of the points that matter (Douglas-Peucker), of a closed outline split at its farthest point.
QVector<int> thin(const Points &ring, double error) {
  int n = int(ring.size()), far = 1;
  for (int i = 2; i < n; ++i)
    if (apart(ring[0], ring[i]) > apart(ring[0], ring[far]))
      far = i;
  QSet<int> keep{0, far};
  QVector<QPair<int, int>> todo{{0, far}, {far, n}};
  while (!todo.isEmpty()) {
    auto [from, to] = todo.takeLast();
    double most = error;
    int at = -1;
    for (int i = from + 1; i < to; ++i)
      if (double d = toSide(ring[i], ring[from], ring[to % n]); d > most) {
        most = d;
        at = i;
      }
    if (at >= 0) {
      keep << at;
      todo << qMakePair(from, at) << qMakePair(at, to);
    }
  }
  auto out = keep.values();
  std::sort(out.begin(), out.end());
  return out;
}
Points corners(const Points &ring, double error, double flat) {
  Points out;
  for (int i : thin(ring, error))
    out << ring[i];
  for (bool again = true; again && out.size() > 3;) {
    again = false;
    for (qsizetype i = 0, n = out.size(); i < n; ++i)
      if (toSide(out[i], out[(i + n - 1) % n], out[(i + 1) % n]) < flat) {
        out.removeAt(i);
        again = true;
        break;
      }
  }
  return out;
}
double turnAt(const Points &ring, qsizetype i) { // cosine: 1 is straight on
  auto n = ring.size();
  return dot(unit(ring[i] - ring[(i + n - 1) % n]), unit(ring[(i + 1) % n] - ring[i]));
}
double strays(const Points &drawn, const Points &ring) {
  double worst = 0;
  for (auto p : drawn)
    worst = qMax(worst, toRing(p, ring));
  return worst;
}
// Whether the outline really turns where the polygon does, instead of being round there.
bool angular(const Points &drawn, const Points &ring, double size) {
  double length = 0;
  for (qsizetype i = 0; i < drawn.size(); ++i)
    length += apart(drawn[i], drawn[(i + 1) % drawn.size()]);
  int n = 240, reach = qBound(2, qRound(size * .05 / (length / n)), n / 8), sharp = 0;
  auto pts = evenly(drawn, n);
  auto turn = [](QPointF a, QPointF b) { return std::acos(qBound(-1., dot(unit(a), unit(b)), 1.)); };
  for (qsizetype i = 0; i < ring.size(); ++i) {
    int near = 0;
    for (int k = 1; k < n; ++k)
      if (apart(pts[k], ring[i]) < apart(pts[near], ring[i]))
        near = k;
    double most = 0;
    for (int k = near - reach; k <= near + reach; ++k) {
      auto at = [&](int j) { return pts[(j + 2 * n) % n]; };
      most = qMax(most, turn(at(k) - at(k - reach), at(k + reach) - at(k)));
    }
    auto m = ring.size();
    sharp += most > .7 * turn(ring[i] - ring[(i + m - 1) % m], ring[(i + 1) % m] - ring[i]);
  }
  return sharp >= ring.size() * .75;
}
double degrees(double angle) { return std::cos(angle * M_PI / 180); }
QPainterPath closed(const Points &ring) {
  QPainterPath out;
  out.addPolygon(ring);
  out.closeSubpath();
  return out;
}
// Polygons with many corners, such as stars.
Points manySided(const Points &drawn, double size) {
  auto ring = corners(drawn, size * .018, size * .012);
  if (ring.size() < 5 || ring.size() > 32)
    return {};
  int sharp = 0;
  for (qsizetype i = 0; i < ring.size(); ++i)
    sharp += turnAt(ring, i) < degrees(40);
  double ratio = areaOf(ring) / areaOf(drawn);
  if (double(sharp) / ring.size() < .6 || ratio <= .85 || ratio >= 1.15 || crossesItself(ring) || strays(drawn, ring) > size * .035 || !angular(drawn, ring, size))
    return {};
  return ring;
}
QPainterPath curved(const Points &drawn, double size, double zoom) {
  double length = 0;
  for (qsizetype i = 0; i < drawn.size(); ++i)
    length += apart(drawn[i], drawn[(i + 1) % drawn.size()]);
  int n = qBound(24, qCeil(length / qMax(1 / zoom, size / 350)), 1500);
  auto pts = evenly(drawn, n);
  auto rough = thin(pts, qMax(.7 / zoom, size * .008));
  Points ring;
  for (int i : rough)
    ring << pts[i];
  QVector<int> sharp;
  for (qsizetype i = 0; i < ring.size(); ++i)
    if (turnAt(ring, i) < degrees(55))
      sharp << rough[i];
  bool smooth = sharp.isEmpty();
  if (smooth)
    sharp << 0;
  auto fit = [&](double error) {
    QPainterPath out(pts[sharp[0]]);
    for (qsizetype c = 0; c < sharp.size(); ++c) {
      int from = sharp[c], to = c + 1 < sharp.size() ? sharp[c + 1] : sharp[0] + n;
      Points part;
      for (int i = from; i <= to; ++i)
        if (part.isEmpty() || apart(part.last(), pts[i % n]) > 1e-6)
          part << pts[i % n];
      if (part.size() < 2)
        continue;
      auto along = unit(pts[1] - pts[n - 1]);
      fitCurve(out, part.constData(), int(part.size()), smooth ? along : unit(part[1] - part[0]), smooth ? -along : unit(part[part.size() - 2] - part.last()), error);
    }
    out.closeSubpath();
    return out;
  };
  auto good = [&](const QPainterPath &path) {
    Points flat = path.toFillPolygon();
    if (flat.size() > 1 && apart(flat.first(), flat.last()) < 1e-9)
      flat.removeLast();
    double area = areaOf(drawn);
    return std::fabs(areaOf(flat) - area) / qMax(1., area) < .12 && !crossesItself(flat);
  };
  if (auto out = fit(qMax(1 / zoom, size * .013)); good(out))
    return out;
  if (auto out = fit(qMax(.7 / zoom, size * .006)); good(out))
    return out;
  return refit(closed(drawn).simplified(), qMin(.4, 1.2 / zoom)); // an outline that crosses itself
}
QPainterPath cleanShape(const Points &trail, double zoom) {
  Points drawn;
  for (auto p : trail)
    if (drawn.isEmpty() || apart(p, drawn.last()) > .3 / zoom)
      drawn << p;
  if (drawn.size() < 3)
    return {};
  auto box = QPolygonF(drawn).boundingRect();
  double size = std::hypot(box.width(), box.height());
  if (qMin(box.width(), box.height()) < 3 / zoom || size < 10 / zoom)
    return {};
  if (apart(drawn.first(), drawn.last()) < 2 / zoom)
    drawn.removeLast();
  if (drawn.size() < 3)
    return {};
  double area = areaOf(drawn);
  if (area < box.width() * box.height() * .08)
    return crossesItself(drawn) ? refit(closed(drawn).simplified(), qMin(.4, 1.2 / zoom)) : QPainterPath();
  // An ellipse, along the direction in which the points spread most.
  auto even = evenly(drawn, 80);
  QPointF middle;
  for (auto p : even)
    middle += p / double(even.size());
  double xx = 0, xy = 0, yy = 0;
  for (auto p : even) {
    auto d = p - middle;
    xx += d.x() * d.x();
    xy += d.x() * d.y();
    yy += d.y() * d.y();
  }
  double angle = std::atan2(2 * xy, xx - yy) / 2, wide = 0, high = 0, off = 0;
  QPointF along(std::cos(angle), std::sin(angle)), across(-along.y(), along.x());
  for (auto p : even) {
    wide = qMax(wide, std::fabs(dot(p - middle, along)));
    high = qMax(high, std::fabs(dot(p - middle, across)));
  }
  int straight = 0;
  for (qsizetype i = 0, n = even.size(); i < n; ++i) {
    auto d = even[i] - middle;
    off = qMax(off, wide > 0 && high > 0 ? std::fabs(std::hypot(dot(d, along) / wide, dot(d, across) / high) - 1) : 1e9);
    straight += dot(unit(even[i] - even[(i + n - 2) % n]), unit(even[(i + 2) % n] - even[i])) > degrees(2);
  }
  if (off < .1 || (off < .12 && straight < even.size() * .35)) {
    QPainterPath out;
    out.addEllipse(QPointF(), wide, high);
    QTransform t;
    t.translate(middle.x(), middle.y());
    t.rotateRadians(angle);
    return t.map(out);
  }
  Points found;
  auto rough = corners(drawn, size * .035, size * .035);
  if (rough.size() > 4 && rough.size() <= 12) {
    // Four sides whose corners were drawn round.
    auto four = rough;
    while (four.size() > 4) {
      qsizetype pick = -1;
      double least = size * .1;
      for (qsizetype i = 0, n = four.size(); i < n; ++i)
        if (double d = toSide(four[i], four[(i + n - 1) % n], four[(i + 1) % n]); turnAt(four, i) > degrees(55) && d < least) {
          least = d;
          pick = i;
        }
      if (pick < 0)
        break;
      four.removeAt(pick);
    }
    double ratio = areaOf(four) / area;
    if (four.size() == 4 && ratio > .65 && ratio < 1.35 && strays(drawn, four) < size * .1 && !crossesItself(four))
      found = four;
  }
  if (found.isEmpty() && rough.size() >= 3 && rough.size() <= 6)
    if (double ratio = areaOf(rough) / area; ratio > .78 && ratio < 1.22 && strays(drawn, rough) < size * .055 && angular(drawn, rough, size))
      found = rough;
  if (!found.isEmpty()) {
    // Not if a sharp corner would be lost.
    Points fine;
    for (int i : thin(drawn, size * .012))
      fine << drawn[i];
    for (qsizetype i = 0, n = fine.size(); i < n; ++i)
      if (qMin(apart(fine[i], fine[(i + n - 1) % n]), apart(fine[i], fine[(i + 1) % n])) > size * .025 && turnAt(fine, i) < degrees(50) && toRing(fine[i], found) > size * .025) {
        found.clear();
        break;
      }
  }
  if (found.isEmpty() || crossesItself(found))
    found = manySided(drawn, size);
  return found.isEmpty() ? curved(drawn, size, zoom) : closed(found);
}
} // namespace
// The same areas with as few points as possible, so that they are easy to reshape.
static QPainterPath refit(const QPainterPath &path, double error) {
  QPainterPath out;
  auto unit = [](QPointF v) { return v / qMax(1e-9, std::hypot(v.x(), v.y())); };
  for (auto &poly : path.toSubpathPolygons(QTransform::fromScale(8, 8))) {
    QVector<QPointF> pts;
    for (auto q : poly)
      if (pts.isEmpty() || QLineF(pts.last(), q / 8).length() > .01)
        pts << q / 8;
    while (pts.size() > 1 && QLineF(pts.first(), pts.last()).length() < .01)
      pts.removeLast();
    if (pts.size() < 3)
      continue;
    // Straight sides need points in between, or the fit does not see them bulge.
    double around = 0;
    for (qsizetype i = 0; i < pts.size(); ++i)
      around += QLineF(pts[i], pts[(i + 1) % pts.size()]).length();
    QVector<QPointF> dense;
    for (qsizetype i = 0; i < pts.size(); ++i) {
      QLineF side(pts[i], pts[(i + 1) % pts.size()]);
      int parts = qMax(1, qCeil(side.length() / qMax(1., around / 3000)));
      for (int k = 0; k < parts; ++k)
        dense << side.pointAt(double(k) / parts);
    }
    pts = dense;
    int n = int(pts.size());
    QVector<int> corners;
    for (int i = 0; i < n; ++i)
      if (QPointF::dotProduct(unit(pts[i] - pts[(i + n - 1) % n]), unit(pts[(i + 1) % n] - pts[i])) < .8)
        corners << i;
    bool smooth = corners.isEmpty();
    if (smooth)
      corners << 0;
    out.moveTo(pts[corners[0]]);
    for (int c = 0; c < corners.size(); ++c) {
      int from = corners[c], to = c + 1 < corners.size() ? corners[c + 1] : corners[0] + n;
      QVector<QPointF> part;
      for (int i = from; i <= to; ++i)
        part << pts[i % n];
      auto along = unit(pts[1] - pts[n - 1]), d = unit(part.last() - part.first());
      double off = smooth ? 1 : 0;
      for (auto q : part)
        off = qMax(off, std::fabs((q.x() - part[0].x()) * d.y() - (q.y() - part[0].y()) * d.x()));
      if (off < .02 && !d.isNull())
        out.lineTo(part.last());
      else
        fitCurve(out, part.constData(), int(part.size()), smooth ? along : unit(part[1] - part[0]), smooth ? -along : unit(part[part.size() - 2] - part.last()), error);
    }
    out.closeSubpath();
  }
  out.setFillRule(Qt::OddEvenFill);
  return out;
}
QPointF PaintCanvas::straight(QPointF at) {
  if (!shift) {
    locked = false;
    return at;
  }
  if (!locked) {
    locked = true;
    lockAt = trail.last();
    lockAlong = {};
  }
  auto d = at - lockAt;
  if (lockAlong.isNull()) {
    // The first few pixels choose one of eight directions.
    if (std::hypot(d.x(), d.y()) * scale() < 4)
      return lockAt;
    double turn = qRound(std::atan2(d.y(), d.x()) / (M_PI / 4)) * (M_PI / 4);
    lockAlong = {std::cos(turn), std::sin(turn)};
  }
  return lockAt + lockAlong * QPointF::dotProduct(d, lockAlong);
}
QPainterPath PaintCanvas::brushPath() const {
  double w = ui->brushSize->value();
  if (ui->nib == "round") {
    // The outline of a line through the trail, with few points.
    auto trail = stroke();
    QPainterPath out;
    if (auto box = QPolygonF(trail).boundingRect(); qMax(box.width(), box.height()) < .01) {
      out.addEllipse(trail.first(), w / 2, w / 2);
      return out;
    }
    QPainterPathStroker s;
    s.setWidth(w);
    s.setCapStyle(Qt::RoundCap);
    s.setJoinStyle(Qt::RoundJoin);
    s.setCurveThreshold(.05);
    auto line = curveThrough(trail, qMin(.8, 1.2 / scale()));
    out = s.createStroke(line);
    out.setFillRule(Qt::WindingFill);
    return out.simplified();
  }
  return ui->nib == "ribbon" ? flatNib(stroke(), w) : ui->nib == "box" ? squareSweep(stroke(), w) : stamps(stroke(), w, ui->nib);
}
QPainterPath PaintCanvas::rubPath() const {
  double w = ui->eraserSize->value();
  auto points = stroke();
  if (ui->squareEraser)
    return squareSweep(points, w);
  QPainterPath line;
  line.moveTo(points.first());
  for (auto &q : points)
    line.lineTo(q + QPointF(.001, 0));
  if (auto curve = mode == Draw ? QPainterPath() : curveThrough(points, qMin(.5, .8 / scale())); curve.elementCount() > 1)
    line = curve; // what is cut gets fewer points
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
    addX(0, -page.height() / 2., page.height() / 2.);
    addY(0, -page.width() / 2., page.width() / 2.);
  }
  if (on("pageEdges"))
    for (int s : {-1, 1}) {
      addX(s * page.width() / 2., -page.height() / 2., page.height() / 2.);
      addY(s * page.height() / 2., -page.width() / 2., page.width() / 2.);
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
  auto r = QRectF(a, a + d).normalized();
  if (tool == "line") {
    p.moveTo(a);
    p.lineTo(a + d);
  } else if (tool == "polygon") {
    int n = ui->sides->value();
    double inner = ui->spoke->value() / 100.;
    bool star = inner < 1;
    QPolygonF points;
    for (int k = 0; k < (star ? 2 * n : n); ++k) {
      double angle = (star ? k * M_PI : k * 2 * M_PI) / n - M_PI / 2, reach = star && k % 2 ? inner : 1;
      points << QPointF(std::cos(angle), std::sin(angle)) * reach;
    }
    // The drawn area is filled whatever the number of sides.
    auto box = points.boundingRect();
    for (auto &q : points)
      q = {r.x() + (q.x() - box.x()) / box.width() * r.width(), r.y() + (q.y() - box.y()) / box.height() * r.height()};
    p.addPolygon(points);
    p.closeSubpath();
  } else if (tool == "circle")
    p.addEllipse(r);
  else if (double round = qMin<double>(ui->corner->value(), qMin(r.width(), r.height()) / 2); round > 0)
    p.addRoundedRect(r, round, round);
  else
    p.addRect(r);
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
      ui->adopt(doc.items[i]);
    }
  } else if (tool == "reshape") {
    if (!pressPoint(pos) && !addPoint(start)) {
      int i = hit(start);
      if (i < 0) {
        if (!shift) {
          nodes.clear();
          selected.clear();
        }
        mode = Marquee;
      } else {
        if (!selected.contains(i)) {
          nodes.clear();
          selected = shift ? selected + QSet<int>{i} : QSet<int>{i};
        }
        mode = Move;
        ui->adopt(doc.items[i]);
      }
    }
  } else if (tool == "fill") {
    if (vector) {
      int i = hit(start);
      if (i >= 0 && doc.items[i].kind != VecItem::Raw) {
        for (int k : withGroup(i).size() > 1 ? QSet<int>{i} : QSet<int>{i})
          doc.items[k].fill = doc.items[k].kind == VecItem::Text ? QBrush(ui->fill) : ui->brush(false, doc.items[k].bounds());
        emitChange();
      }
    } else
      floodFill(toPixel(start).toPoint());
  } else if (tool == "text") {
    if (!hadEntry) {
      int i = vector ? hit(start) : -1;
      editText(start, i >= 0 && doc.items[i].kind == VecItem::Text ? i : -1);
    }
  } else if (tool == "pen") {
    mode = Draw;
    continued = lineEnd(start);
    trail = {continued.first >= 0 ? endPoint(continued) : start};
    last = start;
  } else {
    mode = Draw;
    trail = {start};
    locked = false;
    if (!vector && (tool == "brush" || tool == "eraser"))
      mouseMoveEvent(e);
  }
  update();
}
void PaintCanvas::mouseMoveEvent(QMouseEvent *e) {
  auto pos = e->position();
  auto p = toDoc(pos);
  shift = e->modifiers() & Qt::ShiftModifier;
  if (mode == None) {
    if (tool == "pen") {
      last = p;
      update();
    }
    setHover(pos);
    return;
  }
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
    if (!changed && e->modifiers() & Qt::AltModifier) {
      // The originals stay and copies are dragged.
      int id = 0;
      for (auto &i : before.items)
        for (int g : i.groups)
          id = qMax(id, g + 1);
      auto list = selected.values();
      std::sort(list.begin(), list.end());
      selected.clear();
      for (int i : list) {
        auto copy = before.items[i];
        for (int &g : copy.groups)
          g += id;
        before.items << copy;
        selected << int(before.items.size()) - 1;
      }
    }
    changed = true;
    doc = before;
    if (shift)
      std::fabs(d.x()) > std::fabs(d.y()) ? d.setY(0) : d.setX(0);
    else if (ui->snap && ui->snap->isChecked())
      d = snapped(d);
    for (int i : selected)
      doc.items[i].transform(QTransform::fromTranslate(d.x(), d.y()));
  } else if (mode == Scale) {
    changed = true;
    static const int fx[] = {1, 0, -1, -1, -1, 0, 1, 1}, fy[] = {1, 1, 1, 0, -1, -1, -1, 0};
    QPointF anchor(fx[handle] > 0 ? startBox.right() : fx[handle] < 0 ? startBox.left() : startBox.center().x(),
                   fy[handle] > 0 ? startBox.bottom() : fy[handle] < 0 ? startBox.top() : startBox.center().y());
    if (e->modifiers() & Qt::AltModifier) // both sides move
      anchor = startBox.center();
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
  } else if (mode == Node || mode == Lever) {
    auto d = p - start;
    if (!changed && std::hypot(d.x(), d.y()) * scale() < 2)
      return;
    changed = true;
    if (mode == Node && shift)
      std::fabs(d.x()) > std::fabs(d.y()) ? d.setY(0) : d.setX(0);
    movePoints(d, e->modifiers() & Qt::AltModifier);
  } else if (mode == FloatMove) {
    floatPos += p - last;
    last = p;
    changed = true;
  } else if (mode == Draw) {
    if (tool == "brush" || tool == "eraser")
      p = straight(p);
    if (QLineF(trail.last(), p).length() * scale() >= 2)
      trail << p;
    if (!vector) {
      image = beforeImage;
      QPainter g(&image);
      g.setRenderHint(QPainter::Antialiasing, tool != "eraser");
      g.translate(middle());
      g.scale(res, res);
      if (tool == "brush" || tool == "eraser") {
        if (tool == "eraser")
          g.setCompositionMode(QPainter::CompositionMode_Clear);
        g.setPen(QPen(ui->fill, (tool == "eraser" ? ui->eraserSize : ui->brushSize)->value(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        auto points = stroke();
        if (tool == "eraser" && ui->squareEraser)
          g.fillPath(rubPath(), Qt::transparent);
        else if (tool == "brush" && ui->nib == "shape") {
          g.setPen(QPen(ui->fill, 3 / scale(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
          g.drawPolygon(QPolygonF(trail));
        } else if (tool == "brush" && ui->nib != "round")
          g.fillPath(brushPath(), ui->fill);
        else if (points.size() == 1)
          g.drawPoint(points.first());
        else
          g.drawPolyline(points.constData(), int(points.size()));
      } else {
        auto path = shape(start, p, shift);
        auto box = path.boundingRect();
        bool line = tool == "line" || ui->hollow;
        g.setPen(line ? QPen(ui->brush(false, box), qMax(1, ui->width->value()), Qt::SolidLine, ui->cap, ui->join) : strokePen(box));
        g.setBrush(line ? QBrush(Qt::NoBrush) : ui->brush(false, box));
        g.drawPath(path);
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
  QTimer::singleShot(0, ui, [this] { ui->showOptions(); });
  auto p = toDoc(e->position());
  if (was == Marquee) {
    auto r = QRectF(start, p).normalized();
    if (vector) {
      if (r.width() * scale() > 3 || r.height() * scale() > 3)
        for (int i = 0; i < doc.items.size(); ++i) {
          auto &item = doc.items[i];
          if (item.hidden)
            continue;
          if (tool == "reshape") {
            if (item.kind != VecItem::Path)
              continue;
            auto all = strands(item.path);
            eachKnot(all, [&](Knot &k, int n, Strand &) {
              if (r.contains(k.at)) {
                nodes << qMakePair(i, n);
                selected << i;
              }
            });
          } else if (auto box = item.bounds(); r.contains(box) || (r.intersects(box) && item.outline().intersects(r)))
            selected += withGroup(i); // touching is enough
        }
    } else {
      auto px = QRectF(toPixel(r.topLeft()), toPixel(r.bottomRight())).toAlignedRect().intersected(image.rect());
      if (px.width() > 3 && px.height() > 3) {
        floating = image.copy(px);
        floatPos = (QPointF(px.topLeft()) - middle()) / res;
        QPainter g(&image);
        g.setCompositionMode(QPainter::CompositionMode_Clear);
        g.fillRect(px, Qt::transparent);
      }
    }
  } else if ((was == Move || was == Scale || was == Rotate || was == Node || was == Lever) && changed)
    emitChange();
  else if (was == Node && wasChosen) { // a plain click leaves only this point chosen
    if (shift)
      nodes.remove(held);
    else
      nodes = {held};
  }
  else if (was == Draw) {
    if (!vector) {
      if (tool == "brush" && ui->nib == "shape") {
        // The outline makes way for the shape.
        auto path = cleanShape(trail, scale());
        image = beforeImage;
        changed = !path.isEmpty();
        QPainter g(&image);
        g.setRenderHint(QPainter::Antialiasing);
        g.translate(middle());
        g.scale(res, res);
        g.fillPath(path, ui->fill);
      }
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
          edge.path = refit(ps.createStroke(i.path).simplified().subtracted(rub), .15);
          edge.fill = i.stroke.brush();
          edge.stroke = Qt::NoPen;
          i.stroke = Qt::NoPen;
          i.path = refit(i.path.subtracted(rub), .15);
          if (i.fill.style() != Qt::NoBrush && !i.path.isEmpty())
            next << i;
          if (!edge.path.isEmpty())
            next << edge;
          continue;
        }
        i.path = refit(i.path.subtracted(rub), .15);
        if (!i.path.isEmpty())
          next << i;
      }
      if (any) {
        doc.items = next;
        emitChange();
      }
    } else if (tool == "pen") {
      mode = Draw; // for the ends that count while drawing
      addLine(p);
      mode = None;
      continued = {-1, false};
    } else {
      VecItem i;
      if (tool == "brush" && ui->nib == "shape") {
        i.path = cleanShape(trail, scale());
        i.fill = ui->fill;
        if (i.path.isEmpty()) {
          update();
          return;
        }
      } else if (tool == "brush") {
        // The brush makes shapes. One that touches others of its colour joins them.
        i.path = brushPath();
        // A straight stroke already has few points.
        if (ui->nib != "round" || i.path.elementCount() > 20)
          i.path = refit(i.path.simplified(), qMin(.4, ui->brushSize->value() * .035));
        i.fill = ui->fill;
        QVector<int> gone;
        auto area = i.path.boundingRect();
        for (int k = int(doc.items.size()) - 1; k >= 0; --k) {
          auto &o = doc.items[k];
          bool same = o.kind == VecItem::Path && !o.hidden && o.groups.isEmpty() && o.stroke.style() == Qt::NoPen && o.fill == i.fill && o.opacity == 1 && o.blend.isEmpty() && o.path.elementCount() < 4000;
          if (!o.hidden && !o.bounds().intersects(area))
            continue;
          if (same && o.path.intersects(i.path)) {
            i.path = i.path.united(o.path);
            i.label = i.label.isEmpty() ? o.label : i.label;
            area = i.path.boundingRect();
            gone << k;
          } else if (!o.hidden)
            break; // what lies below something else stays below it
        }
        for (int k : gone)
          doc.items.remove(k);
        if (!gone.isEmpty()) // joining adds points where the shapes met
          i.path = refit(i.path.simplified(), .15);
      } else {
        i.path = shape(start, p, shift);
        if (QLineF(start, p).length() < 1) {
          update();
          return;
        }
        auto box = i.path.boundingRect();
        if (tool == "line")
          i.stroke = linePen(box);
        else {
          i.fill = ui->brush(false, box);
          i.stroke = strokePen(box);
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
  } else {
    auto d = wheelPixels(e);
    pan += e->modifiers() & Qt::ShiftModifier && !d.x() ? d.transposed() : d;
  }
  update();
}
void PaintCanvas::keyPressEvent(QKeyEvent *e) {
  auto nudge = [&](double x, double y) {
    if (!floating.isNull())
      floatPos += QPointF(x, y);
    else if (tool == "reshape" && !nodes.isEmpty()) {
      before = doc;
      mode = Node;
      movePoints({x, y}, false);
      mode = None;
      emitChange();
    } else if (!selected.isEmpty()) {
      for (int i : selected)
        doc.items[i].transform(QTransform::fromTranslate(x, y));
      emitChange();
    }
    update();
  };
  double far = e->modifiers() & Qt::ShiftModifier ? 10 : 1;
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
    nudge(-far, 0);
  else if (e->key() == Qt::Key_Right)
    nudge(far, 0);
  else if (e->key() == Qt::Key_Up)
    nudge(0, -far);
  else if (e->key() == Qt::Key_Down)
    nudge(0, far);
  else if (e->key() == Qt::Key_Escape) {
    finish();
    selected.clear();
    update();
  } else
    QWidget::keyPressEvent(e);
}

// ---------------------------------------------------------------- outline pen

QPointF PaintCanvas::endPoint(QPair<int, bool> end) const {
  auto &path = doc.items[end.first].path;
  return path.elementAt(end.second ? 0 : path.elementCount() - 1);
}
// The open line that ends at a place, and whether that is its first point.
QPair<int, bool> PaintCanvas::lineEnd(QPointF at) const {
  for (int i = int(doc.items.size()) - 1; i >= 0; --i) {
    auto &item = doc.items[i];
    if (item.kind != VecItem::Path || item.hidden || item.fill.style() != Qt::NoBrush || item.stroke.style() == Qt::NoPen || item.path.elementCount() < 2)
      continue;
    int parts = 0;
    for (int k = 0; k < item.path.elementCount(); ++k)
      parts += item.path.elementAt(k).isMoveTo();
    if (parts != 1 || QLineF(endPoint({i, true}), endPoint({i, false})).length() < 1e-3)
      continue;
    for (bool first : {true, false})
      if (QLineF(endPoint({i, first}), at).length() * scale() < 8 && !(mode == Draw && continued == qMakePair(i, first)))
        return {i, first};
  }
  return {-1, false};
}
// Whether a new line comes back to where it began.
bool PaintCanvas::trailCloses(QPointF at) const {
  if (mode != Draw || continued.first >= 0 || trail.size() < 4 || QLineF(trail.first(), at).length() * scale() >= 8)
    return false;
  auto box = QPolygonF(trail).boundingRect();
  return qMax(box.width(), box.height()) * scale() > 16;
}
void PaintCanvas::addLine(QPointF at) {
  auto end = lineEnd(at);
  bool closes = trailCloses(at);
  auto box = QPolygonF(trail).boundingRect();
  if (end.first < 0 && !closes && qMax(box.width(), box.height()) * scale() < 3)
    return; // only a click
  trail << (end.first >= 0 ? endPoint(end) : closes ? trail.first() : at);
  auto line = curveThrough(trail, qMax(.05, ui->smooth->value() * qMin(.35, .6 / scale())));
  if (line.elementCount() < 2)
    return;
  VecItem i;
  if (continued.first >= 0) {
    i = doc.items[continued.first];
    if (continued.second)
      i.path = i.path.toReversed();
    i.path.connectPath(line);
    closes = end.first == continued.first;
  } else {
    i.path = line;
    i.stroke = linePen(line.boundingRect());
  }
  if (!closes && end.first >= 0) {
    auto &other = doc.items[end.first].path;
    i.path.connectPath(end.second ? other : other.toReversed());
  }
  if (closes)
    i.path.closeSubpath();
  if (continued.first >= 0)
    doc.items[continued.first] = i;
  else
    doc.items << i;
  if (!closes && end.first >= 0)
    doc.items.remove(end.first);
  selected.clear();
  emitChange();
}
void PaintCanvas::mouseDoubleClickEvent(QMouseEvent *e) {
  auto pos = e->position();
  if (vector && tool == "reshape" && pressPoint(pos) && mode == Node) {
    // A second click on a point takes it away.
    mode = None;
    nodes = {held};
    removeSelected();
    return;
  }
  if (vector && tool == "select")
    if (int i = hit(toDoc(pos)); i >= 0) {
      auto kind = doc.items[i].kind;
      if (kind == VecItem::Text) {
        ui->setTool("text");
        editText(toDoc(pos), i);
        return;
      }
      if (kind == VecItem::Path) {
        ui->setTool("reshape");
        selected = {i};
        nodes.clear();
        mode = None;
        update();
        return;
      }
    }
  mousePressEvent(e);
}
void PaintCanvas::leaveEvent(QEvent *) {
  hover = -1;
  update();
}
void PaintCanvas::setHover(QPointF pos) {
  int now = -1;
  auto shape = tool == "text" ? Qt::IBeamCursor : Qt::CrossCursor;
  if (tool == "select" || tool == "reshape")
    shape = Qt::ArrowCursor;
  if (vector && (tool == "select" || tool == "reshape" || tool == "fill")) {
    now = hit(toDoc(pos));
    if (tool == "select") {
      if (auto box = selectionBox(); !box.isEmpty()) {
        auto h = handles(box);
        static const Qt::CursorShape shapes[] = {Qt::SizeFDiagCursor, Qt::SizeVerCursor, Qt::SizeBDiagCursor, Qt::SizeHorCursor, Qt::SizeFDiagCursor,
                                                 Qt::SizeVerCursor, Qt::SizeBDiagCursor, Qt::SizeHorCursor, Qt::PointingHandCursor};
        for (int i = 0; i < 9; ++i)
          if (QLineF(h[i], pos).length() < 9)
            shape = shapes[i];
      }
      if (shape == Qt::ArrowCursor && now >= 0)
        shape = Qt::SizeAllCursor;
    }
  }
  if (cursor().shape() != shape)
    setCursor(shape);
  if (now != hover) {
    hover = now;
    update();
  }
}
// ---------------------------------------------------------------- reshaping

bool PaintCanvas::pressPoint(QPointF pos) {
  auto v = view();
  double best = 9;
  int part = -1;
  QPair<int, int> found;
  auto near = [&](QPointF at, int what, int i, int n) {
    if (double d = QLineF(v.map(at), pos).length(); d < best) {
      best = d;
      part = what;
      found = {i, n};
    }
  };
  for (int i : selected) {
    if (i >= doc.items.size() || doc.items[i].kind != VecItem::Path)
      continue;
    auto all = strands(doc.items[i].path);
    eachKnot(all, [&](Knot &k, int n, Strand &) {
      near(k.at, 0, i, n);
      if (nodes.contains({i, n})) {
        if (k.in != k.at)
          near(k.in, 1, i, n);
        if (k.out != k.at)
          near(k.out, 2, i, n);
      }
    });
  }
  if (part < 0)
    return false;
  held = found;
  handle = part;
  mode = part ? Lever : Node;
  wasChosen = !part && nodes.contains(found);
  if (!part && !wasChosen) {
    if (!shift)
      nodes.clear();
    nodes << found;
  }
  return true;
}
// Moves the chosen points, or the held handle. The handle on the other side
// keeps in line with it unless the point was a corner.
void PaintCanvas::movePoints(QPointF by, bool alone) {
  doc = before;
  QSet<int> items;
  for (auto &n : mode == Lever ? QSet<QPair<int, int>>{held} : nodes)
    items << n.first;
  for (int i : items) {
    if (i >= doc.items.size())
      continue;
    auto &path = doc.items[i].path;
    auto all = strands(path);
    eachKnot(all, [&](Knot &k, int n, Strand &) {
      if (mode == Node) {
        if (nodes.contains({i, n})) {
          k.in += by;
          k.at += by;
          k.out += by;
        }
        return;
      }
      if (held != qMakePair(i, n))
        return;
      auto &end = handle == 1 ? k.in : k.out, &other = handle == 1 ? k.out : k.in;
      auto a = end - k.at, b = other - k.at;
      double la = std::hypot(a.x(), a.y()), lb = std::hypot(b.x(), b.y());
      bool smooth = lb > 0 && la > 0 && (a.x() * b.x() + a.y() * b.y()) / la / lb < -.995;
      end += by;
      auto now = end - k.at;
      if (double l = std::hypot(now.x(), now.y()); smooth && !alone && l > .01)
        other = k.at - now * (lb / l);
    });
    path = joined(all, path.fillRule());
  }
}

// Makes the chosen point, or every point of the shape, round or sharp.
void PaintCanvas::bend(bool curved) {
  bool any = false;
  for (int i : selected) {
    if (doc.items[i].kind != VecItem::Path)
      continue;
    bool some = std::any_of(nodes.begin(), nodes.end(), [&](auto &n) { return n.first == i; });
    if (!some && !nodes.isEmpty())
      continue;
    any = true;
    auto &path = doc.items[i].path;
    auto all = strands(path);
    int number = 0;
    for (auto &s : all) {
      auto old = s.knots;
      auto n = old.size();
      for (qsizetype k = 0; k < n; ++k, ++number) {
        if (some && !nodes.contains({i, number}))
          continue;
        auto &knot = s.knots[k];
        knot.in = knot.out = knot.at;
        if (!curved || n < 2)
          continue;
        auto a = k ? old[k - 1].at : s.closed ? old[n - 1].at : knot.at;
        auto b = k + 1 < n ? old[k + 1].at : s.closed ? old[0].at : knot.at;
        auto way = b - a;
        double l = std::hypot(way.x(), way.y());
        if (l < 1e-6)
          continue;
        way /= l;
        // A third of the way to each neighbour, along the line between them.
        if (a != knot.at)
          knot.in = knot.at - way * QLineF(a, knot.at).length() / 3;
        if (b != knot.at)
          knot.out = knot.at + way * QLineF(b, knot.at).length() / 3;
      }
    }
    path = joined(all, path.fillRule());
  }
  if (!any) {
    QMessageBox::information(this, T("Reshape"), T("Select a shape first."));
    return;
  }
  emitChange();
  update();
}
// A click on the edge of the selected shape adds a point there.
bool PaintCanvas::addPoint(QPointF at) {
  double best = 6 / scale(), when = 0;
  int item = -1, strand = -1;
  qsizetype after = 0;
  QVector<Strand> all;
  for (int which : selected) {
  if (doc.items[which].kind != VecItem::Path)
    continue;
  all = strands(doc.items[which].path);
  for (int i = 0; i < all.size(); ++i) {
    auto &s = all[i];
    for (qsizetype k = 0; k + (s.closed ? 0 : 1) < s.knots.size(); ++k) {
      auto &a = s.knots[k], &b = s.knots[(k + 1) % s.knots.size()];
      for (int step = 1; step < 48; ++step) {
        double t = step / 48., u = 1 - t;
        auto q = u * u * u * a.at + 3 * u * u * t * a.out + 3 * u * t * t * b.in + t * t * t * b.at;
        if (double d = QLineF(q, at).length(); d < best) {
          best = d;
          when = t;
          strand = i;
          after = k;
          item = which;
        }
      }
    }
  }
  }
  if (strand < 0)
    return false;
  all = strands(doc.items[item].path);
  auto &s = all[strand];
  auto &a = s.knots[after], &b = s.knots[(after + 1) % s.knots.size()];
  Knot fresh{at, at, at, -1};
  if (a.out != a.at || b.in != b.at) {
    auto mix = [&](QPointF x, QPointF y) { return x + (y - x) * when; };
    auto ab = mix(a.at, a.out), bc = mix(a.out, b.in), cd = mix(b.in, b.at), abc = mix(ab, bc), bcd = mix(bc, cd);
    a.out = ab;
    b.in = cd;
    fresh = {abc, mix(abc, bcd), bcd, -1};
  }
  s.knots.insert(after + 1, fresh);
  int number = int(after) + 1;
  for (int i = 0; i < strand; ++i)
    number += int(all[i].knots.size());
  auto &path = doc.items[item].path;
  path = joined(all, path.fillRule());
  held = {item, number};
  nodes = {held};
  handle = 0;
  wasChosen = false;
  mode = Node;
  before = doc;
  changed = true;
  return true;
}

// ---------------------------------------------------------------- actions

void PaintCanvas::combine(const QString &how) {
  outlineText(doc.items, selected);
  QList<int> list;
  for (int i : selected)
    if (doc.items[i].kind == VecItem::Path)
      list << i;
  std::sort(list.begin(), list.end());
  if (list.size() < 2) {
    QMessageBox::information(this, T("Combine shapes"), T("Select two or more shapes first."));
    return;
  }
  // The lowest shape gives the result its colours.
  auto base = doc.items[list[0]];
  auto area = [](const VecItem &i) { return i.fill.style() == Qt::NoBrush ? i.outline() : i.path; };
  auto path = area(base);
  for (int k = 1; k < list.size(); ++k) {
    auto o = area(doc.items[list[k]]);
    path = how == "merge" ? path.united(o) : how == "mask" ? path.intersected(o) : how == "subtract" ? path.subtracted(o)
                                                                                                    : path.united(o).subtracted(path.intersected(o));
  }
  if (base.fill.style() == Qt::NoBrush) {
    base.fill = base.stroke.brush();
    base.stroke = Qt::NoPen;
  }
  base.path = path;
  doc.items[list[0]] = base;
  for (int k = int(list.size()) - 1; k > 0; --k)
    doc.items.remove(list[k]);
  selected = {list[0]};
  if (path.isEmpty()) {
    doc.items.remove(list[0]);
    selected.clear();
  }
  emitChange();
  update();
}
void PaintCanvas::center() {
  if (selected.isEmpty())
    selectAll();
  auto c = selectionBox().center();
  for (int i : selected)
    doc.items[i].transform(QTransform::fromTranslate(-c.x(), -c.y()));
  if (!selected.isEmpty())
    emitChange();
  update();
}
void PaintCanvas::restroke() {
  bool any = false;
  for (int i : selected)
    if (auto &s = doc.items[i].stroke; doc.items[i].kind == VecItem::Path && s.style() != Qt::NoPen) {
      s.setJoinStyle(ui->join);
      s.setCapStyle(ui->cap);
      any = true;
    }
  if (any)
    emitChange();
  update();
}
bool PaintCanvas::hasText() const {
  return vector && std::any_of(selected.begin(), selected.end(), [&](int i) { return i < doc.items.size() && doc.items[i].kind == VecItem::Text; });
}
void PaintCanvas::restyleText() {
  if (entry && restyleEntry) { // still typing
    restyleEntry();
    entry->setFocus();
    return;
  }
  if (!hasText())
    return;
  for (int i : selected)
    if (auto &item = doc.items[i]; item.kind == VecItem::Text) {
      item.family = ui->family->currentData().toString();
      item.bold = ui->bold->isChecked();
      item.italic = ui->italic->isChecked();
      if (item.align != ui->align) {
        // The words stay where they are.
        double w = 0;
        for (auto &line : item.text.split('\n'))
          w = qMax(w, item.advance(line));
        item.matrix = QTransform::fromTranslate(w * (ui->align - item.align) / 2, 0) * item.matrix;
        item.align = ui->align;
      }
    }
  emitChange();
  update();
}
void PaintCanvas::blend(const QString &mode) {
  if (selected.isEmpty()) {
    QMessageBox::information(this, T("Blend mode"), T("Select something first."));
    return;
  }
  for (int i : selected)
    doc.items[i].blend = mode;
  emitChange();
  update();
}

void PaintCanvas::applyFill() {
  if (entry && restyleEntry)
    restyleEntry();
  if (selected.isEmpty() || !vector)
    return;
  for (int i : selected)
    if (doc.items[i].kind != VecItem::Raw)
      doc.items[i].fill = doc.items[i].kind == VecItem::Text ? QBrush(ui->fill) : ui->brush(false, doc.items[i].bounds());
  emitChange();
  update();
}
void PaintCanvas::applyStroke() {
  if (selected.isEmpty() || !vector)
    return;
  for (int i : selected)
    if (doc.items[i].kind == VecItem::Path)
      doc.items[i].stroke = strokePen(doc.items[i].path.boundingRect());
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
  if (tool == "reshape" && !nodes.isEmpty()) {
    QSet<int> empty;
    for (int i : selected) {
      if (doc.items[i].kind != VecItem::Path)
        continue;
      auto &path = doc.items[i].path;
      auto all = strands(path);
      int number = 0;
      QVector<Strand> left;
      for (auto &s : all) {
        QVector<Knot> keep;
        for (auto &k : s.knots)
          if (!nodes.contains({i, number++}))
            keep << k;
        s.knots = keep;
        if (keep.size() > 1)
          left << s;
      }
      if (left.isEmpty())
        empty << i;
      else
        path = joined(left, path.fillRule());
    }
    nodes.clear();
    if (empty.isEmpty()) {
      emitChange();
      update();
      return;
    }
    selected = empty; // nothing is left of these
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
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    img = img.flipped(horizontal ? Qt::Horizontal : Qt::Vertical);
#else
    img = img.mirrored(horizontal, !horizontal);
#endif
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
    image = QImage(page * int(res), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(middle());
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
  auto e = new QTextEdit(this);
  entry = e;
  editing = index;
  e->setPlaceholderText(T("Type text"));
  e->setAccessibleName(T("Text"));
  e->setAcceptRichText(false);
  e->setFrameStyle(QFrame::NoFrame);
  e->setLineWrapMode(QTextEdit::NoWrap);
  e->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  e->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  e->document()->setDocumentMargin(0);
  e->viewport()->setAutoFillBackground(false);
  VecItem now;
  now.kind = VecItem::Text;
  now.fontSize = 24;
  now.matrix = QTransform::fromTranslate(at.x(), at.y());
  if (index >= 0) {
    now = doc.items[index];
    ui->adopt(now);
  }
  // The field stands where the words will be and follows the chosen style.
  auto settle = [this, e, now] {
    auto item = now;
    item.family = ui->family->currentData().toString();
    item.bold = ui->bold->isChecked();
    item.italic = ui->italic->isChecked();
    item.align = ui->align;
    double size = std::sqrt(std::fabs(item.matrix.determinant())) * scale();
    auto font = item.font();
    font.setPixelSize(qMax(4, int(std::round(item.fontSize * size))));
    QSignalBlocker quiet(e);
    e->setFont(font);
    auto color = ui->fill;
    if (color.alpha() < 40)
      color.setAlpha(255);
    QStringList families = font.families();
    e->setStyleSheet(QString("QTextEdit{background:transparent;color:%1;border:0;padding:0;font-family:\"%2\";font-size:%3px;font-weight:%4;font-style:%5;}")
                         .arg(color.name(QColor::HexArgb), families.join("\",\"")).arg(font.pixelSize())
                         .arg(item.bold ? "bold" : "normal", item.italic ? "italic" : "normal"));
    QTextCursor all(e->document());
    all.select(QTextCursor::Document);
    QTextBlockFormat lines;
    lines.setLineHeight(item.lineHeight() * size, QTextBlockFormat::FixedHeight);
    lines.setAlignment(item.align == 1 ? Qt::AlignHCenter : item.align ? Qt::AlignRight : Qt::AlignLeft);
    all.mergeBlockFormat(lines);
    QFontMetricsF fm(font);
    double wide = fm.horizontalAdvance(e->placeholderText());
    if (!e->toPlainText().isEmpty()) {
      wide = 0;
      for (auto &line : e->toPlainText().split('\n'))
        wide = qMax(wide, fm.horizontalAdvance(line));
    }
    wide += 14;
    auto s = view().map(item.matrix.map(QPointF()));
    // A line of fixed height keeps its letters at the bottom.
    double top = s.y() - (item.lineHeight() * size - fm.descent()), left = s.x() - (item.align == 1 ? wide / 2 : item.align ? wide - 2 : 2);
    e->setGeometry(int(std::round(left)), int(std::round(top)), int(wide) + 4, int(item.lineHeight() * size * e->document()->blockCount() + fm.descent()) + 2);
  };
  restyleEntry = settle;
  if (index >= 0)
    e->setPlainText(now.text);
  settle();
  e->selectAll();
  e->installEventFilter(this);
  connect(e, &QTextEdit::textChanged, this, settle);
  finishEntry = [this, e, now, index] {
    auto text = e->toPlainText();
    editing = -1;
    restyleEntry = nullptr;
    auto i = now;
    i.text = text;
    i.family = ui->family->currentData().toString();
    i.bold = ui->bold->isChecked();
    i.italic = ui->italic->isChecked();
    i.align = ui->align;
    if (index < 0)
      i.fill = ui->fill;
    if (index >= 0 ? index >= doc.items.size() : text.trimmed().isEmpty())
      return;
    if (index >= 0) {
      auto &old = doc.items[index];
      if (i.text == old.text && i.family == old.family && i.bold == old.bold && i.italic == old.italic && i.align == old.align)
        return;
      if (text.trimmed().isEmpty()) {
        doc.items.remove(index);
        selected.clear();
      } else {
        i.fill = old.fill;
        old = i;
      }
    } else if (vector) {
      doc.items << i;
      selected = {int(doc.items.size()) - 1};
    } else {
      QPainter p(&image);
      p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
      p.translate(middle());
      p.scale(res, res);
      i.paint(p);
    }
    emitChange();
    update();
  };
  e->show();
  e->setFocus();
  update();
}
bool PaintCanvas::eventFilter(QObject *o, QEvent *e) {
  if (o == entry && e->type() == QEvent::KeyPress) {
    auto k = static_cast<QKeyEvent *>(e);
    if (k->key() == Qt::Key_Escape || ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) && k->modifiers() & Qt::ControlModifier)) {
      QTimer::singleShot(0, this, [this] { finish(); });
      return true;
    }
  }
  return QWidget::eventFilter(o, e);
}

static const Korean texts{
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
