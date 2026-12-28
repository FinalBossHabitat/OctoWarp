#include "blocks/workspace.h"
#include "base/addons.h"
#include <cmath>

// ---------------------------------------------------------------- mouse

ScriptP Workspace::scriptAt(QPointF world, BlockView **block) const {
  for (auto it = scripts.rbegin(); it != scripts.rend(); ++it)
    if ((*it)->bounds.translated((*it)->pos).contains(world))
      if (auto b = (*it)->hit(world - (*it)->pos)) {
        if (block)
          *block = b;
        return *it;
      }
  return {};
}
QRectF Workspace::commentScreen(const Comment &c) const {
  QRectF r(toScreen(c.rect.topLeft()), c.rect.size() * zoom);
  if (c.minimized)
    r.setHeight(32 * zoom);
  return r;
}
void Workspace::mousePressEvent(QMouseEvent *e) {
  setFocus();
  closeEditor();
  glide = {};
  auto pos = e->position();
  press = last = pos;
  if (!report.block.isEmpty()) {
    report = {};
    update();
  }
  if (e->button() == Qt::MiddleButton) {
    mode = Panning;
    return;
  }
  if (e->button() != Qt::LeftButton)
    return;
  if (pos.x() < columnW) {
    if (pos.y() >= height() - 54)
      emit extensionsWanted();
    else if (auto c = categoryAt(pos))
      scrollToCategory(c->id);
    return;
  }
  if (pos.x() < paletteWidth()) {
    if (flyBar().adjusted(-4, 0, 4, 0).contains(pos)) {
      mode = BarFly;
      return;
    }
    auto f = flyAt(pos);
    if (!f)
      return;
    if (f->kind == FlyItem::Button) {
      emit request(f->action, {});
      return;
    }
    if (f->check && (pos.x() - columnW) / flyZoom < 36) {
      bool on = monitorShown && monitorShown(f->checkOp, f->checkId, f->params);
      emit monitorToggled(f->checkOp, f->checkId, f->params, !on);
      update();
      return;
    }
    pressFly = f;
    mode = FlyPressed;
    return;
  }
  for (int i = 0; i < 3; ++i)
    if (zoomButton(i).contains(pos)) {
      if (i == 2)
        resetZoom();
      else
        zoomBy(i ? 1 / 1.2 : 1.2);
      return;
    }
  if (vBar().adjusted(-4, 0, 6, 0).contains(pos)) {
    mode = BarV;
    return;
  }
  if (hBar().adjusted(0, -4, 0, 6).contains(pos)) {
    mode = BarH;
    return;
  }
  for (int i = int(notes.size()) - 1; i >= 0; --i) {
    auto r = commentScreen(notes[i]);
    if (!r.contains(pos))
      continue;
    noteIndex = i;
    if (pos.y() < r.top() + 32 * zoom) {
      if (pos.x() < r.left() + 28 * zoom) {
        notes[i].minimized = !notes[i].minimized;
        saveComments();
        return;
      }
      if (pos.x() > r.right() - 28 * zoom) {
        comments.remove(notes[i].id);
        if (!notes[i].block.isEmpty()) {
          auto b = blocks.value(notes[i].block).toObject();
          b.remove("comment");
          blocks[notes[i].block] = b;
        }
        commit(T("Delete comment"));
        return;
      }
      if (notes[i].above) { // it is moved with its script
        pressBlock = notes[i].block;
        pressShift = pressAlt = false;
        pressNote = true;
        mode = Pressed;
        return;
      }
      mode = MovingNote;
    } else if (!notes[i].above && pos.x() > r.right() - 14 && pos.y() > r.bottom() - 14)
      mode = SizingNote;
    else
      editComment(i);
    noteGrab = toWorld(pos) - notes[i].rect.topLeft();
    return;
  }
  if (auto id = foldAt(toWorld(pos)); !id.isEmpty()) {
    toggleFold(id);
    return;
  }
  BlockView *b = nullptr;
  if (scriptAt(toWorld(pos), &b)) {
    pressBlock = b->id;
    pressNote = false;
    pressShift = addonOn("block-cherry-picking") &&
                 bool(e->modifiers() & Qt::ControlModifier) != addonFlag("block-cherry-picking", "invertDrag");
    pressAlt = addonOn("block-duplicate") && e->modifiers() & Qt::AltModifier;
    // Someone changing a value does not mean the block around it.
    auto item = ScriptView::itemAt(b, toWorld(pos) - scriptOf(b->id)->pos);
    bool value = item && (item->kind == ViewItem::Literal || item->kind == ViewItem::Menu || item->kind == ViewItem::FieldMenu);
    selected = value ? QString() : b->id;
    mode = Pressed;
    update();
    return;
  }
  selected.clear();
  mode = Panning;
  setCursor(Qt::ClosedHandCursor);
  update();
}
void Workspace::mouseMoveEvent(QMouseEvent *e) {
  auto pos = e->position();
  auto delta = pos - last;
  last = pos;
  switch (mode) {
  case Panning:
    scroll -= delta / zoom;
    clampScroll();
    update();
    break;
  case BarV: {
    auto r = contentBounds();
    double view = height() / zoom;
    scroll.ry() += delta.y() / height() * (r.height() + view * 1.7);
    clampScroll();
    update();
    break;
  }
  case BarH: {
    auto r = contentBounds();
    double w = canvasRect().width();
    scroll.rx() += delta.x() / w * (r.width() + w / zoom * 1.7);
    clampScroll();
    update();
    break;
  }
  case BarFly:
    flyScroll = qBound(0., flyScroll + delta.y() / height() * (flyHeight + 40),
                       qMax(0., flyHeight - height() + 40));
    update();
    break;
  case MovingNote:
    notes[noteIndex].rect.moveTo(toWorld(pos) - noteGrab);
    update();
    break;
  case SizingNote: {
    auto w = toWorld(pos);
    auto &r = notes[noteIndex].rect;
    r.setBottomRight({qMax(r.left() + 100, w.x()), qMax(r.top() + 80, w.y())});
    update();
    break;
  }
  case Pressed:
  case FlyPressed:
    if ((pos - press).manhattanLength() > 4)
      beginDrag(pos);
    break;
  case Dragging:
    updateDrag(pos);
    emit dragMoved(e->globalPosition().toPoint(), true);
    break;
  case Idle: {
    int z = -1;
    for (int i = 0; i < 3; ++i)
      if (zoomButton(i).contains(pos))
        z = i;
    if (z != hoverZoom) {
      hoverZoom = z;
      update();
    }
    int hover = -1;
    if (auto f = flyAt(pos); f && f->kind == FlyItem::Block && (f->script->pos.x() + f->script->bounds.right()) * flyZoom > flyW - 4)
      hover = int(f - fly.data());
    if (hover != hoverFly) {
      hoverFly = hover;
      update();
    }
    Qt::CursorShape shape = Qt::ArrowCursor;
    if (pos.x() < paletteWidth()) {
      if (flyAt(pos) || categoryAt(pos) || (pos.x() < columnW && pos.y() > height() - 54))
        shape = Qt::PointingHandCursor;
      if (auto f = flyAt(pos); f && f->kind == FlyItem::Block &&
                               !(f->check && (pos.x() - columnW) / flyZoom < 36))
        shape = Qt::OpenHandCursor;
    } else if (z >= 0 || !foldAt(toWorld(pos)).isEmpty())
      shape = Qt::PointingHandCursor;
    else if (BlockView *b = nullptr; auto s = scriptAt(toWorld(pos), &b)) {
      auto item = ScriptView::itemAt(b, toWorld(pos) - s->pos);
      shape = item && item->kind == ViewItem::Literal && item->literal != 9 ? Qt::IBeamCursor
              : item && item->kind == ViewItem::Fold ? Qt::PointingHandCursor : Qt::OpenHandCursor;
    }
    setCursor(shape);
    break;
  }
  }
  // Keep the highlighted category in step with the palette.
  if (mode == BarFly)
    for (auto &f : fly)
      if (f.kind == FlyItem::Heading && f.category != "note" && f.y * flyZoom <= flyScroll + 20)
        category = f.category;
}
void Workspace::leaveEvent(QEvent *) {
  if (hoverZoom >= 0 || hoverFly >= 0) {
    hoverZoom = hoverFly = -1;
    update();
  }
}
void Workspace::mouseReleaseEvent(QMouseEvent *e) {
  auto was = mode;
  mode = Idle;
  unsetCursor();
  auto pos = e->position();
  if (e->button() == Qt::MiddleButton && (pos - press).manhattanLength() < 5 && canvasRect().contains(pos.toPoint())) {
    BlockView *b = nullptr;
    scriptAt(toWorld(pos), &b);
    while (b && b->op != "procedures_call")
      b = b->parentInput.isEmpty() ? nullptr : b->parent;
    if (b && addonOn("jump-to-def"))
      emit request("goto-definition", blocks.value(b->id).toObject()["mutation"].toObject()["proccode"].toString());
    else if (addonOn("middle-click-popup"))
      insertPopup(e->globalPosition().toPoint());
    return;
  }
  if (was == Dragging) {
    mode = Dragging;
    endDrag(pos, e->globalPosition().toPoint());
  } else if (was == MovingNote || was == SizingNote)
    saveComments();
  else if (was == Pressed && !pressNote) {
    auto world = toWorld(pos);
    BlockView *b = nullptr;
    auto s = scriptAt(world, &b);
    if (!s)
      return;
    if (auto item = ScriptView::itemAt(b, world - s->pos); item && item->kind == ViewItem::Fold)
      toggleFold(b->id);
    else if (item && item->kind != ViewItem::BoolSlot && item->kind != ViewItem::Icon &&
        item->kind != ViewItem::Arg) {
      QRectF r(toScreen(s->pos + b->pos + item->rect.topLeft()), item->rect.size() * zoom);
      editItem(b->id, *item, r, zoom);
    } else if (!b->definition && !b->prototype)
      emit runRequested(blocks::top(blocks, b->id));
  } else if (was == FlyPressed && pressFly) {
    // Clicking a palette block runs it once, as in Scratch.
    auto f = pressFly;
    pressFly = nullptr;
    QPointF local((pos.x() - columnW) / flyZoom, (pos.y() + flyScroll) / flyZoom - f->y);
    auto b = f->script->hit(local - f->script->pos);
    if (!b)
      return;
    if (auto item = ScriptView::itemAt(b, local - f->script->pos);
        item && (item->kind == ViewItem::Literal || item->kind == ViewItem::Menu)) {
      // Palette inputs keep edits until the palette is rebuilt.
      return;
    }
    emit request("run-palette", QString::fromUtf8(QJsonDocument(f->part).toJson(QJsonDocument::Compact)));
    report.block = f->script->root;
  }
}
void Workspace::mouseDoubleClickEvent(QMouseEvent *e) { mousePressEvent(e); }
void Workspace::scrollBy(QPointF d, bool palette) {
  bool alone = report.block.isEmpty() && hoverFly < 0; // nothing lies across both parts
  if (palette) {
    double was = flyScroll;
    flyScroll = qBound(0., flyScroll - d.y(), qMax(0., flyHeight - height() + 40));
    for (auto &f : fly)
      if (f.kind == FlyItem::Heading && f.category != "note" && f.y * flyZoom <= flyScroll + 30)
        category = f.category;
    if (was == flyScroll)
      glide = {};
    update(alone ? QRect(0, 0, paletteWidth(), height()) : rect());
  } else {
    auto was = scroll;
    scroll -= d / zoom;
    clampScroll();
    if (was == scroll)
      glide = {};
    update(alone ? canvasRect() : rect());
  }
}
void Workspace::glideOn() {
  double part = 1 - std::exp(-qBound(4., double(glideClock.restart()), 60.) / 32);
  auto d = glide * part;
  if (glide.manhattanLength() < 1)
    d = glide;
  glide -= d;
  scrollBy(d, glidePalette);
  if (glide.isNull())
    glideTimer.stop();
}
void Workspace::wheelEvent(QWheelEvent *e) {
  closeEditor();
  bool wheel = e->pixelDelta().isNull();
  QPointF d = wheelPixels(e);
  if (e->modifiers() & Qt::ShiftModifier && !d.x())
    d = {d.y(), 0};
  auto pos = e->position();
  bool palette = pos.x() < paletteWidth();
  e->accept();
  if (!palette && e->modifiers() & Qt::ControlModifier) {
    glide = {};
    auto w = toWorld(pos);
    zoom = qBound(.2, zoom * std::exp(d.y() / wheelSpeed() * .001), 4.);
    scroll = w - (pos - canvasRect().topLeft()) / zoom;
    clampScroll();
    update();
    return;
  }
  if (auto list = visibleCategories(); pos.x() < columnW && list.size() * categoryStep(list.size()) > height() - 54 + 1) {
    columnScroll -= d.y();
    columnScroll = qBound(0., columnScroll, list.size() * categoryStep(list.size()) - (height() - 54));
    update();
    return;
  }
  if (!wheel) { // a touchpad already moves smoothly
    glide = {};
    scrollBy(d, palette);
    return;
  }
  // Turning the wheel back takes effect at once.
  if (palette != glidePalette || glide.x() * d.x() < 0 || glide.y() * d.y() < 0)
    glide = {};
  glidePalette = palette;
  glide += d;
  if (!glideTimer.isActive()) {
    glideClock.start();
    glideTimer.start();
    glideOn();
  }
}

// ---------------------------------------------------------------- dragging

void Workspace::beginDrag(QPointF pos) {
  closeEditor();
  dragNew = mode == FlyPressed;
  QPointF origin;
  if (dragNew) {
    auto f = pressFly;
    dragPart = blocks::extract(f->part, f->script->root, true);
    dragRoot = blocks::rootOf(dragPart);
    dragBlocks = blocks;
    QPointF at(columnW + f->script->pos.x() * flyZoom,
               (f->y + f->script->pos.y()) * flyZoom - flyScroll);
    // Keep the same spot of the block under the cursor at any zoom.
    origin = toWorld(press) - (press - at) / flyZoom;
    pressFly = nullptr;
  } else {
    auto s = scriptOf(pressBlock);
    if (!s) {
      mode = Idle;
      return;
    }
    auto v = s->find(pressBlock);
    if (v->prototype && v->parent)
      v = v->parent;
    QString id = v->id;
    origin = s->pos + v->pos;
    bool argument = v->op.startsWith("argument_reporter") && v->parent && v->parent->prototype;
    if (argument || (pressAlt && !v->definition)) {
      dragPart = blocks::extract(blocks, id, !argument && !pressShift);
      dragRoot = blocks::rootOf(dragPart);
      dragBlocks = blocks;
      dragNew = true;
    } else {
      dragBlocks = blocks;
      blocks::detach(dragBlocks, id, pressShift);
      dragRoot = id;
      dragPart = {};
      QStringList ids;
      blocks::collect(dragBlocks, id, ids, true);
      if (ids.size() < 100)
        for (auto &i : ids) {
          dragPart[i] = dragBlocks.value(i);
          dragBlocks.remove(i);
        }
      else { // one pass is faster than taking many out
        QSet<QString> gone(ids.begin(), ids.end());
        Obj rest;
        for (auto it = dragBlocks.constBegin(); it != dragBlocks.constEnd(); ++it)
          (gone.contains(it.key()) ? dragPart : rest).insert(it.key(), it.value());
        dragBlocks = rest;
      }
    }
  }
  selected.clear();
  dragFrom = origin;
  dragOffset = toWorld(press) - origin;
  dragView = ScriptView::build(dragPart, dragRoot);
  if (!dragView->head) {
    mode = Idle;
    return;
  }
  auto keepNotes = notes;
  auto full = blocks;
  blocks = dragBlocks;
  rebuild();
  blocks = full;
  notes = keepNotes;
  dragView->pos = dragFrom;
  mode = Dragging;
  setCursor(Qt::ClosedHandCursor);
  updateDrag(pos);
}
Workspace::Target Workspace::findTarget() {
  Target best;
  double limit = 48;
  auto head = dragView->head;
  auto at = dragView->pos;
  auto better = [&](QPointF p, QPointF q) {
    double d = std::hypot(p.x() - q.x(), p.y() - q.y());
    if (d >= limit)
      return false;
    limit = d;
    return true;
  };
  if (head->reporter()) {
    for (auto &s : scripts)
      for (auto &b : s->all) {
        if (b->prototype || b->definition)
          continue;
        for (auto &i : b->items) {
          bool round = i.kind == ViewItem::Literal || i.kind == ViewItem::Menu ||
                       (i.kind == ViewItem::Child && i.child->shape == Shape::Reporter);
          bool hex = i.kind == ViewItem::BoolSlot ||
                     (i.kind == ViewItem::Child && i.child->shape == Shape::Boolean);
          if (i.kind == ViewItem::Child && i.child->prototype)
            continue;
          if (!(round || (hex && head->shape == Shape::Boolean)))
            continue;
          auto p = s->pos + b->pos + i.rect.topLeft();
          if (better(p, at)) {
            best = {Target::Input, b->id, i.name, p, QRectF(p, i.rect.size()),
                    hex ? Shape::Boolean : Shape::Reporter};
          }
        }
      }
    return best;
  }
  bool accepts = head->shape != Shape::Hat;
  // The last block decides whether something can hang below.
  auto last = head;
  while (last->next)
    last = last->next;
  bool open = last->shape != Shape::Cap;
  double height = 0;
  for (auto b = head; b; b = b->next)
    height += b->h;
  QPointF mouth;
  bool wraps = false;
  for (auto &i : head->items)
    if (i.kind == ViewItem::Stmt && !i.child && !head->next) {
      mouth = i.rect.topLeft();
      wraps = true;
      break;
    }
  for (auto &s : scripts) {
    if (s->head->reporter())
      continue;
    for (auto &b : s->all) {
      if (b->reporter() || b->prototype)
        continue;
      auto p = s->pos + b->pos;
      bool closed = b->folded && b->shape == Shape::Hat; // what follows is out of sight
      if (accepts && !closed && b->shape != Shape::Cap && better(p + QPointF(0, b->h), at) &&
          (open || wraps || !b->next))
        best = {Target::Next, b->id, {}, p + QPointF(0, b->h), {}, {}};
      if (accepts)
        for (auto &i : b->items)
          if (i.kind == ViewItem::Stmt && better(p + i.rect.topLeft(), at))
            best = {Target::Stmt, b->id, i.name, p + i.rect.topLeft(), {}, {}};
    }
    if (s->head->shape == Shape::Hat)
      continue;
    if (wraps && better(s->pos, at + mouth))
      best = {Target::Above, s->root, {}, s->pos - mouth, {}, {}};
    else if (open && better(s->pos, at + QPointF(0, height)))
      best = {Target::Above, s->root, {}, s->pos - QPointF(0, height), {}, {}};
  }
  return best;
}
void Workspace::updateDrag(QPointF pos) {
  auto from = dragView->pos;
  dragView->pos = toWorld(pos) - dragOffset;
  for (auto &n : notes) // comments go along with their blocks
    if (dragPart.contains(n.block))
      n.rect.translate(dragView->pos - from);
  auto was = target;
  target = pos.x() > paletteWidth() && rect().contains(pos.toPoint()) ? findTarget() : Target{};
  if (target.kind != was.kind || target.block != was.block || target.name != was.name) {
    preview = nullptr;
    previewRoot.clear();
    if (target.kind != Target::None && target.kind != Target::Input) {
      auto all = dragBlocks;
      // Only the first block leaves a gap, so previews stay readable.
      auto marker = dragPart[dragRoot].toObject();
      auto inputs = marker["inputs"].toObject();
      for (auto &k : inputs.keys())
        if (k.startsWith("SUBSTACK") && inputs[k].toArray().at(1).isString()) {
          // keep nested stacks out of the marker
          inputs.remove(k);
        }
      for (auto it = dragPart.begin(); it != dragPart.end(); ++it)
        all[it.key()] = *it;
      if (dragView->head->next) {
        marker["next"] = QJsonValue::Null;
        marker["inputs"] = inputs;
        all[dragRoot] = marker;
      }
      QSet<QString> markers;
      for (auto it = dragPart.begin(); it != dragPart.end(); ++it)
        markers.insert(it.key());
      previewRoot = blocks::top(all, target.block);
      QString root = previewRoot;
      if (target.kind == Target::Next)
        blocks::attachNext(all, target.block, dragRoot);
      else if (target.kind == Target::Stmt)
        blocks::attachStmt(all, target.block, target.name, dragRoot);
      else {
        blocks::attachAbove(all, target.block, dragRoot, target.at);
        root = dragRoot;
      }
      preview = ScriptView::build(all, root, markers);
    }
  }
  update();
}
void Workspace::endDrag(QPointF pos, QPoint global) {
  mode = Idle;
  preview = nullptr;
  auto goal = target;
  target = {};
  auto view = dragView;
  dragView = nullptr;
  emit dragMoved(global, false);
  auto original = blocks;
  bool inside = rect().contains(pos.toPoint());
  if (inside && pos.x() <= paletteWidth()) {
    // Dropping on the palette deletes.
    if (dragNew) {
      rebuild();
      update();
      return;
    }
    if (dragPart[dragRoot].toObject()["opcode"] == "procedures_definition") {
      emit request("delete-definition", dragRoot);
      rebuild();
      update();
      return;
    }
    blocks = dragBlocks;
    for (auto it = comments.begin(); it != comments.end();)
      it = dragPart.contains(it->toObject()["blockId"].toString()) ? comments.erase(it) : ++it;
    commit(T("Delete blocks"));
    return;
  }
  if (!inside) {
    rebuild(); // blocks stay where they were
    update();
    if (!dragNew || !dragPart.isEmpty())
      emit draggedOut(blocks::extract(dragPart, dragRoot, true), global);
    return;
  }
  blocks = dragBlocks;
  for (auto it = dragPart.begin(); it != dragPart.end(); ++it)
    blocks[it.key()] = *it;
  switch (goal.kind) {
  case Target::Next: blocks::attachNext(blocks, goal.block, dragRoot); break;
  case Target::Stmt: blocks::attachStmt(blocks, goal.block, goal.name, dragRoot); break;
  case Target::Input: blocks::attachInput(blocks, goal.block, goal.name, dragRoot); break;
  case Target::Above: blocks::attachAbove(blocks, goal.block, dragRoot, goal.at); break;
  default: blocks::placeTop(blocks, dragRoot, view->pos); break;
  }
  auto moved = view->pos - dragFrom;
  for (auto it = comments.begin(); it != comments.end(); ++it)
    if (auto o = it->toObject(); !dragNew && dragPart.contains(o["blockId"].toString()) && o["x"].isDouble()) {
      o["x"] = std::round(o["x"].toDouble() + moved.x());
      o["y"] = std::round(o["y"].toDouble() + moved.y());
      *it = o;
    }
  selected = dragRoot;
  commit(dragNew ? T("Add block") : T("Move blocks"));
}
void Workspace::insert(const Obj &part, QPoint global) {
  auto pos = mapFromGlobal(global);
  auto world = canvasRect().contains(pos) ? toWorld(pos) : toWorld(canvasRect().center());
  auto root = blocks::rootOf(part);
  if (root.isEmpty())
    return;
  auto fresh = blocks::extract(part, root, true);
  auto id = blocks::rootOf(fresh);
  for (auto it = fresh.begin(); it != fresh.end(); ++it)
    blocks[it.key()] = *it;
  blocks::placeTop(blocks, id, world);
  selected = id;
  commit(T("Paste blocks"));
}
