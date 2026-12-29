#include "ui/ui.h"
#include "base/addons.h"
#include "ui/okhsl.h"
#include <cmath>

static void checkers(QPainter &p, const QRectF &r) {
  QPixmap tile(10, 10);
  tile.fill(Qt::white);
  QPainter t(&tile);
  t.fillRect(0, 0, 5, 5, QColor("#c4c9d4"));
  t.fillRect(5, 5, 5, 5, QColor("#c4c9d4"));
  t.end();
  p.drawTiledPixmap(r, tile);
}
QPixmap colorSample(QColor c, QSize size, bool none) {
  QPixmap pm(size * 2);
  pm.fill(Qt::white);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  if (none) {
    p.setPen(QPen(QColor("#ff3355"), 5));
    p.drawLine(4, pm.height() - 4, pm.width() - 4, 4);
  } else {
    if (c.alpha() < 255)
      checkers(p, pm.rect());
    p.fillRect(pm.rect(), c);
  }
  p.end();
  pm.setDevicePixelRatio(2);
  return pm;
}
QPixmap gradientSample(int kind, QColor a, QColor b, QSize size) {
  if (!kind)
    return colorSample(a, size, !a.alpha());
  QPixmap pm(size * 2);
  pm.fill(Qt::white);
  QPainter p(&pm);
  QRectF r(pm.rect());
  if (a.alpha() < 255 || b.alpha() < 255)
    checkers(p, r);
  QGradientStops stops{{0, a}, {1, b}};
  if (kind == 3) {
    QRadialGradient g(r.center(), r.width() / 2);
    g.setStops(stops);
    g.setInterpolationMode(QGradient::ComponentInterpolation); // as browsers do
    p.fillRect(r, g);
  } else {
    QLinearGradient g(r.topLeft(), kind == 1 ? r.topRight() : r.bottomLeft());
    g.setStops(stops);
    g.setInterpolationMode(QGradient::ComponentInterpolation); // as browsers do
    p.fillRect(r, g);
  }
  p.end();
  pm.setDevicePixelRatio(2);
  return pm;
}
ColorPicker::ColorPicker(QWidget *parent) : QFrame(parent, Qt::Popup) {
  setMouseTracking(true);
  auto styles = new QButtonGroup(this);
  const char *tips[] = {"Solid", "Left to right", "Top to bottom", "From the center"};
  for (int i = 0; i < 4; ++i) {
    auto b = kinds[size_t(i)] = new QToolButton(this);
    b->setCheckable(true);
    b->setGeometry(51 + i * 43, 9, 38, 32);
    b->setIconSize({24, 20});
    b->setIcon(gradientSample(i, theme().dark ? QColor("#ffffff") : QColor("#575e75"), QColor(theme().dark ? "#4a4a4a" : "#e6e8ee"), {24, 20}));
    b->setToolTip(T(tips[i]));
    b->setAccessibleName(T(tips[i]));
    b->setFocusPolicy(Qt::NoFocus);
    styles->addButton(b);
    connect(b, &QToolButton::clicked, this, [this, i] {
      kind = i;
      if (kind && !two[0].alpha())
        two[0] = QColor("#9966ff");
      if (kind && two[1] == two[0])
        two[1] = two[0] == QColor(Qt::white) ? Qt::black : Qt::white;
      side = 0;
      take(two[0]);
      arrange();
      update();
      emit pairPicked(kind, two[0], two[1]);
    });
  }
  auto group = new QButtonGroup(this);
  int x = 14;
  for (int i = 0; i < 3; ++i) {
    auto b = systems[size_t(i)] = new QToolButton(this);
    b->setText(QStringList{"HSB", "RGB", "OKHSL"}[i]);
    b->setCheckable(true);
    b->setGeometry(x, 12, i == 2 ? 88 : 56, 24);
    b->setFocusPolicy(Qt::NoFocus);
    b->setStyleSheet("font-weight:bold;padding:0;");
    x += b->width() + 4;
    group->addButton(b);
    connect(b, &QToolButton::clicked, this, [this, i] {
      auto c = color();
      system = i;
      QSettings("OctoWarp", "OctoWarp").setValue("colorSystem", i);
      take(c);
      arrange();
      update();
    });
  }
  const QString field = "border-radius:4px;padding:0 4px;min-height:20px;font-weight:normal;";
  for (int i = 0; i < 4; ++i) {
    auto s = fields[size_t(i)] = new QSpinBox(this);
    s->setButtonSymbols(QAbstractSpinBox::NoButtons);
    s->setStyleSheet(field);
    s->setAlignment(Qt::AlignRight);
    s->setGeometry(212, 44 + i * 46, 44, 22);
    connect(s, &QSpinBox::valueChanged, this, [this, i](int n) {
      (i == 3 ? opacity : value[size_t(i)]) = double(n) / fields[size_t(i)]->maximum();
      changed();
    });
  }
  hex = new QLineEdit(this);
  hex->setMaxLength(9);
  hex->setStyleSheet(field);
  hex->setAccessibleName(T("Hex color"));
  hex->setToolTip(T("Hex color"));
  connect(hex, &QLineEdit::textEdited, this, [this](QString s) {
    if (!s.startsWith('#'))
      s.prepend('#');
    static const QRegularExpression full("^#([0-9a-fA-F]{3}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$");
    if (!full.match(s).hasMatch())
      return;
    // The last two of eight digits are the opacity, as on the web.
    QColor c(s.left(s.size() == 9 ? 7 : -1));
    c.setAlphaF(alpha && s.size() == 9 ? float(s.right(2).toInt(nullptr, 16)) / 255 : alpha ? float(opacity) : 1.f);
    auto text = hex->text();
    take(c);
    hex->setText(text);
    used = true;
    update();
    tell();
  });
  connect(hex, &QLineEdit::returnPressed, this, &QWidget::hide);
  auto button = [this](const QString &art, const QString &tip) {
    auto b = new QToolButton(this);
    b->setIconSize({18, 18});
    b->setIcon(icon(art));
    b->setToolTip(tip);
    b->setAccessibleName(tip);
    b->setFocusPolicy(Qt::NoFocus);
    return b;
  };
  dropper = button("eyedropper", T("Eyedropper"));
  dropper->setCheckable(true);
  connect(dropper, &QToolButton::clicked, this, [this] {
    sampling = dropper->isChecked();
    update();
  });
  clear = button("nocolor", T("No color"));
  connect(clear, &QToolButton::clicked, this, [this] {
    if (pairs) {
      two[size_t(side)] = QColor(0, 0, 0, 0);
      emit pairPicked(kind, two[0], two[1]);
      update();
    } else
      emit picked(QColor(0, 0, 0, 0));
    if (!pairs || !kind)
      hide();
  });
  swap = button("swap", T("Swap colors"));
  swap->setGeometry(121, 53, 28, 28);
  connect(swap, &QToolButton::clicked, this, [this] {
    std::swap(two[0], two[1]);
    setSide(side);
    emit pairPicked(kind, two[0], two[1]);
  });
}
void ColorPicker::open(QColor c, const QPoint &global, bool allowNone, bool allowAlpha) {
  pairs = false;
  start(c, global, allowNone, allowAlpha);
}
void ColorPicker::openPair(int style, QColor a, QColor b, const QPoint &global) {
  pairs = true;
  kind = style;
  side = 0;
  two = {a, b};
  start(a, global, true, true);
}
void ColorPicker::setSide(int i) {
  side = i;
  auto c = two[size_t(i)];
  if (!c.alpha())
    c.setAlpha(255);
  before = c;
  take(c);
  update();
}
void ColorPicker::tell() {
  if (!pairs) {
    emit picked(color());
    return;
  }
  two[size_t(side)] = color();
  emit pairPicked(kind, two[0], two[1]);
}
void ColorPicker::arrange() {
  int h = head();
  for (int i = 0; i < 4; ++i) {
    kinds[size_t(i)]->setVisible(pairs);
    kinds[size_t(i)]->setChecked(i == kind);
    fields[size_t(i)]->move(212, flat() && (i == 1 || i == 2) ? rowTop(1) + 20 + (i - 1) * 52 : rowTop(i) - 2);
    if (i < 3)
      systems[size_t(i)]->move(systems[size_t(i)]->x(), h + 12);
  }
  swap->setVisible(pairs && kind);
  hex->setGeometry(56, below() + 12, 86, 24);
  dropper->setGeometry(150, below() + 11, 28, 28);
  clear->setGeometry(182, below() + 11, 28, 28);
  setFixedSize(270, below() + 48 + (recent.isEmpty() ? 4 : 32));
  QPoint at = anchor;
  if (auto area = QGuiApplication::screenAt(anchor)) {
    auto r = area->availableGeometry();
    at.setX(qBound(r.left(), at.x(), qMax(r.left(), r.right() - width())));
    at.setY(qBound(r.top(), at.y(), qMax(r.top(), r.bottom() - height())));
  }
  move(at);
}
void ColorPicker::start(QColor c, const QPoint &global, bool allowNone, bool allowAlpha) {
  QSettings kept("OctoWarp", "OctoWarp");
  system = qBound(0, kept.value("colorSystem", 0).toInt(), 2);
  recent = kept.value("recentColors").toStringList().mid(0, 10);
  none = allowNone;
  alpha = allowAlpha;
  square = addonOn("2d-color-picker");
  sampling = used = false;
  unsetCursor();
  c = c.isValid() ? c : QColor("#9966ff");
  if (!alpha || !c.alpha()) // choosing a colour after "none" should show it
    c.setAlpha(255);
  before = c;
  fields[3]->setVisible(alpha);
  clear->setVisible(none);
  dropper->setVisible(bool(sampler));
  dropper->setChecked(false);
  value = {0, 1, 1};
  take(c);
  anchor = global;
  arrange();
  show();
}
QColor ColorPicker::mixed(const std::array<double, 3> &v) const {
  if (system == Rgb)
    return QColor::fromRgbF(float(v[0]), float(v[1]), float(v[2]));
  if (system == Okhsl)
    return okhsl::toColor(v[0], v[1], v[2]);
  return QColor::fromHsvF(float(qMin(v[0], .9999)), float(v[1]), float(v[2])).toRgb();
}
QColor ColorPicker::color() const {
  auto c = mixed(value);
  c.setAlphaF(alpha ? float(opacity) : 1.f);
  return c;
}
void ColorPicker::take(QColor c) {
  c = c.toRgb();
  opacity = c.alphaF();
  // Greys have no hue of their own and keep the one that was set.
  double hue = system == Rgb ? 0 : value[0];
  if (system == Rgb)
    value = {c.redF(), c.greenF(), c.blueF()};
  else if (system == Okhsl) {
    auto t = okhsl::fromColor(c, hue);
    value = {t.a, t.b, t.c};
  } else {
    float h, s, v;
    c.getHsvF(&h, &s, &v);
    value = {h < 0 ? hue : h, s, v};
  }
  show_();
}
void ColorPicker::show_() {
  systems[size_t(system)]->setChecked(true);
  for (int i = 0; i < 4; ++i) {
    auto s = fields[size_t(i)];
    QSignalBlocker quiet(s);
    s->setRange(0, i == 3 ? 100 : system == Rgb ? 255 : system == Okhsl && !i ? 360 : 100);
    s->setValue(qRound((i == 3 ? opacity : value[size_t(i)]) * s->maximum()));
  }
  auto c = color();
  auto text = c.name();
  if (c.alpha() < 255)
    text += QString("%1").arg(c.alpha(), 2, 16, QChar('0'));
  if (hex->text().compare(text, Qt::CaseInsensitive))
    hex->setText(text);
}
void ColorPicker::changed() {
  used = true;
  show_();
  update();
  tell();
}
void ColorPicker::paintEvent(QPaintEvent *) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  p.fillRect(rect(), theme().panel);
  p.setPen(theme().border);
  p.setBrush(Qt::NoBrush);
  p.drawRect(rect().adjusted(0, 0, -1, -1));
  const QStringList names = QStringList{system == Rgb ? "Red" : system == Okhsl ? "Hue" : "Color", system == Rgb ? "Green" : "Saturation",
                                        system == Rgb ? "Blue" : system == Okhsl ? "Lightness" : "Brightness", "Opacity"};
  if (pairs)
    p.drawLine(1, head() - 1, width() - 2, head() - 1);
  for (int i = 0; pairs && kind && i < 2; ++i) {
    QRectF r = sideAt(i);
    p.setPen(Qt::NoPen);
    if (i == side) {
      p.setBrush(theme().accent);
      p.drawRoundedRect(r.adjusted(-3, -3, 3, 3), 7, 7);
    }
    QPainterPath round;
    round.addRoundedRect(r, 5, 5);
    p.save();
    p.setClipPath(round);
    p.drawPixmap(r, colorSample(two[size_t(i)], r.size().toSize(), !two[size_t(i)].alpha()), QRectF());
    p.restore();
    p.setBrush(Qt::NoBrush);
    p.setPen(theme().border);
    p.drawPath(round);
  }
  p.setFont(blockFont(12, QFont::Bold));
  for (int i = 0; i < rows(); ++i) {
    int y = rowTop(i);
    p.setPen(theme().text);
    if (flat() && (i == 1 || i == 2)) { // beside the square
      p.setFont(blockFont(10, QFont::Bold));
      p.drawText(QRect(208, rowTop(1) + (i - 1) * 52, 60, 18), Qt::AlignVCenter, T(names[i]));
      p.setFont(blockFont(12, QFont::Bold));
      continue;
    }
    p.drawText(QRect(16, y, 170, 18), Qt::AlignVCenter, T(names[i]));
    QLinearGradient g(23, 0, 247, 0);
    for (int k = 0; k <= 24; ++k) {
      double f = k / 24.;
      auto c = mixed(value);
      if (i == 3)
        c.setAlphaF(float(f));
      else {
        auto v = value;
        v[size_t(i)] = f;
        c = mixed(v);
      }
      g.setColorAt(f, c);
    }
    QRectF track(14, y + 23, 242, 16);
    if (i == 3) {
      QPainterPath round;
      round.addRoundedRect(track, 8, 8);
      p.save();
      p.setClipPath(round);
      checkers(p, track);
      p.restore();
    }
    p.setPen(QPen(QColor(128, 128, 128, 90), 1));
    p.setBrush(g);
    p.drawRoundedRect(track, 8, 8);
    double at = 23 + (i == 3 ? opacity : value[size_t(i)]) * 224;
    p.setBrush(Qt::white);
    p.setPen(QPen(QColor(0, 0, 0, 90), 1));
    p.drawEllipse(QPointF(at, y + 31), 10, 10);
    p.setPen(Qt::NoPen);
    p.setBrush(i == 3 ? mixed(value) : color());
    p.drawEllipse(QPointF(at, y + 31), 6.5, 6.5);
  }
  if (flat()) {
    QRectF r = squareAt();
    QImage field(47, 35, QImage::Format_RGB32);
    for (int j = 0; j < field.height(); ++j)
      for (int i = 0; i < field.width(); ++i)
        field.setPixel(i, j, mixed({value[0], i / double(field.width() - 1), 1 - j / double(field.height() - 1)}).rgb());
    QPainterPath round;
    round.addRoundedRect(r, 6, 6);
    p.save();
    p.setClipPath(round);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(r, field, QRectF(.5, .5, field.width() - 1, field.height() - 1));
    p.restore();
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(128, 128, 128, 90), 1));
    p.drawPath(round);
    QPointF at(r.left() + value[1] * r.width(), r.bottom() - value[2] * r.height());
    p.setBrush(mixed(value));
    p.setPen(QPen(QColor(0, 0, 0, 120), 1));
    p.drawEllipse(at, 9, 9);
    p.setPen(QPen(Qt::white, 2.5));
    p.drawEllipse(at, 7, 7);
  }
  int y = below();
  p.setPen(theme().border);
  p.drawLine(1, y + 4, width() - 2, y + 4);
  // The colour now, next to the one it was.
  QRectF box(14, y + 12, 34, 24);
  checkers(p, box);
  p.fillRect(QRectF(box.x(), box.y(), 17, 24), before);
  p.fillRect(QRectF(box.x() + 17, box.y(), 17, 24), color());
  p.setBrush(Qt::NoBrush);
  p.drawRect(box);
  if (sampling) {
    p.setPen(theme().text);
    p.setFont(blockFont(10));
    p.drawText(QRect(none ? 212 : 182, y + 10, 56, 30), Qt::AlignVCenter | Qt::TextWordWrap, T("Click the stage"));
  }
  for (int i = 0; i < recent.size(); ++i) {
    auto r = recentAt(i);
    QColor c(recent[i]);
    if (c.alpha() < 255)
      checkers(p, r);
    p.setBrush(c);
    p.setPen(theme().border);
    p.drawRect(r);
  }
}
void ColorPicker::apply(QPoint pt, bool oneWay) {
  if (active < 0)
    return;
  if (active == 4) {
    QRectF r = squareAt();
    double x = qBound(0., (pt.x() - r.left()) / r.width(), 1.), y = qBound(0., (r.bottom() - pt.y()) / r.height(), 1.);
    if (oneWay) // only the value that changed more
      (std::fabs(x - pressed[1]) * r.width() > std::fabs(y - pressed[2]) * r.height() ? y = pressed[2] : x = pressed[1]);
    value[1] = x;
    value[2] = y;
    changed();
    return;
  }
  (active == 3 ? opacity : value[size_t(active)]) = qBound(0., (pt.x() - 23) / 224., 1.);
  changed();
}
void ColorPicker::mousePressEvent(QMouseEvent *e) {
  auto pt = e->pos();
  if (sampling) {
    sampling = false;
    unsetCursor();
    dropper->setChecked(false);
    auto c = sampler ? sampler(e->globalPosition().toPoint()) : QColor();
    if (c.isValid()) {
      take(c);
      changed();
      hide();
    } else
      update();
    return;
  }
  if (!rect().contains(pt)) {
    hide();
    return;
  }
  active = -1;
  for (int i = 0; pairs && kind && i < 2; ++i)
    if (sideAt(i).contains(pt)) {
      setSide(i);
      return;
    }
  for (int i = 0; i < rows(); ++i)
    if (!(flat() && (i == 1 || i == 2)) && QRect(8, rowTop(i) + 18, 254, 28).contains(pt))
      active = i;
  if (flat() && squareAt().adjusted(-6, -4, 5, 4).contains(pt))
    active = 4;
  pressed = value;
  for (int i = 0; i < recent.size(); ++i)
    if (recentAt(i).contains(pt)) {
      take(QColor(recent[i]));
      changed();
    }
  if (QRect(14, below() + 12, 17, 24).contains(pt)) {
    take(before);
    changed();
  }
  apply(pt);
}
void ColorPicker::mouseMoveEvent(QMouseEvent *e) {
  if (sampling) { // the cursor shows the color that a click would take
    auto c = sampler ? sampler(e->globalPosition().toPoint()) : QColor();
    QPixmap art(48, 48);
    art.fill(Qt::transparent);
    QPainter p(&art);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(Qt::black, 1.5));
    p.drawLine(1, 7, 13, 7);
    p.drawLine(7, 1, 7, 13);
    p.setPen(QPen(Qt::white, 3));
    p.setBrush(c.isValid() ? c : QColor(128, 128, 128));
    p.drawEllipse(QPointF(30, 30), 14, 14);
    p.setPen(QPen(Qt::black, 1));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(30, 30), 15.5, 15.5);
    setCursor(QCursor(art, 7, 7));
    return;
  }
  if (e->buttons() & Qt::LeftButton)
    apply(e->pos(), e->modifiers() & Qt::ShiftModifier);
}
void ColorPicker::mouseReleaseEvent(QMouseEvent *) { active = -1; }
void ColorPicker::keyPressEvent(QKeyEvent *e) {
  if (e->key() == Qt::Key_Escape || e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
    hide();
}
void ColorPicker::hideEvent(QHideEvent *) {
  active = -1;
  if (!std::exchange(used, false))
    return;
  auto c = color();
  auto name = c.name(c.alpha() < 255 ? QColor::HexArgb : QColor::HexRgb);
  recent.removeAll(name);
  recent.prepend(name);
  QSettings("OctoWarp", "OctoWarp").setValue("recentColors", recent.mid(0, 10));
}
