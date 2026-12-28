#include "costumes/paint.h"

LayerTree::LayerTree(PaintCanvas *c, PaintEditor *e) : canvas(c), ui(e) {
  setObjectName("layers");
  setColumnCount(2);
  setHeaderHidden(true);
  header()->setStretchLastSection(false);
  header()->setSectionResizeMode(0, QHeaderView::Stretch);
  header()->setSectionResizeMode(1, QHeaderView::Fixed);
  header()->resizeSection(1, 28);
  setIconSize({24, 24});
  setIndentation(14);
  setUniformRowHeights(true);
  setSelectionMode(ExtendedSelection);
  setEditTriggers(EditKeyPressed);
  setDragDropMode(InternalMove);
  setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  setAccessibleName(T("Layers"));
  connect(this, &QTreeWidget::itemSelectionChanged, this, [this] {
    if (!busy)
      take();
  });
  connect(this, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *i, int column) {
    if (column == 1) {
      auto all = below(i);
      hide(i, std::any_of(all.begin(), all.end(), [this](int k) { return !canvas->doc.items[k].hidden; }));
    }
  });
  connect(this, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *i, int column) {
    if (!column)
      editItem(i, 0);
  });
  connect(this, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *i, int column) {
    if (busy || column)
      return;
    auto name = i->text(0).trimmed();
    if (int k = i->data(0, Index).toInt(); k >= 0)
      canvas->doc.items[k].label = name;
    else
      canvas->doc.groupNames[i->data(0, Group).toInt()] = name;
    canvas->emitChange();
  });
}
size_t LayerTree::signature() const {
  size_t h = size_t(canvas->doc.items.size()) + 1;
  for (auto &i : canvas->doc.items) {
    h = qHashMulti(h, int(i.kind), i.hidden, i.label, i.groups, i.fill.color().rgba(), i.stroke.color().rgba(), int(i.fill.style()), i.path.elementCount(), i.text);
    for (int g : i.groups)
      if (auto n = canvas->doc.groupNames.constFind(g); n != canvas->doc.groupNames.cend())
        h = qHashMulti(h, *n);
  }
  return h;
}
void LayerTree::showEvent(QShowEvent *e) {
  QTreeWidget::showEvent(e);
  follow();
}
void LayerTree::follow() {
  if (!isVisible() || state() == EditingState || state() == DraggingState)
    return;
  if (auto now = signature(); now != shown) {
    shown = now;
    rebuild();
    mark();
  } else if (marked != canvas->selected)
    mark();
}
void LayerTree::rebuild() {
  busy = true;
  int at = verticalScrollBar()->value();
  QSet<int> closed; // groups stay folded; they are counted anew each time
  for (QTreeWidgetItemIterator it(this); *it; ++it)
    if ((*it)->childCount() && !(*it)->isExpanded())
      closed << (*it)->data(0, Group).toInt();
  clear();
  auto &items = canvas->doc.items;
  auto eye = [](bool off) { return icon(off ? "eyeoff" : "eye", off ? QColor(theme().scrollbar) : theme().text, 18); };
  auto add = [this](QTreeWidgetItem *in) { return in ? new QTreeWidgetItem(in) : new QTreeWidgetItem(this); };
  QVector<QPair<int, QTreeWidgetItem *>> open;
  int pictures = 0;
  for (int k = int(items.size()) - 1; k >= 0; --k) {
    auto &i = items[k];
    int same = 0;
    while (same < open.size() && same < i.groups.size() && open[same].first == i.groups[same])
      ++same;
    open.resize(same);
    while (open.size() < i.groups.size()) {
      int g = i.groups[open.size()];
      auto n = add(open.isEmpty() ? nullptr : open.last().second);
      n->setData(0, Index, -1);
      n->setData(0, Group, g);
      auto name = canvas->doc.groupNames.value(g);
      n->setText(0, name.isEmpty() ? T("Group") : name);
      n->setIcon(0, icon("folder", theme().accent, 18));
      n->setFlags(n->flags() | Qt::ItemIsEditable | Qt::ItemIsDropEnabled | Qt::ItemIsDragEnabled);
      n->setExpanded(!closed.contains(g));
      open << qMakePair(g, n);
    }
    auto n = add(open.isEmpty() ? nullptr : open.last().second);
    n->setData(0, Index, k);
    n->setText(0, !i.label.isEmpty() ? i.label : i.kind == VecItem::Text ? "“" + i.text.simplified().left(20) + "”" : i.kind == VecItem::Raw ? T("Picture") : T("Shape %1").arg(k + 1));
    n->setFlags((n->flags() | Qt::ItemIsEditable | Qt::ItemIsDragEnabled) & ~Qt::ItemIsDropEnabled);
    n->setIcon(1, eye(i.hidden));
    n->setToolTip(1, i.hidden ? T("Show") : T("Hide"));
    if (i.hidden)
      n->setForeground(0, theme().scrollbar);
    if (++pictures > 400) // small pictures of very many shapes would take long
      continue;
    double r = devicePixelRatioF();
    QPixmap map((QSizeF(24, 24) * r).toSize());
    map.setDevicePixelRatio(r);
    map.fill(Qt::transparent);
    if (auto box = i.bounds(); !box.isEmpty()) {
      QPainter p(&map);
      p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
      p.setPen(Qt::NoPen);
      p.setBrush(QColor(128, 128, 128, 60));
      p.drawRoundedRect(QRectF(0, 0, 24, 24), 4, 4);
      double s = qMin(20 / box.width(), 20 / box.height());
      p.translate(12, 12);
      p.scale(s, s);
      p.translate(-box.center());
      auto copy = i;
      copy.hidden = false;
      copy.blend.clear();
      copy.paint(p);
    }
    n->setIcon(0, QIcon(map));
  }
  for (QTreeWidgetItemIterator it(this); *it; ++it)
    if ((*it)->childCount()) {
      auto all = below(*it);
      (*it)->setIcon(1, eye(std::all_of(all.begin(), all.end(), [&](int k) { return items[k].hidden; })));
    }
  verticalScrollBar()->setValue(at);
  busy = false;
}
QVector<int> LayerTree::below(QTreeWidgetItem *i) const {
  if (int k = i->data(0, Index).toInt(); k >= 0)
    return {k};
  QVector<int> out;
  for (int c = 0; c < i->childCount(); ++c)
    out << below(i->child(c));
  return out;
}
void LayerTree::mark() {
  busy = true;
  marked = canvas->selected;
  clearSelection();
  QTreeWidgetItem *first = nullptr;
  std::function<void(QTreeWidgetItem *)> visit = [&](QTreeWidgetItem *i) {
    auto all = below(i);
    if (std::all_of(all.begin(), all.end(), [&](int k) { return marked.contains(k); })) {
      i->setSelected(true);
      first = first ? first : i;
    } else
      for (int c = 0; c < i->childCount(); ++c)
        visit(i->child(c));
  };
  if (!marked.isEmpty())
    for (int k = 0; k < topLevelItemCount(); ++k)
      visit(topLevelItem(k));
  if (first)
    scrollToItem(first);
  busy = false;
}
void LayerTree::take() {
  QSet<int> now;
  for (auto i : selectedItems())
    for (int k : below(i))
      now << k;
  canvas->finish();
  if (canvas->tool != "select" && canvas->tool != "reshape")
    ui->setTool("select");
  canvas->nodes.clear();
  canvas->selected = marked = now;
  if (!now.isEmpty())
    ui->adopt(canvas->doc.items[*std::min_element(now.begin(), now.end())]);
  canvas->update();
}
void LayerTree::hide(QTreeWidgetItem *i, bool on) {
  for (int k : below(i)) {
    canvas->doc.items[k].hidden = on;
    if (on)
      canvas->selected.remove(k);
  }
  canvas->emitChange();
  canvas->update();
}
void LayerTree::startDrag(Qt::DropActions actions) {
  // A group moves with what is in it.
  busy = true;
  for (auto i : selectedItems())
    for (auto p = i->parent(); p; p = p->parent())
      if (p->isSelected())
        i->setSelected(false);
  busy = false;
  QTreeWidget::startDrag(actions);
}
void LayerTree::dropEvent(QDropEvent *e) {
  if (e->source() != this) {
    e->ignore();
    return;
  }
  busy = true;
  QTreeWidget::dropEvent(e);
  busy = false;
  arrange();
}
void LayerTree::arrange() {
  auto old = canvas->doc.items;
  auto was = canvas->selected;
  QVector<VecItem> next;
  QSet<int> now;
  std::function<void(QTreeWidgetItem *, QVector<int>)> visit = [&](QTreeWidgetItem *in, QVector<int> groups) {
    for (int c = in->childCount() - 1; c >= 0; --c) {
      auto i = in->child(c);
      int k = i->data(0, Index).toInt();
      if (k < 0) {
        visit(i, groups + QVector<int>{i->data(0, Group).toInt()});
        continue;
      }
      if (was.contains(k))
        now << int(next.size());
      next << old[k];
      next.last().groups = groups;
    }
  };
  visit(invisibleRootItem(), {});
  if (next.size() != old.size()) { // never lose a shape
    shown = 0;
    QTimer::singleShot(0, this, &LayerTree::follow);
    return;
  }
  canvas->doc.items = next;
  canvas->selected = now;
  shown = 0;
  canvas->emitChange();
  canvas->update();
  QTimer::singleShot(0, this, &LayerTree::follow);
}
void LayerTree::contextMenuEvent(QContextMenuEvent *e) {
  auto i = itemAt(e->pos());
  if (!i)
    return;
  if (!i->isSelected()) {
    clearSelection();
    i->setSelected(true);
  }
  QMenu m(this);
  auto all = below(i);
  bool off = std::all_of(all.begin(), all.end(), [this](int k) { return canvas->doc.items[k].hidden; });
  m.addAction(T("Rename"), this, [this, i] { editItem(i, 0); });
  m.addAction(off ? T("Show") : T("Hide"), this, [this, i, off] { hide(i, !off); });
  m.addSeparator();
  m.addAction(T("Group"), this, [this] { canvas->group(); })->setEnabled(canvas->selected.size() > 1);
  m.addAction(T("Ungroup"), this, [this] { canvas->ungroup(); });
  m.addSeparator();
  m.addAction(T("Front"), this, [this] { canvas->reorder(2); });
  m.addAction(T("Forward"), this, [this] { canvas->reorder(1); });
  m.addAction(T("Backward"), this, [this] { canvas->reorder(-1); });
  m.addAction(T("Back"), this, [this] { canvas->reorder(-2); });
  m.addSeparator();
  m.addAction(T("Copy"), this, [this] { canvas->copy(); });
  m.addAction(T("Paste"), this, [this] { canvas->paste(); });
  m.addAction(T("Delete"), this, [this] { canvas->removeSelected(); });
  m.exec(e->globalPos());
}
void LayerTree::keyPressEvent(QKeyEvent *e) {
  if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace)
    canvas->removeSelected();
  else if (e->key() == Qt::Key_F2 && currentItem())
    editItem(currentItem(), 0);
  else
    QTreeWidget::keyPressEvent(e);
}

static const Korean texts{
    {"Layers", "레이어"},
    {"Tools", "도구"},
    {"Shape %1", "도형 %1"},
    {"Picture", "그림"},
    {"Group", "그룹"},
};
