#include "blocks/workspace.h"
#include "base/addons.h"
#include <cmath>

Workspace::Workspace(QWidget *parent) : QWidget(parent) {
  setMouseTracking(true);
  setFocusPolicy(Qt::StrongFocus);
  setMinimumWidth(paletteWidth() + 80);
  picker = new ColorPicker(this);
  picker->sampler = [this](QPoint g) { return sampler ? sampler(g) : QColor(); };
  reportTimer.setSingleShot(true);
  connect(&reportTimer, &QTimer::timeout, this, [this] {
    report = {};
    update();
  });
  glideTimer.setTimerType(Qt::PreciseTimer);
  glideTimer.setInterval(8);
  connect(&glideTimer, &QTimer::timeout, this, &Workspace::glideOn);
  flashTimer.setSingleShot(true);
  connect(&flashTimer, &QTimer::timeout, this, [this] {
    flash.clear();
    update();
  });
}
QRect Workspace::canvasRect() const {
  return rect().adjusted(paletteWidth(), 0, 0, 0);
}
QPointF Workspace::toWorld(QPointF p) const {
  return (p - canvasRect().topLeft()) / zoom + scroll;
}
QPointF Workspace::toScreen(QPointF w) const {
  return (w - scroll) * zoom + canvasRect().topLeft();
}

// ---------------------------------------------------------------- contents

void Workspace::setTarget(const Obj &target, int id, const QVector<DataItem> &d,
                          const QVector<QPair<QString, QString>> &b,
                          const QStringList &ext, bool isStage) {
  auto nextBlocks = target["blocks"].toObject();
  auto nextComments = target["comments"].toObject();
  bool same = id == uid;
  if (!same) {
    closeEditor();
    if (uid)
      remembered[uid] = {scroll, zoom};
    selected.clear();
    report = {};
    glide = {};
    uid = id;
  }
  bool changed = nextBlocks != blocks || nextComments != comments || !same;
  bool names = !same || d.size() != data.size() || !std::equal(d.begin(), d.end(), data.begin(), [](auto &x, auto &y) {
    return x.id == y.id && x.name == y.name && x.kind == y.kind && x.global == y.global;
  });
  // The palette does not depend on scripts, except for the custom blocks.
  bool offer = names || !saving || fly.empty() || b != broadcasts || ext != extensions || isStage != stage;
  blocks = nextBlocks;
  comments = nextComments;
  data = d;
  dataNames().clear();
  for (auto &i : d)
    dataNames()[i.id] = i.name;
  broadcasts = b;
  extensions = ext;
  stage = isStage;
  if (changed) {
    if (mode != Idle && mode != Panning) {
      mode = Idle;
      dragView = preview = nullptr;
    }
    rebuild(names);
  }
  if (!same) {
    if (remembered.contains(id))
      std::tie(scroll, zoom) = std::pair(remembered[id].first, remembered[id].second);
    else {
      zoom = .675;
      // Start at the script nearest to the top left corner.
      auto r = contentBounds();
      scroll = {-50, -45};
      double nearest = INFINITY;
      for (auto &s : scripts) {
        auto at = s->pos + s->bounds.topLeft();
        if (double d = at.x() - r.left() + at.y() - r.top(); d < nearest) {
          nearest = d;
          scroll = at - QPointF(55, 25);
        }
      }
    }
  }
  if (offer)
    buildPalette();
  update();
  if (changed && !saving)
    emit scriptsChanged();
}
// Only scripts with a changed block are laid out again.
void Workspace::rebuild(bool everything) {
  auto show = [&](const QString &id) {
    auto b = blocks.value(id).toObject();
    if (!b["topLevel"].toBool() || b["shadow"].toBool())
      return;
    if (auto s = ScriptView::build(blocks, id); s->head)
      scripts.push_back(s);
  };
  if (everything || built.isEmpty()) {
    scripts.clear();
    for (auto it = blocks.begin(); it != blocks.end(); ++it)
      show(it.key());
  } else if (built != blocks) {
    auto changed = blocks::changes(built, blocks);
    QSet<QString> dirty;
    for (auto all : {&built, &blocks}) {
      QHash<QString, QString> roots;
      for (auto &id : changed) {
        QStringList way;
        auto at = id;
        while (!roots.contains(at)) {
          auto b = all->value(at).toObject();
          auto up = b["parent"].toString();
          way << at;
          roots[at] = at;
          if (b["topLevel"].toBool() || up.isEmpty() || !all->contains(up))
            break;
          at = up;
        }
        auto root = roots.value(at);
        for (auto &w : way)
          roots[w] = root;
        dirty << root;
      }
    }
    std::erase_if(scripts, [&](const ScriptP &s) {
      if (!dirty.contains(s->root) && std::none_of(changed.begin(), changed.end(), [&](auto &id) { return s->byId.contains(id); }))
        return false;
      dirty << s->root;
      return true;
    });
    for (auto &id : dirty)
      show(id);
    std::sort(scripts.begin(), scripts.end(), [](auto &a, auto &b) { return a->root < b->root; });
  }
  built = blocks;
  notes.clear();
  // Comments of blocks inside of a folded one are folded too.
  auto hidden = [&](QString id) {
    if (id.isEmpty() || scriptOf(id))
      return false;
    for (int guard = int(blocks.size()); guard > 0 && !id.isEmpty(); --guard) {
      id = blocks.value(id).toObject()["parent"].toString();
      if (auto s = scriptOf(id))
        return s->find(id)->folded;
    }
    return false;
  };
  for (auto it = comments.begin(); it != comments.end(); ++it) {
    auto o = it->toObject();
    Comment c;
    c.id = it.key();
    c.block = o["blockId"].toString();
    if (hidden(c.block))
      continue;
    c.text = o["text"].toString();
    c.minimized = o["minimized"].toBool();
    c.rect = {o["x"].toDouble(), o["y"].toDouble(), o["width"].toDouble(200),
              o["height"].toDouble(200)};
    if (o["x"].isNull() && !c.block.isEmpty())
      if (auto s = scriptOf(c.block)) {
        auto v = s->find(c.block);
        c.rect.moveTo(s->pos + QPointF(s->bounds.right() + 40, v->pos.y()));
      }
    notes << c;
  }
  placeNotes();
}
ScriptP Workspace::scriptOf(const QString &id) const {
  for (auto &s : scripts)
    if (s->find(id))
      return s;
  return {};
}
QRectF Workspace::contentBounds() const {
  QRectF r;
  for (auto &s : scripts)
    r = r.united(s->bounds.translated(s->pos));
  for (auto &c : notes)
    r = r.united(c.rect);
  return r;
}
void Workspace::clampScroll() {
  auto r = contentBounds();
  QSizeF view = QSizeF(canvasRect().size()) / zoom;
  if (r.isEmpty())
    r = QRectF(0, 0, 1, 1);
  r.adjust(-view.width() * .85, -view.height() * .85, view.width() * .85,
           view.height() * .85);
  scroll.setX(qBound(r.left(), scroll.x(), qMax(r.left(), r.right() - view.width())));
  scroll.setY(qBound(r.top(), scroll.y(), qMax(r.top(), r.bottom() - view.height())));
}
void Workspace::commit(const QString &label) {
  auto before = built;
  rebuild();
  update();
  // Custom blocks are part of the palette.
  saving = true;
  if (before != blocks)
    for (auto &id : blocks::changes(before, blocks))
      for (auto all : {&before, &blocks})
        if (all->value(id)["opcode"].toString().startsWith("procedures_prototype"))
          saving = false;
  emit edited(label, blocks, comments);
  saving = false;
  emit scriptsChanged();
}
void Workspace::setGlow(const QSet<QString> &ids) {
  if (ids == glow)
    return;
  glow = ids;
  update();
}
void Workspace::setRunning(const QSet<QString> &ids, QColor color) {
  if (ids == running && color == runningColor)
    return;
  running = ids;
  runningColor = color;
  update();
}
void Workspace::showReport(const QString &block, const QString &text) {
  report = {block, text.left(300)};
  reportTimer.start(5000);
  update();
}
void Workspace::reveal(const QString &id) {
  auto s = scriptOf(id);
  if (!s) { // it may be inside of a folded block
    bool opened = false;
    auto up = id;
    for (int guard = int(blocks.size()); guard > 0 && !up.isEmpty(); --guard) {
      auto b = blocks.value(up).toObject();
      if (up != id && b.contains("folded")) {
        b.remove("folded");
        blocks[up] = b;
        opened = true;
      }
      up = b["parent"].toString();
    }
    if (opened)
      commit(T("Unfold"));
    s = scriptOf(id);
  }
  if (!s)
    return;
  auto v = s->find(id);
  auto size = QSizeF(canvasRect().size()) / zoom;
  scroll = s->pos + v->pos - QPointF(size.width() * .3, size.height() * .35);
  clampScroll();
  flash = id;
  flashTimer.start(1400);
  update();
}
void Workspace::setWatermark(const QImage &img) {
  watermark = img;
  update();
}
void Workspace::zoomBy(double f) {
  auto c = QPointF(canvasRect().center());
  auto w = toWorld(c);
  zoom = qBound(.2, zoom * f, 4.);
  scroll = w - (c - canvasRect().topLeft()) / zoom;
  closeEditor();
  clampScroll();
  update();
}
void Workspace::resetZoom() { zoomBy(.675 / zoom); }

// ---------------------------------------------------------------- comments

void Workspace::saveComments() {
  for (auto &n : notes) {
    auto o = comments.value(n.id).toObject();
    if (!n.above) {
      o["x"] = n.rect.x();
      o["y"] = n.rect.y();
      o["width"] = n.rect.width();
      o["height"] = n.rect.height();
    }
    o["minimized"] = n.minimized;
    o["text"] = n.text;
    comments[n.id] = o;
  }
  commit(T("Edit comment"));
}
void Workspace::addComment(const QString &block, QPointF world) {
  auto id = newId();
  comments[id] = Obj{{"blockId", block.isEmpty() ? QJsonValue() : QJsonValue(block)},
                     {"x", world.x()}, {"y", world.y()}, {"width", 200}, {"height", 200},
                     {"minimized", false}, {"text", ""}};
  if (!block.isEmpty()) {
    auto b = blocks[block].toObject();
    b["comment"] = id;
    blocks[block] = b;
  }
  commit(T("Add comment"));
  for (int i = 0; i < notes.size(); ++i)
    if (notes[i].id == id)
      editComment(i);
}
void Workspace::editComment(int index) {
  auto id = notes[index].id;
  auto r = commentScreen(notes[index]);
  auto e = new QPlainTextEdit(notes[index].text, this);
  editor = e;
  e->setStyleSheet(QString("QPlainTextEdit{background:#fef49c;color:#575e75;border:0;border-radius:0;padding:0;font-size:%1px;font-weight:400;}")
                       .arg(blockFont(14 * zoom, 400).pixelSize()));
  e->setFont(blockFont(14 * zoom, 400));
  e->document()->setDocumentMargin(0); // the text stays where it is drawn
  e->setPlaceholderText(T("Say something..."));
  e->setGeometry(r.adjusted(10 * zoom, 40 * zoom, -10 * zoom, -4 * zoom).toAlignedRect());
  e->show();
  e->setFocus();
  finishEdit = [this, e, id] {
    for (auto &n : notes)
      if (n.id == id && n.text != e->toPlainText()) {
        n.text = e->toPlainText();
        saveComments();
        return;
      }
  };
}
bool Workspace::event(QEvent *e) {
  if (e->type() == QEvent::ToolTip) {
    auto h = static_cast<QHelpEvent *>(e);
    if (h->pos().x() < columnW && h->pos().y() > height() - 54) {
      QToolTip::showText(h->globalPos(), T("Add an extension"), this);
      return true;
    }
    QString text;
    if (mode == Idle && canvasRect().contains(h->pos())) {
      for (auto &n : notes)
        if (n.minimized && commentScreen(n).contains(h->pos()) && addonFlag("editor-comment-previews", "hover-view"))
          text = n.text;
      BlockView *b = nullptr;
      auto noteOf = [&](const QString &id) {
        for (auto &n : notes)
          if (n.block == id)
            return n.text;
        return QString();
      };
      if (text.isEmpty() && scriptAt(toWorld(h->pos()), &b)) {
        if (addonFlag("editor-comment-previews", "hover-view-block"))
          text = noteOf(b->id);
        if (text.isEmpty() && b->op == "procedures_call" && addonFlag("editor-comment-previews", "hover-view-procedure")) {
          auto code = blocks.value(b->id).toObject()["mutation"].toObject()["proccode"];
          for (auto v : blocks)
            if (auto o = v.toObject(); o["opcode"] == "procedures_prototype" && o["mutation"].toObject()["proccode"] == code)
              text = noteOf(o["parent"].toString());
        }
      }
    }
    if (text.isEmpty())
      QToolTip::hideText();
    else
      QToolTip::showText(h->globalPos(), text.left(1500), this);
    return true;
  }
  return QWidget::event(e);
}
