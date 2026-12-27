#include "workspace.h"
#include "addons.h"
#include <cmath>

static constexpr double flyZoom = .675;
static constexpr int columnW = 62, flyW = 250;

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
  for (auto it = comments.begin(); it != comments.end(); ++it) {
    auto o = it->toObject();
    Comment c;
    c.id = it.key();
    c.block = o["blockId"].toString();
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
}
void Workspace::setGlow(const QSet<QString> &ids) {
  if (ids == glow)
    return;
  glow = ids;
  update();
}
void Workspace::showReport(const QString &block, const QString &text) {
  report = {block, text.left(300)};
  reportTimer.start(5000);
  update();
}
void Workspace::reveal(const QString &id) {
  auto s = scriptOf(id);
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

// ---------------------------------------------------------------- palette

QVector<const Category *> Workspace::visibleCategories() const {
  QVector<const Category *> out;
  for (auto c : categories())
    if ((c->id != "list" || addonFlag("data-category-tweaks-v2", "separateListCategory")) &&
        (c->id != "vectortools" || addonOn("vector-tools")) &&
        (!c->extension || extensions.contains(c->id)))
      out << c;
  return out;
}
void Workspace::addBlock(const QString &op, const QString &cat, double &y,
                         Obj custom, const DataItem *item) {
  auto spec = findSpec(op);
  FlyItem f;
  f.category = cat;
  QString id = newId();
  Obj part;
  if (custom.isEmpty()) {
    if (!spec)
      return;
    auto b = instantiate(*spec, id, part);
    part[id] = b;
  } else
    part[id] = custom;
  // Fill dynamic menus with their first choice.
  for (auto it = part.begin(); it != part.end(); ++it) {
    auto b = it->toObject();
    auto bop = b["opcode"].toString();
    auto fields = b["fields"].toObject();
    bool touched = false;
    auto choose = [&](const QString &name, const QString &source) {
      auto a = fields.value(name).toArray();
      if (!a.at(0).toString().isEmpty())
        return;
      QPair<QString, QString> first;
      if (source == "$note")
        first = {"60", ""};
      else if (item && source == dataKinds[item->kind].menu)
        first = {item->name, item->id};
      else if (options) {
        auto list = options(source, b);
        if (!list.isEmpty())
          first = dataKindOf(source) >= 0 || source == "$broadcasts"
                      ? list.first()
                      : qMakePair(list.first().second, QString());
      }
      fields[name] = Arr{first.first, first.second.isEmpty()
                                          ? QJsonValue()
                                          : QJsonValue(first.second)};
      touched = true;
    };
    if (auto m = findMenu(bop)) {
      auto source = m->options.startsWith('$')
                        ? m->options
                        : QString();
      if (!source.isEmpty())
        choose(m->field, source);
      else if (fields.value(m->field).toArray().at(0).toString().isEmpty()) {
        fields[m->field] = Arr{splitOptions(m->options).value(0).second, QJsonValue()};
        touched = true;
      }
    } else if (auto s = findSpec(bop)) {
      for (auto &p : s->parts)
        if (p.kind == Part::Field && p.options.startsWith('$'))
          choose(p.name, p.options);
      auto in = b["inputs"].toObject();
      if (in.contains("BROADCAST_INPUT")) {
        auto first = broadcasts.value(0, {"message1", ""});
        in["BROADCAST_INPUT"] = Arr{1, Arr{11, first.first, first.second}};
        b["inputs"] = in;
        *it = b;
      }
    }
    if (touched) {
      b["fields"] = fields;
      *it = b;
    }
  }
  auto root = part[id].toObject();
  root["topLevel"] = true;
  root["x"] = 0;
  root["y"] = 0;
  part[id] = root;
  f.part = part;
  f.script = ScriptView::build(part, id);
  if (!f.script->head)
    return;
  auto head = f.script->head;
  double above = head->shape == Shape::Hat ? 16 : 0;
  double x = 10;
  if ((spec && spec->monitor) || item) {
    if (dataKindOf(op) >= 0 ||
        (spec && spec->monitor)) {
      f.check = true;
      f.checkOp = op;
      f.checkId = item ? item->id : QString();
      auto fields = root["fields"].toObject();
      for (auto k = fields.begin(); k != fields.end(); ++k)
        f.params[k.key()] = k->toArray().at(0);
      x = 40;
    }
  }
  f.y = y;
  f.h = head->h + above;
  f.script->pos = {x, above};
  y += f.h + (head->reporter() ? 12 : 20);
  fly.push_back(f);
}
void Workspace::refreshPalette() {
  buildPalette();
  update();
}
void Workspace::dataBlocks(int kind, double &y) {
  auto &info = dataKinds[kind];
  auto cat = findCategory(info.category);
  auto row = [&](int type, const QString &label, double h, const QString &action = {}) {
    FlyItem f;
    f.kind = decltype(f.kind)(type);
    f.text = label;
    f.category = type == FlyItem::Heading ? "note" : cat->id;
    f.action = action;
    f.y = y;
    f.h = h;
    y += h + (type == FlyItem::Heading ? 8 : 20);
    fly.push_back(f);
  };
  row(FlyItem::Button, kind == ListData ? T("Make a List") : kind == TableData ? T("Make a Table") : T("Make a Variable"), 60,
      kind == ListData ? "new-list" : kind == TableData ? "new-table" : "new-variable");
  const DataItem *first = nullptr;
  bool split = false, lists = false;
  for (auto &d : data) {
    lists |= d.kind == ListData;
    if (d.kind == kind) {
      if (!first)
        first = &d;
      split |= !d.global;
    }
  }
  split &= addonFlag("data-category-tweaks-v2", "separateLocalVariables");
  auto reporters = [&] {
    for (bool local : {true, false}) {
      if (split && std::any_of(data.begin(), data.end(), [&](auto &d) { return d.kind == kind && d.global != local; }))
        row(FlyItem::Heading, local ? T("For this sprite only") : T("For all sprites"), 28);
      for (auto &d : data)
        if (d.kind == kind && (split ? d.global != local : local))
          addBlock(info.reporter, cat->id, y, {}, &d);
    }
  };
  bool down = addonFlag("data-category-tweaks-v2", "moveReportersDown");
  if (!down)
    reporters();
  // Blocks before the first heading need something to work on.
  bool extra = false, shown = false;
  auto finish = [&] {
    if (down)
      reporters();
  };
  for (auto &op : cat->palette) {
    if (op.startsWith('#')) {
      if (!extra)
        finish();
      extra = true;
      y += 16;
      row(FlyItem::Heading, T(op.mid(1)), 32);
      shown = false;
    } else if (op == "-") {
      if (shown)
        y += 24;
      shown = false;
    } else if (extra || (first && (lists || !findSpec(op)->part("LIST") || kind == ListData))) {
      addBlock(op, cat->id, y, {}, extra ? nullptr : first);
      shown = true;
    }
  }
  if (!extra)
    finish();
}
void Workspace::buildPalette() {
  hoverFly = -1;
  pressFly = nullptr;
  if (mode == FlyPressed)
    mode = Idle;
  fly.clear();
  double y = 16;
  auto text = [&](int kind, const QString &label, const QString &cat,
                  const QString &action = {}) {
    FlyItem f;
    f.kind = decltype(f.kind)(kind);
    f.text = label;
    f.category = cat;
    f.action = action;
    f.y = y;
    f.h = kind == FlyItem::Heading ? 32 : 60;
    y += f.h + (kind == FlyItem::Heading ? 16 : 20);
    fly.push_back(f);
  };
  for (auto c : visibleCategories()) {
    text(FlyItem::Heading, T(c->name), c->id);
    if (c->id == "data") {
      dataBlocks(VariableData, y);
      if (!addonFlag("data-category-tweaks-v2", "separateListCategory")) {
        y += 12;
        dataBlocks(ListData, y);
      }
    } else if (c->id == "list") {
      dataBlocks(ListData, y);
    } else if (c->id == "table") {
      dataBlocks(TableData, y);
    } else if (c->id == "vectortools") {
      text(FlyItem::Button, T("Open the vector optimizer"), c->id, "optimize");
    } else if (c->id == "procedures") {
      text(FlyItem::Button, T("Make a Block"), c->id, "new-block");
      for (auto v : blocks) {
        auto b = v.toObject();
        if (b["opcode"] != "procedures_prototype")
          continue;
        auto info = ProcInfo::from(b["mutation"].toObject());
        Obj inputs;
        for (int i = 0; i < info.ids.size(); ++i)
          if (info.defaults.value(i) != "false")
            inputs[info.ids[i]] = Arr{1, Arr{10, ""}};
        addBlock("procedures_call", c->id, y,
                 Obj{{"opcode", "procedures_call"},
                     {"inputs", inputs},
                     {"fields", Obj{}},
                     {"shadow", false},
                     {"next", QJsonValue::Null},
                     {"parent", QJsonValue::Null},
                     {"mutation", info.mutation(false)}});
      }
      y += 12;
      addBlock("procedures_return", c->id, y);
    } else {
      bool shown = false;
      for (auto &op : c->palette) {
        if (op == "-") {
          if (shown)
            y += 24;
          shown = false;
          continue;
        }
        if (op.startsWith('#')) {
          y += 16;
          text(FlyItem::Heading, T(op.mid(1)), "note");
          shown = false;
          continue;
        }
        auto s = findSpec(op);
        if ((s->spriteOnly && stage) || (s->stageOnly && !stage))
          continue;
        addBlock(op, c->id, y);
        shown = true;
      }
      if (stage && c->id == "motion") {
        FlyItem f;
        f.kind = FlyItem::Heading;
        f.text = T("Stage selected: no motion blocks");
        f.category = "note";
        f.y = y;
        f.h = 32;
        y += 48;
        fly.push_back(f);
      }
    }
    y += 20;
  }
  flyHeight = y * flyZoom;
  flyScroll = qBound(0., flyScroll, qMax(0., flyHeight - height() + 40));
}
void Workspace::scrollToCategory(const QString &id) {
  for (auto &f : fly)
    if (f.kind == FlyItem::Heading && f.category == id) {
      category = id;
      flyScroll = qBound(0., f.y * flyZoom - 8, qMax(0., flyHeight - height() + 40));
      update();
      return;
    }
}
double Workspace::categoryStep(qsizetype count) const {
  return qBound(38., double(height() - 54) / double(qMax<qsizetype>(1, count)), 48.);
}
const Category *Workspace::categoryAt(QPointF pos) const {
  if (pos.x() >= columnW || pos.y() >= height() - 54)
    return nullptr;
  auto list = visibleCategories();
  return list.value(int((pos.y() + columnScroll) / categoryStep(list.size())));
}
Workspace::FlyItem *Workspace::flyAt(QPointF pos) {
  if (pos.x() < columnW || pos.x() >= paletteWidth())
    return nullptr;
  double x = (pos.x() - columnW) / flyZoom, y = (pos.y() + flyScroll) / flyZoom;
  for (auto &f : fly) {
    if (y < f.y - 4 || y > f.y + f.h + 10)
      continue;
    if (f.kind == FlyItem::Button)
      return x > 10 && x < flyW / flyZoom - 24 ? &f : nullptr;
    if (f.kind == FlyItem::Block) {
      if (f.check && x < 36)
        return &f;
      if (f.script->hit(QPointF(x, y - f.y) - f.script->pos))
        return &f;
    }
  }
  return nullptr;
}

// ---------------------------------------------------------------- painting

QRectF Workspace::zoomButton(int i) const {
  return QRectF(width() - 57, height() - 146 + i * 44, 36, 36);
}
QRectF Workspace::vBar() const {
  auto r = contentBounds();
  QRectF c(canvasRect());
  double view = c.height() / zoom;
  r.adjust(0, -view * .85, 0, view * .85);
  double f = view / qMax(view, r.height()), t = (scroll.y() - r.top()) / qMax(1., r.height());
  double len = qMax(30., c.height() * f);
  return {c.right() - 8, qBound(2., t * c.height(), c.height() - len - 2), 6, len};
}
QRectF Workspace::hBar() const {
  auto r = contentBounds();
  QRectF c(canvasRect());
  double view = c.width() / zoom;
  r.adjust(-view * .85, 0, view * .85, 0);
  double f = view / qMax(view, r.width()), t = (scroll.x() - r.left()) / qMax(1., r.width());
  double len = qMax(30., c.width() * f);
  return {qBound(c.left() + 2, c.left() + t * c.width(), c.right() - len - 2),
          c.bottom() - 7, len, 6};
}
QRectF Workspace::flyBar() const {
  double h = height();
  double len = qMax(30., h * h / qMax(h, flyHeight));
  double span = qMax(1., flyHeight + 40 - h);
  return {double(paletteWidth() - 9), 2 + (h - len - 4) * qMin(1., flyScroll / span), 6, len};
}
void Workspace::drawScrollbars(QPainter &p) {
  p.setPen(Qt::NoPen);
  auto c = theme().scrollbar;
  c.setAlpha(210);
  p.setBrush(c);
  for (auto r : {vBar(), hBar(), flyBar()})
    p.drawRoundedRect(r, 3, 3);
}
void Workspace::drawCanvas(QPainter &p) {
  auto c = canvasRect();
  p.save();
  p.setClipRect(c);
  p.fillRect(c, theme().workspace);
  if (grid) {
    double step = 40 * zoom;
    while (step < 14)
      step *= 2;
    double ox = std::fmod(-scroll.x() * zoom, step), oy = std::fmod(-scroll.y() * zoom, step);
    // One dot is drawn once and then repeated.
    double size = qMax(1.5, 2 * zoom), ratio = devicePixelRatioF();
    int box = int(std::ceil(size * ratio)) + 1;
    static QPixmap dot;
    static QString drawnAs;
    if (auto as = QString("%1 %2 %3").arg(size).arg(ratio).arg(theme().grid.rgba()); as != drawnAs) {
      drawnAs = as;
      dot = QPixmap(box, box);
      dot.fill(Qt::transparent);
      QPainter q(&dot);
      q.setRenderHint(QPainter::Antialiasing);
      q.setPen(Qt::NoPen);
      q.setBrush(theme().grid);
      q.drawEllipse(QPointF(box / 2., box / 2.), size * ratio / 2, size * ratio / 2);
    }
    QVector<QPainter::PixmapFragment> dots;
    for (double x = c.left() + ox - step; x < c.right(); x += step)
      for (double y = c.top() + oy - step; y < c.bottom(); y += step)
        dots << QPainter::PixmapFragment::create(QPointF(std::round(x * ratio), std::round(y * ratio)) / ratio,
                                                 QRectF(0, 0, box, box), 1 / ratio, 1 / ratio);
    p.drawPixmapFragments(dots.constData(), int(dots.size()), dot);
  }
  if (!watermark.isNull()) {
    auto s = watermark.size().scaled(60, 60, Qt::KeepAspectRatio);
    p.setOpacity(.4);
    p.drawImage(QRectF(QPointF(c.right() - 14 - s.width(), c.top() + 20), s), watermark);
    p.setOpacity(1);
  }
  QRectF visible(toWorld(c.topLeft()), QSizeF(c.size()) / zoom);
  for (auto &n : notes) { // connectors go beneath blocks
    if (n.block.isEmpty())
      continue;
    if (auto s = scriptOf(n.block)) {
      auto v = s->find(n.block);
      auto a = s->pos + v->pos + QPointF(v->w, 20), b = n.rect.topLeft() + QPointF(0, 16);
      if (!QRectF(a, b).normalized().adjusted(-4, -4, 4, 4).intersects(visible))
        continue;
      p.setPen(QPen(QColor("#bca903"), 1.4));
      p.drawLine(toScreen(a), toScreen(b));
    }
  }
  p.save();
  // Whole pixels keep the text crisp while scrolling.
  double ratio = devicePixelRatioF();
  auto origin = (QPointF(c.topLeft()) - scroll * zoom) * ratio;
  p.translate(QPointF(std::round(origin.x()), std::round(origin.y())) / ratio);
  p.scale(zoom, zoom);
  for (auto &s : scripts) {
    if (preview && s->root == previewRoot)
      continue;
    if (s->bounds.translated(s->pos).intersects(visible))
      s->paint(p, s->find(flash) ? flash : s->find(selected) ? selected : QString(),
               glow.contains(s->root), visible.translated(-s->pos));
  }
  if (preview)
    preview->paint(p);
  if (target.kind == Target::Input) {
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(Qt::white, 4));
    p.drawPath(reporterPath(target.shape, target.highlight.width(),
                            target.highlight.height())
                   .translated(target.highlight.topLeft()));
  }
  p.restore();
  for (auto &n : notes) {
    auto r = commentScreen(n);
    if (!r.intersects(QRectF(c)))
      continue;
    p.setPen(QPen(QColor("#bca903"), 1));
    p.setBrush(QColor("#fef49c"));
    p.drawRoundedRect(r, 4, 4);
    double head = 32 * zoom;
    QPainterPath top;
    top.addRoundedRect(QRectF(r.left(), r.top(), r.width(), head), 4, 4);
    p.fillPath(top, QColor("#e4db8c"));
    drawIcon(p, n.minimized ? "forward" : "backward",
             {r.left() + 6 * zoom, r.top() + 6 * zoom, 20 * zoom, 20 * zoom}, QColor("#575e75"));
    drawIcon(p, "close",
             {r.right() - 26 * zoom, r.top() + 7 * zoom, 18 * zoom, 18 * zoom}, QColor("#575e75"));
    p.setPen(QColor("#575e75"));
    p.setFont(blockFont(14 * zoom, 400));
    if (n.minimized)
      p.drawText(QRectF(r.left() + 32 * zoom, r.top(), r.width() - 62 * zoom, head),
                 Qt::AlignVCenter | Qt::TextSingleLine,
                 QFontMetricsF(p.font()).elidedText(n.text.section('\n', 0, 0), Qt::ElideRight, r.width() - 62 * zoom));
    else {
      p.save();
      p.setClipRect(r.adjusted(8 * zoom, head, -8 * zoom, -4));
      p.drawText(r.adjusted(10 * zoom, head + 8 * zoom, -10 * zoom, 4000),
                 Qt::TextWordWrap, n.text.isEmpty() ? T("Say something...") : n.text);
      p.restore();
      p.setPen(QPen(QColor("#bca903"), 1.4));
      for (int k = 4; k <= 10; k += 3)
        p.drawLine(QPointF(r.right() - k, r.bottom() - 3), QPointF(r.right() - 3, r.bottom() - k));
    }
  }
  for (int i = 0; i < 3; ++i) {
    auto r = zoomButton(i);
    p.setPen(QPen(theme().border, 1.6));
    p.setBrush(theme().dark ? (hoverZoom == i ? QColor("#333333") : QColor("#111111"))
                            : (hoverZoom == i ? QColor("#e9eef2") : QColor(Qt::white)));
    p.drawEllipse(r);
    auto fg = theme().dark ? QColor("#aaaaaa") : theme().text;
    drawIcon(p, i == 0 ? "zoomin" : i == 1 ? "zoomout" : "equal", r.adjusted(9, 9, -9, -9), fg);
  }
  p.restore();
}
void Workspace::drawPalette(QPainter &p) {
  auto &t = theme();
  int h = height();
  p.save();
  p.setClipRect(QRect(0, 0, paletteWidth(), h));
  p.fillRect(0, 0, paletteWidth(), h, t.toolbox);
  p.save();
  p.setClipRect(QRect(columnW, 0, flyW, h));
  p.translate(columnW, -std::round(flyScroll * devicePixelRatioF()) / devicePixelRatioF());
  p.scale(flyZoom, flyZoom);
  double top = flyScroll / flyZoom - 60, bottom = (flyScroll + h) / flyZoom + 60;
  for (auto &f : fly) {
    if (f.y + f.h < top || f.y > bottom)
      continue;
    if (f.kind == FlyItem::Heading) {
      bool note = f.category == "note";
      p.setFont(blockFont(note ? 16 : 18.6, note ? 400 : 700));
      p.setPen(note ? t.toolboxText : t.dark ? QColor(Qt::white) : t.text);
      p.drawText(QRectF(11, f.y, 340, f.h), Qt::AlignVCenter, f.text);
    } else if (f.kind == FlyItem::Button) {
      p.setPen(QPen(t.border, 1.5));
      p.setBrush(t.dark ? QColor("#1e1e1e") : QColor(Qt::white));
      p.drawRoundedRect(QRectF(11, f.y + 4, 330, 48), 6, 6);
      p.setFont(blockFont(16, 500));
      p.setPen(t.text);
      p.drawText(QRectF(11, f.y + 4, 330, 48), Qt::AlignCenter, f.text);
    } else {
      p.save();
      p.translate(0, f.y);
      if (f.check) {
        bool on = monitorShown && monitorShown(f.checkOp, f.checkId, f.params);
        QRectF box(10, f.script->pos.y() + f.script->head->h / 2 - 10, 20, 20);
        p.setPen(QPen(on ? t.accent : t.dark ? QColor("#888888") : QColor("#c6c6c6"), 1.5));
        p.setBrush(on ? t.accent : t.dark ? QColor("#1e1e1e") : QColor(Qt::white));
        p.drawRoundedRect(box, 4, 4);
        if (on) {
          p.setPen(QPen(Qt::white, 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
          p.drawPolyline(QPolygonF{box.topLeft() + QPointF(5, 10), box.topLeft() + QPointF(9, 14),
                                   box.topLeft() + QPointF(15, 6)});
        }
      }
      f.script->paint(p, {}, false);
      p.restore();
    }
  }
  p.restore();
  p.fillRect(0, 0, columnW, h, t.toolbox);
  auto list = visibleCategories();
  double step = categoryStep(list.size()), most = qMax(0., list.size() * step - (h - 54));
  if (columnFor != category) { // keep the current one in sight
    columnFor = category;
    for (int i = 0; i < list.size(); ++i)
      if (list[i]->id == category)
        columnScroll = qBound((i + 1) * step - (h - 54), columnScroll, i * step);
  }
  columnScroll = qBound(0., columnScroll, most);
  for (int i = 0; i < list.size(); ++i) {
    QRectF r(0, i * step - columnScroll, columnW - 1, step);
    if (r.bottom() < 0 || r.top() > h - 54)
      continue;
    auto c = list[i];
    if (c->id == category)
      p.fillRect(r, t.toolboxSelected);
    p.setPen(QPen(c->tertiary, 1));
    p.setBrush(c->primary);
    p.drawEllipse(QPointF(r.center().x(), r.top() + step * .5 - 7.5), 9.5, 9.5);
    p.setPen(t.toolboxText);
    p.setFont(blockFont(10.4, 400));
    p.drawText(QRectF(0, r.top() + step * .5 + 3, columnW, 16), Qt::AlignCenter,
               QFontMetrics(p.font()).elidedText(T(c->name), Qt::ElideRight, columnW - 2));
  }
  p.fillRect(QRect(0, h - 54, columnW, 54), t.accent);
  drawIcon(p, "extension", QRectF(18, h - 41, 27, 27), Qt::white);
  p.setPen(t.border);
  p.drawLine(columnW - 1, 0, columnW - 1, h - 54);
  p.drawLine(paletteWidth() - 1, 0, paletteWidth() - 1, h);
  p.restore();
}
void Workspace::paintEvent(QPaintEvent *e) {
  QPainter p(this);
  p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing |
                   QPainter::SmoothPixmapTransform);
  if (e->region().intersects(canvasRect()))
    drawCanvas(p);
  if (e->region().intersects(QRect(0, 0, paletteWidth(), height())))
    drawPalette(p);
  drawScrollbars(p);
  drawHoveredBlock(p);
  // Round corners. Painting over them is far cheaper than clipping to them.
  QPainterPath corners, inside;
  inside.setFillRule(Qt::WindingFill);
  inside.addRoundedRect(QRectF(rect()), 7, 7);
  inside.addRect(0, 0, 20, 20);
  corners.addRect(QRectF(rect()));
  static QPainterPath cut;
  static QSize cutFor;
  if (cutFor != size()) {
    cutFor = size();
    cut = corners.subtracted(inside);
  }
  p.fillPath(cut, theme().back);
  if (!report.block.isEmpty()) {
    auto s = scriptOf(report.block);
    QRectF anchor;
    if (s) {
      auto v = s->find(report.block);
      anchor = QRectF(toScreen(s->pos + v->pos), QSizeF(v->w, v->h) * zoom);
    } else
      for (auto &f : fly)
        if (f.script && f.script->root == report.block)
          anchor = QRectF(columnW + f.script->pos.x() * flyZoom,
                          (f.y + f.script->pos.y()) * flyZoom - flyScroll,
                          f.script->head->w * flyZoom, f.script->head->h * flyZoom);
    if (!anchor.isNull()) {
      p.setFont(blockFont(13, 500));
      auto text = report.text.isEmpty() ? " " : report.text;
      auto box = QFontMetricsF(p.font()).boundingRect(QRectF(0, 0, 300, 400), Qt::TextWordWrap, text);
      QRectF r(0, 0, qMax(44., box.width() + 26), box.height() + 16);
      r.moveCenter({anchor.center().x(), anchor.bottom() + 12 + r.height() / 2});
      QPainterPath path;
      path.addRoundedRect(r, 5, 5);
      QPainterPath tip;
      tip.addPolygon(QPolygonF{{r.center().x() - 8, r.top() + 1}, {r.center().x(), r.top() - 8},
                               {r.center().x() + 8, r.top() + 1}, {r.center().x() - 8, r.top() + 1}});
      p.setPen(QPen(theme().border, 1));
      p.setBrush(theme().dark ? QColor("#111111") : QColor(Qt::white));
      p.drawPath(path.united(tip));
      p.setPen(theme().text);
      p.drawText(r, Qt::AlignCenter | Qt::TextWordWrap, text);
    }
  }
  if (dragView && mode == Dragging) {
    p.setClipping(false);
    p.save();
    p.translate(canvasRect().topLeft());
    p.scale(zoom, zoom);
    p.translate(-scroll);
    p.save();
    p.translate(3, 5);
    p.setOpacity(.25);
    for (auto &b : dragView->all)
      p.fillPath(b->path.translated(dragView->pos + b->pos), Qt::black);
    p.restore();
    dragView->paint(p);
    p.restore();
  }
}
void Workspace::drawHoveredBlock(QPainter &p) {
  if (mode != Idle || hoverFly < 0 || hoverFly >= int(fly.size()) || !fly[size_t(hoverFly)].script)
    return;
  auto &f = fly[size_t(hoverFly)];
  p.save();
  p.setClipRect(QRect(columnW, 0, width() - columnW, height()), Qt::IntersectClip);
  p.translate(columnW, -flyScroll + f.y * flyZoom);
  p.scale(flyZoom, flyZoom);
  p.save();
  p.translate(3, 5);
  p.setOpacity(.25);
  for (auto &b : f.script->all)
    p.fillPath(b->path.translated(f.script->pos + b->pos), Qt::black);
  p.restore();
  f.script->paint(p, {}, false);
  p.restore();
}
void Workspace::resizeEvent(QResizeEvent *) {
  closeEditor();
  clampScroll();
  flyScroll = qBound(0., flyScroll, qMax(0., flyHeight - height() + 40));
}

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
      mode = MovingNote;
    } else if (pos.x() > r.right() - 14 && pos.y() > r.bottom() - 14)
      mode = SizingNote;
    else
      editComment(i);
    noteGrab = toWorld(pos) - notes[i].rect.topLeft();
    return;
  }
  BlockView *b = nullptr;
  if (scriptAt(toWorld(pos), &b)) {
    pressBlock = b->id;
    pressShift = addonOn("block-cherry-picking") &&
                 bool(e->modifiers() & Qt::ControlModifier) != addonFlag("block-cherry-picking", "invertDrag");
    pressAlt = addonOn("block-duplicate") && e->modifiers() & Qt::AltModifier;
    selected = b->id;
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
    } else if (z >= 0)
      shape = Qt::PointingHandCursor;
    else if (BlockView *b = nullptr; auto s = scriptAt(toWorld(pos), &b)) {
      auto item = ScriptView::itemAt(b, toWorld(pos) - s->pos);
      shape = item && item->kind == ViewItem::Literal && item->literal != 9
                  ? Qt::IBeamCursor : Qt::OpenHandCursor;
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
  else if (was == Pressed) {
    auto world = toWorld(pos);
    BlockView *b = nullptr;
    auto s = scriptAt(world, &b);
    if (!s)
      return;
    if (auto item = ScriptView::itemAt(b, world - s->pos);
        item && item->kind != ViewItem::BoolSlot && item->kind != ViewItem::Icon &&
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
      if (accepts && b->shape != Shape::Cap && better(p + QPointF(0, b->h), at) &&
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
  dragView->pos = toWorld(pos) - dragOffset;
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

// ---------------------------------------------------------------- inputs

void Workspace::closeEditor() {
  if (auto f = std::exchange(finishEdit, nullptr))
    f();
  if (editor) {
    auto w = editor.data();
    editor = nullptr;
    w->hide();
    w->deleteLater();
  }
}
void Workspace::editItem(const QString &block, const ViewItem &item, QRectF screen,
                         double scale) {
  if (item.kind == ViewItem::Literal && item.literal == 9) {
    picker->disconnect(this);
    connect(picker, &ColorPicker::picked, this, [this, block, name = item.name](QColor c) {
      setLiteral(block, name, c.name());
    });
    picker->open(item.swatch, mapToGlobal(screen.bottomLeft().toPoint() + QPoint(0, 6)));
  } else if (item.kind == ViewItem::Literal || item.source == "$note")
    editText(block, item, screen, scale);
  else if (item.source == "$keys")
    pickKey(block, item, screen);
  else
    pickMenu(block, item, screen);
}
void Workspace::editText(const QString &block, const ViewItem &item, QRectF screen,
                         double scale) {
  auto e = new QLineEdit(item.text, this);
  editor = e;
  bool numeric = item.literal >= 4 && item.literal <= 8;
  if (numeric || item.source == "$note")
    e->setValidator(new QRegularExpressionValidator(
        QRegularExpression(item.literal == 6 ? "[0-9eExXa-fA-F+.Infity-]*" : "[0-9eExXa-fA-F+.Infity-]*"), e));
  e->setFont(blockFont(16 * scale, 500));
  e->setAlignment(Qt::AlignCenter);
  auto c = categoryOf(blocks.value(block).toObject()["opcode"].toString());
  e->setStyleSheet(QString("QLineEdit{background:white;color:#575e75;border:1px solid %1;"
                           "border-radius:%2px;padding:0;min-height:0;font-size:%3px;font-weight:500;}")
                       .arg(c.tertiary.name()).arg(int(screen.height() / 2)).arg(int(16 * scale + .5)));
  auto fit = [e, screen, scale] {
    double w = qMax(screen.width(), QFontMetricsF(e->font()).horizontalAdvance(e->text()) + 26 * scale);
    e->setGeometry(QRectF(screen.topLeft(), QSizeF(w, screen.height())).toAlignedRect());
  };
  fit();
  connect(e, &QLineEdit::textChanged, this, fit);
  bool field = item.source == "$note";
  finishEdit = [this, e, block, item, field] {
    if (e->text() == item.text)
      return;
    if (field)
      setField(block, item, e->text(), {});
    else
      setLiteral(block, item.name, e->text());
  };
  connect(e, &QLineEdit::editingFinished, this, [this, e] {
    if (editor == e)
      closeEditor();
  });
  e->show();
  e->setFocus();
  e->selectAll();
  if (item.literal == 8 || field) {
    // Quick picks sit under the field: a dial for angles, keys for notes.
    auto pop = new QWidget(this);
    pop->setObjectName("panel");
    pop->setAttribute(Qt::WA_StyledBackground);
    pop->setStyleSheet("QWidget#panel{background:" + c.primary.name() + ";border-radius:6px;}");
    auto l = new QHBoxLayout(pop);
    l->setContentsMargins(6, 6, 6, 6);
    if (field) {
      l->setSpacing(1);
      static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B", "C"};
      int octave = qBound(0, item.text.toInt() / 12, 10) * 12;
      for (int k = 0; k <= 12; ++k) {
        auto b = new QPushButton(names[k]);
        bool sharp = strlen(names[k]) > 1;
        b->setFixedSize(22, 60);
        b->setFocusPolicy(Qt::NoFocus);
        b->setStyleSheet(QString("QPushButton{background:%1;color:%2;border-radius:3px;padding:0;font-size:10px;}")
                             .arg(sharp ? "#333" : "white", sharp ? "white" : "#575e75"));
        connect(b, &QPushButton::clicked, e, [e, n = octave + k] { e->setText(QString::number(n)); });
        l->addWidget(b);
      }
    } else {
      auto dial = new QDial;
      dial->setRange(-179, 180);
      dial->setWrapping(true);
      dial->setNotchesVisible(true);
      dial->setSingleStep(15);
      dial->setFixedSize(110, 110);
      dial->setFocusPolicy(Qt::NoFocus);
      dial->setValue(int(item.text.toDouble()));
      connect(dial, &QDial::valueChanged, e, [e](int v) { e->setText(QString::number(qRound(v / 15.) * 15)); });
      l->addWidget(dial);
    }
    pop->adjustSize();
    int x = qBound(0, int(screen.center().x()) - pop->width() / 2, width() - pop->width());
    int y = int(screen.bottom()) + 8;
    if (y + pop->height() > height())
      y = int(screen.top()) - 8 - pop->height();
    pop->move(x, y);
    pop->show();
    connect(e, &QObject::destroyed, pop, &QWidget::deleteLater);
  }
}
void Workspace::setLiteral(const QString &block, const QString &name, const QString &value,
                           const QString &id, bool) {
  auto b = blocks.value(block).toObject();
  auto in = b["inputs"].toObject();
  auto a = in.value(name).toArray();
  int slot = a.at(1).isArray() ? 1 : 2;
  auto lit = a.at(slot).toArray();
  if (lit.isEmpty()) {
    auto s = findSpec(b["opcode"].toString());
    auto p = s ? s->part(name) : nullptr;
    lit = Arr{p && p->literal ? p->literal : 10, ""};
    a = Arr{1, lit};
    slot = 1;
  }
  lit[1] = value;
  if (lit.at(0).toInt() == 11) {
    while (lit.size() < 3)
      lit.append("");
    lit[2] = id;
  }
  a[slot] = lit;
  in[name] = a;
  b["inputs"] = in;
  blocks[block] = b;
  commit(T("Edit input"));
}
void Workspace::setField(const QString &block, const ViewItem &item, const QString &value,
                         const QString &id) {
  auto key = item.shadow.isEmpty() ? block : item.shadow;
  auto b = blocks.value(key).toObject();
  auto f = b["fields"].toObject();
  auto name = item.name;
  if (!item.shadow.isEmpty())
    if (auto m = findMenu(b["opcode"].toString()))
      name = m->field;
  f[name] = Arr{value, id.isEmpty() ? QJsonValue() : QJsonValue(id)};
  b["fields"] = f;
  if (b["opcode"] == "control_stop") {
    bool more = value == "other scripts in sprite";
    auto m = b["mutation"].toObject();
    m["tagName"] = "mutation";
    m["children"] = Arr{};
    m["hasnext"] = more ? "true" : "false";
    b["mutation"] = m;
    auto next = b["next"].toString();
    if (!more && !next.isEmpty()) {
      b["next"] = QJsonValue::Null;
      blocks[key] = b;
      auto s = scriptOf(block);
      blocks::placeTop(blocks, next, s ? s->pos + s->find(next)->pos + QPointF(40, 40) : QPointF());
    }
  }
  blocks[key] = b;
  commit(T("Edit field"));
}
// Waits for the key that the block is to use.
class KeyCatcher : public QFrame {
public:
  KeyCatcher(QWidget *parent, const QString &now, const Category &c, std::function<void(QString)> fn)
      : QFrame(parent, Qt::Popup), done(std::move(fn)) {
    setAttribute(Qt::WA_DeleteOnClose);
    setObjectName("keys");
    setStyleSheet(QString("QFrame#keys{background:%1;border:1px solid %2;border-radius:6px;}QLabel{color:white;}"
                          "QPushButton{color:white;border:1px solid rgba(255,255,255,0.5);border-radius:4px;padding:5px 12px;}"
                          "QPushButton:hover{background:%3;}")
                      .arg(c.primary.name(), c.tertiary.name(), c.secondary.name()));
    auto l = new QVBoxLayout(this);
    l->setContentsMargins(16, 12, 16, 12);
    l->setSpacing(8);
    auto big = new QLabel(T("Press a key"));
    big->setStyleSheet("font-size:15px;font-weight:bold;");
    big->setAlignment(Qt::AlignCenter);
    l->addWidget(big);
    auto small = new QLabel(T("Now: %1").arg(menuLabel("$keys", now)));
    small->setAlignment(Qt::AlignCenter);
    l->addWidget(small);
    auto any = new QPushButton(T("Any key"));
    any->setFocusPolicy(Qt::NoFocus);
    connect(any, &QPushButton::clicked, this, [this] { choose("any"); });
    l->addWidget(any);
    setFocusPolicy(Qt::StrongFocus);
  }

protected:
  void keyPressEvent(QKeyEvent *e) override {
    if (auto n = keyName(e); !n.isEmpty() && !e->isAutoRepeat())
      choose(n);
  }
  bool focusNextPrevChild(bool) override { return false; } // Tab is a key as well
  bool event(QEvent *e) override {
    if (e->type() == QEvent::ShortcutOverride) {
      e->accept();
      return true;
    }
    return QFrame::event(e);
  }

private:
  void choose(const QString &name) {
    if (auto fn = std::exchange(done, nullptr)) {
      close();
      fn(name);
    }
  }
  std::function<void(QString)> done;
};
void Workspace::pickKey(const QString &block, const ViewItem &item, QRectF screen) {
  auto c = categoryOf(blocks.value(block).toObject()["opcode"].toString());
  auto now = item.text;
  for (auto &o : options("$keys", {}))
    if (o.first == item.text)
      now = o.second;
  auto k = new KeyCatcher(this, now, c, [this, block, item](const QString &name) { setField(block, item, name, {}); });
  k->adjustSize();
  k->move(mapToGlobal(screen.bottomLeft().toPoint() + QPoint(0, 5)));
  k->show();
  k->setFocus();
}
void Workspace::pickMenu(const QString &block, const ViewItem &item, QRectF screen) {
  auto b = blocks.value(block).toObject();
  int kind = dataKindOf(item.source);
  bool data = kind >= 0 || item.source == "$broadcasts";
  auto list = item.source.startsWith('$') ? options(item.source, b) : splitOptions(item.source);
  QMenu menu(this);
  auto c = categoryOf(b["opcode"].toString());
  menu.setStyleSheet(QString("QMenu{background:%1;color:white;border:1px solid %2;border-radius:4px;"
                             "menu-scrollable:1;}QMenu::item{padding:7px 24px 7px 24px;font-weight:500;"
                             "font-size:13px;}QMenu::item:selected{background:%3;}"
                             "QMenu::separator{background:%2;}")
                         .arg(c.primary.name(), c.tertiary.name(), c.secondary.name()));
  for (auto &o : list) {
    auto a = menu.addAction(QString(data ? o.first : o.first).replace('&', "&&"));
    a->setCheckable(true);
    a->setChecked(o.first == item.text);
    a->setData(QVariantList{data ? o.first : o.second, data ? o.second : QString()});
  }
  auto extra = [&](const QString &label, const QString &action) {
    menu.addAction(label)->setData(action);
  };
  if (addonOn("editor-searchable-dropdowns") && list.size() > 7) {
    auto box = new QWidgetAction(&menu);
    auto field = new QLineEdit;
    field->setPlaceholderText(T("Search"));
    field->setAccessibleName(T("Search"));
    field->setStyleSheet("QLineEdit{background:white;color:#575e75;border-radius:4px;margin:4px 8px;min-height:24px;padding:0 6px;}");
    box->setDefaultWidget(field);
    auto all = menu.actions();
    menu.insertAction(all.first(), box);
    connect(field, &QLineEdit::textChanged, &menu, [all, &menu](const QString &t) {
      QAction *best = nullptr;
      for (auto a : all) {
        a->setVisible(a->text().contains(t.trimmed(), Qt::CaseInsensitive));
        if (!best && a->isVisible())
          best = a;
      }
      menu.setActiveAction(best);
    });
    connect(field, &QLineEdit::returnPressed, &menu, [&menu] {
      if (auto a = menu.activeAction()) {
        a->trigger();
        menu.close();
      }
    });
    connect(&menu, &QMenu::aboutToShow, field, [field] { field->setFocus(); }, Qt::QueuedConnection);
  }
  if (item.source == "$localvars") {
    menu.addSeparator();
    extra(T("Make a Variable"), "new-variable");
  }
  QString currentId;
  if (data) {
    for (auto &o : list)
      if (o.first == item.text)
        currentId = o.second;
    menu.addSeparator();
    if (item.source == "$broadcasts") {
      extra(T("New message"), "new-broadcast");
      if (addonOn("rename-broadcasts"))
        extra(T("Rename message"), "rename-broadcast");
    } else {
      extra(kind == ListData ? T("Rename list") : kind == TableData ? T("Rename table") : T("Rename variable"), "rename-variable");
      extra((kind == ListData ? T("Delete the list \"%1\"") : kind == TableData ? T("Delete the table \"%1\"") : T("Delete the variable \"%1\"")).arg(item.text), "delete-variable");
    }
  }
  // Enter in the search field triggers an action without exec() returning it.
  QAction *chosen = nullptr;
  connect(&menu, &QMenu::triggered, &menu, [&](QAction *t) { chosen = t; });
  auto a = menu.exec(mapToGlobal(screen.bottomLeft().toPoint() + QPoint(0, 5)));
  if (!a)
    a = chosen;
  if (!a || !a->data().isValid())
    return;
  if (a->data().typeId() == QMetaType::QString) {
    auto action = a->data().toString();
    if (action == "new-broadcast") {
      bool ok = false;
      auto name = askText(window(), T("New Message"), T("New message name:"), {}, &ok).trimmed();
      if (!ok || name.isEmpty())
        return;
      auto id = newId();
      for (auto &o : broadcasts)
        if (o.first.compare(name, Qt::CaseInsensitive) == 0) {
          name = o.first;
          id = o.second;
        }
      emit request("add-broadcast", id + "\n" + name);
      if (item.kind == ViewItem::Menu)
        setLiteral(block, item.name, name, id);
      else
        setField(block, item, name, id);
    } else
      emit request(action, currentId);
    return;
  }
  auto v = a->data().toList();
  auto value = v[0].toString(), id = v[1].toString();
  if (item.source == "$broadcasts" && item.kind == ViewItem::Menu)
    setLiteral(block, item.name, value, id);
  else
    setField(block, item, value, id);
}

// ---------------------------------------------------------------- menus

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
  switchMenu(m, id);
  auto pack = m.addAction(T("Save to Backpack"));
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
  } else if (a == copy)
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
  auto tidy = m.addAction(T("Clean up Blocks"));
  auto note = m.addAction(T("Add Comment"));
  m.addSeparator();
  int count = 0;
  for (auto v : blocks)
    count += !v.toObject()["shadow"].toBool();
  auto del = m.addAction(QString(T("Delete %1 Blocks")).arg(count));
  del->setEnabled(count);
  auto a = m.exec(global);
  if (a == undo)
    emit undoRequested();
  else if (a == redo)
    emit redoRequested();
  else if (a == paste)
    pasteBlock(toWorld(press));
  else if (a == tidy)
    cleanUp();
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
void Workspace::cleanUp() {
  auto list = scripts;
  bool columns = addonFlag("editor-devtools", "enableCleanUpPlus");
  std::stable_sort(list.begin(), list.end(), [=](auto &a, auto &b) {
    if (!columns)
      return a->pos.y() < b->pos.y();
    // Read in rough columns, then downwards.
    int ca = int(std::floor(a->pos.x() / 500)), cb = int(std::floor(b->pos.x() / 500));
    return ca != cb ? ca < cb : a->pos.y() < b->pos.y();
  });
  double x = 0, y = 0, widest = 0;
  int column = INT_MIN;
  for (auto &s : list) {
    int c = columns ? int(std::floor(s->pos.x() / 500)) : 0;
    if (c != column && column != INT_MIN) {
      x += widest + 80;
      y = widest = 0;
    }
    column = c;
    auto b = blocks[s->root].toObject();
    b["x"] = std::round(x);
    b["y"] = std::round(y - s->bounds.top());
    blocks[s->root] = b;
    y += s->bounds.height() + 60;
    widest = qMax(widest, s->bounds.width());
  }
  scroll = {-50, -45};
  commit(T("Clean up"));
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

// ---------------------------------------------------------------- comments

void Workspace::saveComments() {
  for (auto &n : notes) {
    auto o = comments.value(n.id).toObject();
    o["x"] = n.rect.x();
    o["y"] = n.rect.y();
    o["width"] = n.rect.width();
    o["height"] = n.rect.height();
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
  e->setStyleSheet("QPlainTextEdit{background:#fef49c;color:#575e75;border:0;border-radius:0;}");
  e->setFont(blockFont(14 * zoom, 400));
  e->setPlaceholderText(T("Say something..."));
  e->setGeometry(r.adjusted(5 * zoom, 34 * zoom, -5 * zoom, -8 * zoom).toAlignedRect());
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
