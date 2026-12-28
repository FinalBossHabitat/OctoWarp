#include "runtime/vm.h"
#include "drawing/fonts.h"
#include <QFontDatabase>
#include <cmath>

// ---------------------------------------------------------------- project

VM::VM() { clock.start(); }
VM::~VM() = default;

void VM::buildSprite(Sprite &s, const Obj &t, const QSet<QString> *keys) {
  auto want = [&](const char *k) { return !keys || keys->contains(k); };
  s.name = t["name"].toString();
  s.stage = t["isStage"].toBool();
  if (want("costumes")) {
    QVector<CostumeP> old = s.costumes;
    s.costumes.clear();
    for (auto v : t["costumes"].toArray()) {
      auto o = v.toObject();
      auto c = std::make_shared<Costume>();
      c->name = o["name"].toString();
      c->key = assetKey(o);
      c->center = {o["rotationCenterX"].toDouble(),
                   o["rotationCenterY"].toDouble()};
      c->resolution = qMax(1., o["bitmapResolution"].toDouble(1));
      for (auto &p : old)
        if (p->key == c->key && p->center == c->center && p->loaded &&
            p->resolution == c->resolution) {
          auto name = c->name;
          c = std::make_shared<Costume>(*p);
          c->name = name;
          break;
        }
      s.costumes << c;
    }
  }
  if (want("sounds")) {
    auto old = s.sounds;
    s.sounds.clear();
    for (auto v : t["sounds"].toArray()) {
      auto o = v.toObject();
      SoundDef d{o["name"].toString(), assetKey(o), {}, false};
      for (auto &p : old)
        if (p.key == d.key && p.loaded) {
          d.clip = p.clip;
          d.job = p.job;
          d.loaded = true;
        }
      s.sounds << d;
    }
  }
  if (want("blocks") || want("variables") || want("lists") || want("tables")) {
    s.unit = std::make_shared<Unit>();
    s.unit->blocks = t["blocks"].toObject();
  }
}
void VM::loadData(Target &t, const Obj &json) {
  auto &s = *t.sprite;
  auto apply = [&](const char *key, bool list) {
    auto all = json[QLatin1String(key)].toObject();
    auto &ids = list ? s.listIds : s.varIds;
    for (int i = 0; i < ids.size(); ++i)
      if (!all.contains(ids[i]))
        ids[i] = QString();
    for (auto it = all.begin(); it != all.end(); ++it) {
      auto a = it->toArray();
      int i = int(ids.indexOf(it.key()));
      if (i < 0) {
        i = int(ids.size());
        ids << it.key();
      }
      if (list) {
        while (int(t.lists.size()) < ids.size())
          t.lists.push_back(std::make_shared<List>());
        auto &l = *t.lists[i];
        l.id = it.key();
        l.name = a.at(0).toString();
        l.items.clear();
        for (auto v : a.at(1).toArray())
          l.items.push_back(Value::fromJson(v));
        ++l.revision;
      } else {
        while (int(t.vars.size()) < ids.size())
          t.vars.push_back(std::make_shared<Var>());
        auto &v = *t.vars[i];
        v.id = it.key();
        v.name = a.at(0).toString();
        v.value = Value::fromJson(a.at(1));
        v.cloud = a.at(2).toBool();
      }
    }
  };
  apply("variables", false);
  apply("lists", true);
  auto tables = json["tables"].toObject();
  t.tables.clear();
  for (auto it = tables.begin(); it != tables.end(); ++it) {
    auto a = it->toArray();
    auto x = std::make_shared<Table>();
    x->id = it.key();
    x->name = a.at(0).toString();
    x->fromJson(a.at(1).toArray(), a.at(2).toInt());
    t.tables.push_back(x);
  }
}
void VM::loadState(Target &t, const Obj &j) {
  t.x = j["x"].toDouble();
  t.y = j["y"].toDouble();
  t.dir = j["direction"].toDouble(90);
  t.size = j["size"].toDouble(100);
  t.visible = j.value("visible").toBool(true);
  t.draggable = j["draggable"].toBool();
  t.volume = j["volume"].toDouble(100);
  t.costume = qBound(0, j["currentCostume"].toInt(),
                     qMax(0, int(t.sprite->costumes.size()) - 1));
  auto r = j["rotationStyle"].toString();
  t.rotation = r == "left-right"     ? Target::LeftRight
               : r == "don't rotate" ? Target::None
                                     : Target::All;
  if (t.stage()) {
    t.visible = true;
    tempo = j["tempo"].toDouble(60);
  }
  applyAudio(t);
}
void VM::load(const Project &project) {
  stopAll();
  threads.clear();
  mixer.stopAll();
  order.clear();
  sprites.clear();
  monitors.clear();
  keys.clear();
  penClear();
  assets = project.assets;
  for (int id : std::as_const(fonts))
    QFontDatabase::removeApplicationFont(id);
  fonts.clear();
  forgetProjectFonts();
  for (auto v : project.root["customFonts"].toArray()) {
    auto f = v.toObject();
    auto name = f["family"].toString(), fallback = f["fallback"].toString();
    useProjectFont(name, {}, fallback);
    if (f["system"].toBool())
      continue;
    try {
      int id = QFontDatabase::addApplicationFontFromData(assets->get(f["md5ext"].toString()));
      auto family = QFontDatabase::applicationFontFamilies(id).value(0);
      if (family.isEmpty())
        continue;
      fonts << id;
      // Costumes and text use the name the project gave the font.
      useProjectFont(name, family, fallback);
      if (family != name)
        QFont::insertSubstitutions(name, {family});
    } catch (const QString &) {
    }
  }
  perDraw = 1;
  untilDraw = 0;
  answer.clear();
  temps.clear();
  storage.clear();
  stored.clear();
  resetTimer();
  QVector<QPair<int, TargetP>> layered;
  for (int i = 0; i < project.targets.size(); ++i) {
    auto &j = project.targets[i];
    auto s = std::make_shared<Sprite>();
    s->uid = project.uids[i];
    buildSprite(*s, j, nullptr);
    sprites[s->uid] = s;
    auto t = std::make_shared<Target>();
    t->sprite = s;
    loadData(*t, j);
    loadState(*t, j);
    layered << qMakePair(s->stage ? INT_MIN : j["layerOrder"].toInt(), t);
  }
  std::stable_sort(layered.begin(), layered.end(),
                   [](auto &a, auto &b) { return a.first < b.first; });
  for (auto &l : layered)
    order.push_back(l.second);
  for (auto v : project.root["monitors"].toArray()) {
    Monitor m;
    m.json = v.toObject();
    m.visible = m.json["visible"].toBool();
    m.pos = {m.json["x"].toDouble(), m.json["y"].toDouble()};
    m.size = {m.json["width"].toDouble(), m.json["height"].toDouble()};
    monitors << m;
  }
  redraw = true;
}
void VM::redrawTexts(const Project &project) {
  QHash<int, QSet<QString>> all;
  for (auto &[uid, s] : sprites) {
    for (auto &c : s->costumes)
      if (c->loaded && c->key.endsWith(".svg", Qt::CaseInsensitive))
        c->loaded = false; // so that it is not taken over
    all[uid] = {"costumes"};
  }
  sync(project, all);
  for (auto &t : order)
    if (t->text)
      t->text->laidOut.clear();
}
void VM::sync(const Project &project,
              const QHash<int, QSet<QString>> &changed) {
  QSet<int> alive(project.uids.begin(), project.uids.end());
  for (auto it = sprites.begin(); it != sprites.end();) {
    if (alive.contains(it->first)) {
      ++it;
      continue;
    }
    auto gone = it->second;
    for (auto &th : threads)
      if (th->target->sprite == gone)
        finish(*th);
    for (auto &t : order)
      if (t->sprite == gone) {
        mixer.stopOwner(t.get());
        clones -= !t->original;
      }
    std::erase_if(order, [&](auto &t) { return t->sprite == gone; });
    it = sprites.erase(it);
  }
  for (int i = 0; i < project.targets.size(); ++i) {
    int uid = project.uids[i];
    auto &j = project.targets[i];
    auto found = sprites.find(uid);
    if (found == sprites.end()) {
      auto s = std::make_shared<Sprite>();
      s->uid = uid;
      buildSprite(*s, j, nullptr);
      sprites[uid] = s;
      auto t = std::make_shared<Target>();
      t->sprite = s;
      loadData(*t, j);
      loadState(*t, j);
      auto at = j["layerOrder"].toInt();
      order.insert(order.begin() + qBound(int(!s->stage), at, int(order.size())),
                   t);
      continue;
    }
    auto keys = changed.value(uid);
    if (keys.isEmpty())
      continue;
    auto &s = *found->second;
    buildSprite(s, j, &keys);
    // Variables and lists are resolved to slots at compile time.
    if (keys.contains("variables") || keys.contains("lists") || keys.contains("tables")) {
      if (s.stage)
        for (auto &o : sprites)
          if (o.second->unit) {
            auto blocks = o.second->unit->blocks;
            o.second->unit = std::make_shared<Unit>();
            o.second->unit->blocks = blocks;
          }
      for (auto &t : order)
        if (t->sprite.get() == &s)
          loadData(*t, j);
    }
    static const QSet<QString> state = {
        "x",       "y",        "direction",     "size",
        "visible", "volume",   "rotationStyle", "currentCostume",
        "draggable", "costumes", "tempo"};
    if (keys.intersects(state))
      if (auto t = targetFor(uid)) {
        // Only take over what was edited; the rest keeps its live value.
        Target live = *t;
        loadState(*t, j);
        if (!keys.contains("x")) t->x = live.x;
        if (!keys.contains("y")) t->y = live.y;
        if (!keys.contains("direction")) t->dir = live.dir;
        if (!keys.contains("size")) t->size = live.size;
        if (!keys.contains("visible")) t->visible = live.visible;
        if (!keys.contains("volume")) t->volume = live.volume;
        if (!keys.contains("rotationStyle")) t->rotation = live.rotation;
        if (!keys.contains("draggable")) t->draggable = live.draggable;
        applyAudio(*t);
      }
    if (keys.contains("costumes"))
      for (auto &t : order)
        if (t->sprite.get() == &s) {
          t->costume = qBound(0, t->costume, qMax(0, int(s.costumes.size()) - 1));
          t->silKey.clear();
          t->fxKey.clear();
        }
  }
  redraw = true;
}
// Costumes and sounds that scripts load belong to the project from then on, as
// in TurboWarp.
bool VM::flushAssets(Project &project) const {
  bool any = false;
  for (auto &t : order) {
    int at = t->original && t->sprite->assetsChanged ? project.indexOf(t->sprite->uid) : -1;
    if (at < 0)
      continue;
    any = true;
    t->sprite->assetsChanged = false;
    auto &j = project.targets[at];
    // What the project knows already keeps its other details.
    auto known = [&](const char *part) {
      QHash<QString, Obj> all;
      for (auto v : std::as_const(j)[QLatin1String(part)].toArray()) {
        auto o = v.toObject();
        auto key = assetKey(o);
        all[key + '\n' + o["name"].toString()] = o;
        if (!all.contains(key))
          all[key] = o;
      }
      return all;
    };
    auto entry = [](const QHash<QString, Obj> &all, const QString &key, const QString &name) {
      auto o = all.value(key + '\n' + name, all.value(key));
      if (o.isEmpty())
        o = Obj{{"assetId", key.section('.', 0, 0)}, {"md5ext", key}, {"dataFormat", key.section('.', -1)}};
      o["name"] = name;
      return o;
    };
    Arr list;
    auto old = known("costumes");
    for (auto &c : t->sprite->costumes) {
      auto o = entry(old, c->key, c->name);
      if (!o.contains("rotationCenterX")) {
        // Loading moves the centre to the drawing's own origin.
        auto center = c->loaded && c->vector ? c->center + c->box.topLeft() : c->center;
        o["bitmapResolution"] = c->resolution;
        o["rotationCenterX"] = center.x();
        o["rotationCenterY"] = center.y();
      }
      list << o;
    }
    j["costumes"] = list;
    j["currentCostume"] = qBound(0, t->costume, qMax(0, int(list.size()) - 1));
    list = {};
    old = known("sounds");
    for (auto &s : t->sprite->sounds) {
      auto o = entry(old, s.key, s.name);
      if (!o.contains("rate")) {
        o["format"] = "";
        o["rate"] = 44100;
        o["sampleCount"] = 0; // worked out when it is shown
      }
      list << o;
    }
    j["sounds"] = list;
  }
  return any;
}
void VM::flush(Project &project) const {
  flushAssets(project);
  auto put = [](Obj &o, const char *key, const QJsonValue &v) {
    if (o.value(QLatin1String(key)) != v)
      o[QLatin1String(key)] = v;
  };
  // Relative layers only; original numbers may have gaps.
  int layer = 0;
  QVector<QPair<int, int>> old;
  for (auto &t : order)
    if (t->original) {
      int i = project.indexOf(t->sprite->uid);
      if (i < 0)
        continue;
      auto &j = project.targets[i];
      if (!t->stage()) {
        put(j, "x", Value(t->x).json());
        put(j, "y", Value(t->y).json());
        put(j, "direction", t->dir);
        put(j, "size", t->size);
        put(j, "visible", t->visible);
        put(j, "draggable", t->draggable);
        put(j, "rotationStyle",
            t->rotation == Target::All         ? "all around"
            : t->rotation == Target::LeftRight ? "left-right"
                                               : "don't rotate");
      } else
        put(j, "tempo", tempo);
      put(j, "volume", t->volume);
      put(j, "currentCostume", qBound(0, t->costume, qMax(0, int(j["costumes"].toArray().size()) - 1)));
      old << qMakePair(i, j["layerOrder"].toInt());
      auto vars = j["variables"].toObject();
      bool dirty = false;
      for (size_t k = 0; k < t->vars.size(); ++k) {
        auto &v = *t->vars[k];
        if (t->sprite->varIds.value(int(k)).isEmpty())
          continue;
        auto a = vars.value(v.id).toArray();
        auto now = v.value.json();
        if (a.isEmpty())
          a = Arr{v.name, now};
        else if (a.at(1) == now)
          continue;
        else
          a[1] = now;
        vars[v.id] = a;
        dirty = true;
      }
      if (dirty)
        j["variables"] = vars;
      auto lists = j["lists"].toObject();
      dirty = false;
      for (size_t k = 0; k < t->lists.size(); ++k) {
        auto &l = *t->lists[k];
        if (t->sprite->listIds.value(int(k)).isEmpty())
          continue;
        Arr items;
        for (auto &v : l.items)
          items.append(v.json());
        auto a = lists.value(l.id).toArray();
        if (!a.isEmpty() && a.at(1).toArray() == items)
          continue;
        lists[l.id] = Arr{l.name, items};
        dirty = true;
      }
      if (dirty)
        j["lists"] = lists;
      if (!t->tables.empty()) {
        const auto old = j["tables"].toObject();
        Obj now;
        for (auto &x : t->tables)
          now[x->id] = Arr{x->name, x->json(), x->cols};
        if (old != now)
          j["tables"] = now;
      }
    }
  bool sorted = true;
  for (int i = 1; i < old.size(); ++i)
    sorted &= old[i - 1].second < old[i].second;
  if (!sorted)
    for (auto &p : old)
      project.targets[p.first]["layerOrder"] = layer++;
  Arr list;
  for (auto &m : monitors) {
    auto j = m.json;
    put(j, "visible", m.visible);
    put(j, "x", Value(m.pos.x()).json());
    put(j, "y", Value(m.pos.y()).json());
    put(j, "width", Value(m.size.width()).json());
    put(j, "height", Value(m.size.height()).json());
    if (auto v = monitorVar(m))
      put(j, "value", v->value.json());
    list.append(j);
  }
  if (project.root["monitors"].toArray() != list)
    project.root["monitors"] = list;
}
