#include "blocks/workspace.h"
#include "base/addons.h"
#include <cmath>

static const Korean texts{
    {"Save script as a picture", "스크립트를 그림으로 저장"},
    {"Save all scripts as a picture", "모든 스크립트를 그림으로 저장"},
    {"Pictures (*.png)", "그림 (*.png)"},
    {"Could not save the picture", "그림을 저장하지 못했습니다"},
};

// ---------------------------------------------------------------- menus

void Workspace::savePicture(const std::vector<ScriptP> &of) {
  auto img = picture(of);
  if (img.isNull())
    return;
  auto path = QFileDialog::getSaveFileName(window(), T("Save script as a picture"),
                                           QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + "/blocks.png", T("Pictures (*.png)"));
  if (path.isEmpty())
    return;
  if (!path.endsWith(".png", Qt::CaseInsensitive))
    path += ".png";
  QSaveFile f(path);
  if (!f.open(QIODevice::WriteOnly) || !img.save(&f, "PNG") || !f.commit())
    QMessageBox::warning(window(), T("Could not save the picture"), f.errorString());
}

void Workspace::contextMenuEvent(QContextMenuEvent *e) {
  if (mode == Dragging)
    return;
  closeEditor();
  auto pos = QPointF(e->pos());
  if (pos.x() < paletteWidth()) {
    auto f = flyAt(pos);
    if (!f || f->kind != FlyItem::Block)
      return;
    auto op = f->part[f->script->root].toObject()["opcode"].toString();
    if (int kind = dataKindOf(op); kind >= 0) {
      QMenu m(this);
      const DataItem *item = nullptr;
      for (auto &d : data)
        if (d.id == f->checkId)
          item = &d;
      auto swap = item && !stage && addonOn("swap-local-global")
                      ? m.addAction(item->global ? T("Convert to this sprite only") : T("Convert to all sprites")) : nullptr;
      auto rename = m.addAction(kind == ListData ? T("Rename list") : kind == TableData ? T("Rename table") : T("Rename variable"));
      auto del = m.addAction(kind == ListData ? T("Delete list") : kind == TableData ? T("Delete table") : T("Delete variable"));
      auto a = m.exec(e->globalPos());
      if (a == rename)
        emit request("rename-variable", f->checkId);
      else if (a == del)
        emit request("delete-variable", f->checkId);
      else if (a && a == swap)
        emit request("swap-variable", f->checkId);
    } else if (op == "procedures_call") {
      QMenu m(this);
      auto edit = m.addAction(T("Edit"));
      auto go = m.addAction(T("Go to definition"));
      auto code = f->part[f->script->root].toObject()["mutation"].toObject()["proccode"].toString();
      auto a = m.exec(e->globalPos());
      if (a == edit)
        emit request("edit-block", code);
      else if (a == go)
        emit request("goto-definition", code);
    }
    return;
  }
  BlockView *b = nullptr;
  if (scriptAt(toWorld(pos), &b)) {
    selected = b->id;
    update();
    blockMenu(b->prototype && b->parent ? b->parent->id : b->id, e->globalPos());
  } else {
    press = pos;
    canvasMenu(e->globalPos());
  }
}
void Workspace::copyBlock(const QString &id) {
  auto part = blocks::extract(blocks, id, false);
  auto m = new QMimeData;
  m->setData("application/x-octowarp-blocks", QJsonDocument(part).toJson(QJsonDocument::Compact));
  QApplication::clipboard()->setMimeData(m);
}
void Workspace::pasteBlock(QPointF world) {
  auto m = QApplication::clipboard()->mimeData();
  if (!m || !m->hasFormat("application/x-octowarp-blocks"))
    return;
  auto part = QJsonDocument::fromJson(m->data("application/x-octowarp-blocks")).object();
  if (!part.isEmpty())
    insert(part, mapToGlobal(toScreen(world).toPoint()));
}
void Workspace::blockMenu(const QString &id, QPoint global) {
  auto b = blocks.value(id).toObject();
  auto op = b["opcode"].toString();
  QMenu m(this);
  bool definition = op == "procedures_definition";
  auto duplicate = definition ? nullptr : m.addAction(T("Duplicate"));
  auto copy = definition ? nullptr : m.addAction(T("Copy"));
  auto copyAll = b["next"].toString().isEmpty() || definition ? nullptr : m.addAction(T("Copy All Below"));
  auto note = b.contains("comment") ? nullptr : m.addAction(T("Add Comment"));
  QAction *edit = nullptr, *go = nullptr, *rename = nullptr;
  if (definition || op == "procedures_call") {
    edit = m.addAction(T("Edit"));
    if (!definition)
      go = m.addAction(T("Go to definition"));
  }
  if (int kind = dataKindOf(op); kind >= 0)
    rename = m.addAction(kind == ListData ? T("Rename list") : kind == TableData ? T("Rename table") : T("Rename variable"));
  QAction *fold = nullptr;
  if (auto s = scriptOf(id); s && (s->find(id)->folded || s->find(id)->foldable()))
    fold = m.addAction(s->find(id)->folded ? T("Unfold") : T("Fold"));
  switchMenu(m, id);
  auto pack = m.addAction(T("Save to Backpack"));
  pack->setVisible(addonOn("backpack"));
  auto photo = addonOn("blocks2image") ? m.addAction(T("Save script as a picture")) : nullptr;
  m.addSeparator();
  QStringList ids;
  blocks::collect(blocks, id, ids, false);
  int count = 0;
  for (auto &i : ids)
    count += !blocks.value(i).toObject()["shadow"].toBool();
  auto del = m.addAction(count > 1 ? QString(T("Delete %1 Blocks")).arg(count) : T("Delete Block"));
  auto a = m.exec(global);
  if (!a)
    return;
  if (a == duplicate) {
    auto s = scriptOf(id);
    auto part = blocks::extract(blocks, id, true);
    auto root = blocks::rootOf(part);
    for (auto it = part.begin(); it != part.end(); ++it)
      blocks[it.key()] = *it;
    blocks::placeTop(blocks, root, s->pos + s->find(id)->pos + QPointF(40, 40));
    selected = root;
    commit(T("Duplicate"));
  } else if (a == photo)
    savePicture({scriptOf(id)});
  else if (a == fold)
    toggleFold(id);
  else if (a == copy)
    copyBlock(id);
  else if (a == copyAll) {
    auto part = blocks::extract(blocks, id, true);
    auto mime = new QMimeData;
    mime->setData("application/x-octowarp-blocks", QJsonDocument(part).toJson(QJsonDocument::Compact));
    QApplication::clipboard()->setMimeData(mime);
  } else if (a == note) {
    auto s = scriptOf(id);
    addComment(id, s->pos + QPointF(s->bounds.right() + 60, s->find(id)->pos.y()));
  } else if (a == edit || a == go) {
    auto code = b["mutation"].toObject()["proccode"].toString();
    if (definition)
      code = blocks.value(b["inputs"].toObject()["custom_block"].toArray().at(1).toString())
                 .toObject()["mutation"].toObject()["proccode"].toString();
    emit request(a == edit ? "edit-block" : "goto-definition", code);
  } else if (a == rename)
    emit request("rename-variable",
                 b["fields"].toObject().begin()->toArray().at(1).toString());
  else if (a == pack)
    emit request("backpack", QString::fromUtf8(QJsonDocument(blocks::extract(blocks, id, true))
                                                   .toJson(QJsonDocument::Compact)));
  else if (a == del) {
    selected = id;
    deleteSelected();
  }
}
void Workspace::canvasMenu(QPoint global) {
  QMenu m(this);
  auto undo = m.addAction(T("Undo"));
  auto redo = m.addAction(T("Redo"));
  m.addSeparator();
  auto paste = m.addAction(T("Paste"));
  auto mime = QApplication::clipboard()->mimeData();
  paste->setEnabled(mime && mime->hasFormat("application/x-octowarp-blocks"));
  auto list = addonOn("script-list") ? m.addAction(T("Script list")) : nullptr;
  auto note = m.addAction(T("Add Comment"));
  m.addSeparator();
  auto fold = m.addAction(T("Fold all scripts"));
  auto open = m.addAction(T("Unfold all"));
  fold->setVisible(ScriptView::folding);
  open->setVisible(ScriptView::folding);
  fold->setEnabled(std::any_of(scripts.begin(), scripts.end(), [](auto &s) { return s->head->shape == Shape::Hat && s->head->foldable(); }));
  open->setEnabled(std::any_of(blocks.begin(), blocks.end(), [](auto b) { return b.toObject().contains("folded"); }));
  auto zones = m.addAction(T("Script areas"));
  zones->setCheckable(true);
  zones->setChecked(showAreas);
  auto photo = addonOn("blocks2image") ? m.addAction(T("Save all scripts as a picture")) : nullptr;
  if (photo)
    photo->setEnabled(!scripts.empty());
  m.addSeparator();
  int count = 0;
  for (auto v : blocks)
    count += !v.toObject()["shadow"].toBool();
  auto del = m.addAction(QString(T("Delete %1 Blocks")).arg(count));
  del->setEnabled(count);
  auto a = m.exec(global);
  if (!a)
    return;
  if (a == undo)
    emit undoRequested();
  else if (a == redo)
    emit redoRequested();
  else if (a == paste)
    pasteBlock(toWorld(press));
  else if (a == photo)
    savePicture(scripts);
  else if (a == fold || a == open)
    foldAll(a == fold);
  else if (a == zones) {
    setAreas(zones->isChecked());
    setAddonOn("script-areas", showAreas);
  }
  else if (a == list)
    emit listWanted();
  else if (a == note)
    addComment({}, toWorld(press));
  else if (a == del) {
    if (count > 1 && QMessageBox::question(window(), T("Delete blocks"),
                                           QString(T("Delete all %1 blocks?")).arg(count)) != QMessageBox::Yes)
      return;
    blocks = {};
    for (auto it = comments.begin(); it != comments.end();)
      it = it->toObject()["blockId"].toString().isEmpty() ? ++it : comments.erase(it);
    commit(T("Delete blocks"));
  }
}
void Workspace::deleteSelected() {
  auto b = blocks.value(selected).toObject();
  if (b.isEmpty())
    return;
  auto id = selected;
  if (b["shadow"].toBool()) // a prototype inside its definition
    id = b["parent"].toString();
  if (blocks.value(id).toObject()["opcode"] == "procedures_definition") {
    emit request("delete-definition", id);
    return;
  }
  auto s = scriptOf(id);
  // A top block hands its position to the block below it.
  blocks::detach(blocks, id, true);
  QStringList gone;
  blocks::collect(blocks, id, gone, false);
  for (auto &g : gone)
    blocks.remove(g);
  for (auto it = comments.begin(); it != comments.end();)
    it = gone.contains(it->toObject()["blockId"].toString()) ? comments.erase(it) : ++it;
  selected.clear();
  commit(T("Delete block"));
}
void Workspace::keyPressEvent(QKeyEvent *e) {
  if (e->matches(QKeySequence::Copy) && !selected.isEmpty())
    copyBlock(selected);
  else if (e->matches(QKeySequence::Cut) && !selected.isEmpty()) {
    copyBlock(selected);
    deleteSelected();
  } else if (e->matches(QKeySequence::Paste)) {
    auto p = mapFromGlobal(QCursor::pos());
    pasteBlock(toWorld(canvasRect().contains(p) && addonFlag("editor-devtools", "enablePasteBlocksAtMouse") ? p : canvasRect().center()));
  } else if ((e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) && !selected.isEmpty())
    deleteSelected();
  else if (e->key() == Qt::Key_Space && e->modifiers() & Qt::ControlModifier && addonOn("middle-click-popup")) {
    auto p = mapFromGlobal(QCursor::pos());
    insertPopup(canvasRect().contains(p) ? QCursor::pos() : mapToGlobal(canvasRect().center()));
  } else if (e->key() == Qt::Key_Escape && mode == Dragging) {
    mode = Idle;
    dragView = preview = nullptr;
    target = {};
    rebuild();
    update();
  } else
    QWidget::keyPressEvent(e);
}
