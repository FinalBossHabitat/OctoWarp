#include "editor/tilelist.h"
#include "base/addons.h"
#include <cmath>

static const Korean texts{{"Nothing found", "찾은 것이 없습니다"}};
static constexpr int gap = 8;
// Scroll areas paint their contents with the palette's background otherwise.
void fillArea(QScrollArea *area, QWidget *w) {
  area->setWidgetResizable(true);
  area->setWidget(w);
  w->setAutoFillBackground(false);
  area->viewport()->setAutoFillBackground(false);
}
TileList::TileList(QSize t, QWidget *parent) : QWidget(parent), tile(t) {
  setMouseTracking(true);
  setFocusPolicy(Qt::ClickFocus);
  auto p = QSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
  p.setHeightForWidth(true);
  setSizePolicy(p);
}
int TileList::columns(int w) const { return qMax(1, (w - gap) / (tile.width() + gap)); }
int TileList::heightForWidth(int w) const {
  int c = columns(w);
  return gap + int((cells.size() + c - 1) / c) * (tile.height() + gap);
}
void TileList::arrange() {
  cells.clear();
  where.fill(-1, tiles.size());
  auto put = [&](int i, const QString &folder = {}) {
    where[i] = int(cells.size());
    cells << Cell{i, folder};
  };
  auto folderOf = [&](int i) { return folders ? tiles[i].name.section("//", 0, -2) : QString(); };
  QSet<QString> done;
  for (int i = 0; i < tiles.size(); ++i) {
    if (!filter.isEmpty()) { // whatever folder they are in
      if (tiles[i].name.contains(filter, Qt::CaseInsensitive))
        put(i);
      continue;
    }
    auto f = folderOf(i);
    if (f.isEmpty()) {
      put(i);
      continue;
    }
    if (done.contains(f))
      continue;
    done << f;
    int head = int(cells.size());
    cells << Cell{-1, f};
    for (int k = i; k < tiles.size(); ++k)
      if (folderOf(k) == f) {
        ++cells[head].count;
        if (open.contains(f))
          put(k, f);
      }
  }
  updateGeometry();
  setMinimumHeight(heightForWidth(width()));
  update();
}
QStringList TileList::folderNames() const {
  QStringList out;
  for (auto &c : cells)
    if (c.tile < 0)
      out << c.folder;
  return out;
}
QRect TileList::cellRect(int i) const {
  int c = columns(width());
  int x = c == 1 ? (width() - tile.width()) / 2 : gap;
  return QRect(QPoint(x + i % c * (tile.width() + gap), gap + i / c * (tile.height() + gap)), tile);
}
QRect TileList::rectOf(int i) const { return where.value(i, -1) < 0 ? QRect() : cellRect(where[i]); }
QRect TileList::bin(int i) const {
  auto r = rectOf(i);
  return r.isNull() ? QRect() : QRect(r.right() - 14, r.top() - 6, 22, 22);
}
int TileList::tileAt(QPoint p) const {
  for (int i = 0; i < tiles.size(); ++i)
    if (rectOf(i).contains(p) || (canRemove && i == selected && bin(i).contains(p)))
      return i;
  return -1;
}
QString TileList::folderAt(QPoint p) const {
  for (int i = 0; i < cells.size(); ++i)
    if (cells[i].tile < 0 && cellRect(i).contains(p))
      return cells[i].folder;
  return {};
}
void TileList::setFilter(const QString &words) {
  filter = words.trimmed();
  arrange();
}
QLineEdit *TileList::addSearch() {
  search = new QLineEdit;
  search->setObjectName("find");
  search->setClearButtonEnabled(true);
  connect(search, &QLineEdit::textChanged, this, &TileList::setFilter);
  makePiece(search, "search-sprites");
  return search;
}
void TileList::setSearchName(const QString &name) {
  search->setPlaceholderText(name);
  search->setAccessibleName(name);
}
void TileList::showSearch() {
  // A few tiles are found at a glance.
  if (search)
    search->setVisible(pieceShown("search-sprites") && (arranging() || tiles.size() >= 8 || !filter.isEmpty()));
}
void TileList::setTiles(const QVector<Tile> &t, int s) {
  bool more = t.size() > tiles.size();
  tiles = t;
  selected = s;
  if (more && search && !filter.isEmpty())
    search->clear(); // what is new should be seen
  arrange();
  showSearch();
}
void TileList::resizeEvent(QResizeEvent *) { setMinimumHeight(heightForWidth(width())); }
void TileList::paintEvent(QPaintEvent *e) {
  QPainter p(this);
  p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  auto &t = theme();
  auto draw = [&](int i, QRect box) {
    auto &d = tiles[i];
    if (d.fill)
      std::exchange(d.fill, nullptr)(d);
    auto r = QRectF(box);
    bool on = i == selected;
    QPainterPath shape;
    shape.addRoundedRect(r.adjusted(1, 1, -1, -1), 7, 7);
    p.fillPath(shape, i == marked ? QColor(t.accent.red(), t.accent.green(), t.accent.blue(), 90) : t.panel);
    p.save();
    p.setClipPath(shape);
    int text = d.detail.isEmpty() ? 18 : 30;
    if (!d.art.isNull()) {
      auto room = r.adjusted(5, 5, -5, -text - 2);
      auto s = QSizeF(d.art.size()) / d.art.devicePixelRatio();
      s.scale(room.size(), Qt::KeepAspectRatio);
      p.drawPixmap(QRectF(room.center() - QPointF(s.width(), s.height()) / 2, s), d.art, QRectF(d.art.rect()));
    }
    auto strip = QRectF(r.left(), r.bottom() - text, r.width(), text);
    if (on)
      p.fillRect(strip, t.accent);
    p.setPen(on ? QColor(Qt::white) : t.text);
    p.setFont(blockFont(10, QFont::Medium));
    auto line = strip.adjusted(5, 0, -5, 0);
    line.setHeight(d.detail.isEmpty() ? text : 17);
    p.drawText(line, Qt::AlignCenter, p.fontMetrics().elidedText(folders ? d.name.section("//", -1) : d.name, Qt::ElideRight, int(line.width())));
    if (!d.detail.isEmpty()) {
      p.setFont(blockFont(9));
      p.setOpacity(.8);
      p.drawText(strip.adjusted(4, 14, -4, -1), Qt::AlignCenter, d.detail);
      p.setOpacity(1);
    }
    if (d.number) {
      p.setFont(blockFont(10));
      p.setPen(t.text);
      p.drawText(QRectF(r.left() + 6, r.top() + 4, 30, 14), Qt::AlignLeft, QString::number(i + 1));
    }
    p.restore();
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(on || i == hover ? t.accent : t.border, on ? 2 : 1));
    p.drawPath(shape);
  };
  for (int i = 0; i < cells.size(); ++i) {
    auto &c = cells[i];
    auto r = QRectF(cellRect(i));
    if (!r.adjusted(-12, -12, 12, 12).intersects(e->rect()))
      continue;
    if (!c.folder.isEmpty()) {
      auto tint = t.accent;
      tint.setAlpha(c.tile < 0 ? 55 : 28);
      p.setPen(Qt::NoPen);
      p.setBrush(tint);
      p.drawRoundedRect(r.adjusted(-3, -3, 3, 3), 8, 8);
    }
    if (c.tile >= 0) {
      if (!(dragging && c.tile == pressed))
        draw(c.tile, cellRect(i));
      continue;
    }
    bool holds = selected >= 0 && selected < tiles.size() && where[selected] < 0 && tiles[selected].name.section("//", 0, -2) == c.folder;
    p.setBrush(t.panel);
    p.setPen(QPen(holds ? t.accent : t.border, holds ? 2 : 1));
    p.drawRoundedRect(r.adjusted(1, 1, -1, -1), 7, 7);
    double side = qMin(r.width(), r.height()) * .42;
    drawIcon(p, "folder", QRectF(r.center().x() - side / 2, r.top() + 8, side, side), t.accent);
    p.setPen(t.text);
    p.setFont(blockFont(10, QFont::Bold));
    p.drawText(QRectF(r.left() + 4, r.bottom() - 32, r.width() - 8, 16), Qt::AlignCenter,
               p.fontMetrics().elidedText(c.folder, Qt::ElideRight, int(r.width()) - 8));
    p.setFont(blockFont(9));
    p.drawText(QRectF(r.left() + 4, r.bottom() - 18, r.width() - 8, 14), Qt::AlignCenter,
               (open.contains(c.folder) ? "▾ " : "▸ ") + QString::number(c.count));
  }
  if (cells.isEmpty() && !filter.isEmpty()) {
    p.setPen(t.text);
    p.setFont(blockFont(10));
    p.drawText(QRect(4, 16, width() - 8, 40), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, T("Nothing found"));
  }
  if (canRemove && selected >= 0 && selected < tiles.size() && !dragging && where[selected] >= 0) {
    auto b = QRectF(bin(selected));
    p.setPen(Qt::NoPen);
    p.setBrush(t.accent);
    p.drawEllipse(b);
    drawIcon(p, "trash", b.adjusted(5, 5, -5, -5), Qt::white);
  }
  if (dragging) {
    p.setOpacity(.85);
    draw(pressed, rectOf(pressed).translated(dragAt - pressAt));
  }
}
void TileList::mousePressEvent(QMouseEvent *e) {
  if (e->button() != Qt::LeftButton)
    return;
  pressAt = dragAt = e->pos();
  if (canRemove && selected >= 0 && selected < tiles.size() && bin(selected).contains(e->pos())) {
    pressed = -1;
    emit removeWanted(selected);
    return;
  }
  pressed = tileAt(e->pos());
  pressedFolder = pressed < 0 ? folderAt(e->pos()) : QString();
}
void TileList::mouseMoveEvent(QMouseEvent *e) {
  if (pressed >= 0 && canMove && (e->buttons() & Qt::LeftButton)) {
    dragAt = e->pos();
    if (!dragging && (dragAt - pressAt).manhattanLength() > 8)
      dragging = true;
  } else {
    int h = tileAt(e->pos());
    if (h != hover)
      setToolTip(h >= 0 ? tiles[h].name : QString());
    hover = h;
  }
  update();
}
void TileList::mouseReleaseEvent(QMouseEvent *e) {
  int from = std::exchange(pressed, -1);
  bool drag = std::exchange(dragging, false);
  update();
  if (auto f = std::exchange(pressedFolder, {}); !f.isEmpty() && f == folderAt(e->pos())) {
    if (!open.remove(f))
      open << f;
    arrange();
    return;
  }
  if (from < 0 || from >= tiles.size() || e->button() != Qt::LeftButton)
    return;
  if (!drag) {
    selected = from;
    emit picked(from);
    return;
  }
  auto area = parentWidget() ? QRect(mapFromParent(QPoint()), parentWidget()->size()) : rect();
  if (!area.contains(e->pos())) {
    emit droppedOutside(from, e->globalPosition().toPoint());
    return;
  }
  if (auto f = folderAt(e->pos()); !f.isEmpty()) {
    emit folderWanted(from, f);
    return;
  }
  if (!filter.isEmpty()) // the tiles in between are not to be seen
    return;
  int to = tileAt(e->pos());
  if (to < 0)
    to = int(tiles.size()) - 1;
  if (to != from)
    emit moved(from, to);
}
void TileList::mouseDoubleClickEvent(QMouseEvent *e) {
  if (int i = tileAt(e->pos()); i >= 0)
    emit activated(i);
}
void TileList::contextMenuEvent(QContextMenuEvent *e) {
  if (int i = tileAt(e->pos()); i >= 0)
    emit menuWanted(i, e->globalPos());
}
void TileList::leaveEvent(QEvent *) {
  hover = -1;
  update();
}
void TileList::keyPressEvent(QKeyEvent *e) {
  if ((e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) && canRemove && where.value(selected, -1) >= 0) // not one that cannot be seen
    emit removeWanted(selected);
  else
    QWidget::keyPressEvent(e);
}
