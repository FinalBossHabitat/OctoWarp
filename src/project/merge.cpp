#include "project/merge.h"

namespace {
using Value = QJsonValue;

struct Merger {
  const QSet<QString> &takeTheirs;
  QVector<MergeConflict> &conflicts;
  QString sprite;

  // The usual three-way choice. Undefined stands for something that is not there.
  Value pick(const Value &base, const Value &mine, const Value &theirs, const QString &kind, const QString &id,
             const QString &name) {
    if (mine == theirs || theirs == base)
      return mine;
    if (mine == base)
      return theirs;
    return ask(kind, id, name) ? theirs : mine;
  }
  bool ask(const QString &kind, const QString &id, const QString &name) {
    MergeConflict c{sprite + '\n' + kind + '\n' + id, sprite, kind, name};
    conflicts << c;
    return takeTheirs.contains(c.key);
  }
  static Value quiet(const Value &base, const Value &mine, const Value &theirs) { return mine == base ? theirs : mine; }
  static QStringList keysOf(std::initializer_list<Obj> all) {
    QSet<QString> keys;
    for (auto &o : all)
      for (auto it = o.begin(); it != o.end(); ++it)
        keys << it.key();
    QStringList out(keys.begin(), keys.end());
    out.sort();
    return out;
  }
  static void put(Obj &o, const QString &key, const Value &v) {
    if (v.isUndefined())
      o.remove(key);
    else
      o[key] = v;
  }
  Obj entries(const Obj &base, const Obj &mine, const Obj &theirs, const QString &kind) {
    Obj out;
    for (auto &id : keysOf({base, mine, theirs})) {
      auto m = mine.value(id), t = theirs.value(id);
      auto shown = (m.isUndefined() ? t : m);
      put(out, id, pick(base.value(id), m, t, kind, id, shown.isArray() ? shown.toArray().at(0).toString() : shown.toString()));
    }
    return out;
  }
  // Lists whose entries have a name, in my order with their new entries behind.
  Arr named(const Arr &base, const Arr &mine, const Arr &theirs, const QString &kind, const char *key) {
    auto index = [&](const Arr &a) {
      Obj o;
      for (auto v : a)
        o[v.toObject()[QLatin1String(key)].toString()] = v;
      return o;
    };
    auto b = index(base), m = index(mine), t = index(theirs);
    Arr out;
    auto add = [&](const QString &name) {
      if (auto v = pick(b.value(name), m.value(name), t.value(name), kind, name, name); !v.isUndefined())
        out << v;
    };
    for (auto v : mine)
      add(v.toObject()[QLatin1String(key)].toString());
    for (auto v : theirs)
      if (auto name = v.toObject()[QLatin1String(key)].toString(); !m.contains(name))
        add(name);
    return out;
  }

  // ------------------------------------------------------------- blocks

  static QStringList children(const Value &block) {
    QStringList out;
    auto b = block.toObject();
    if (auto next = b["next"].toString(); !next.isEmpty())
      out << next;
    for (auto in : b["inputs"].toObject()) {
      auto a = in.toArray();
      for (int i = 1; i < a.size(); ++i)
        if (a.at(i).isString())
          out << a.at(i).toString();
    }
    return out;
  }
  static Value placeless(const Value &block) {
    auto o = block.toObject();
    if (o.isEmpty())
      return block;
    o.remove("x");
    o.remove("y");
    o.remove("folded");
    return o;
  }
  // Whether the blocks hang together the way they say they do.
  static bool sound(const Obj &blocks) {
    QSet<QString> used;
    for (auto it = blocks.begin(); it != blocks.end(); ++it)
      for (auto &id : children(*it)) {
        auto child = blocks.value(id).toObject();
        if (child.isEmpty() || child["parent"].toString() != it.key() || used.contains(id) || child["topLevel"].toBool())
          return false;
        used << id;
      }
    QStringList open;
    int reached = 0;
    for (auto it = blocks.begin(); it != blocks.end(); ++it)
      if (!used.contains(it.key())) {
        if (it->isObject() && !it->toObject()["topLevel"].toBool())
          return false;
        open << it.key();
      }
    while (!open.isEmpty()) {
      ++reached;
      open << children(blocks.value(open.takeLast()));
    }
    return reached == blocks.size(); // otherwise some go round in a circle
  }
  Obj blocks(const Obj &base, const Obj &mine, const Obj &theirs) {
    // Blocks that belong to one script in any version are decided together.
    QHash<QString, QString> up;
    std::function<QString(QString)> find = [&](QString id) {
      while (up.value(id, id) != id)
        id = up[id] = up.value(up[id], up[id]);
      return id;
    };
    for (auto all : {&base, &mine, &theirs})
      for (auto it = all->begin(); it != all->end(); ++it)
        for (auto &child : children(*it))
          if (auto a = find(child), b = find(it.key()); a != b)
            up[a] = b;
    QMap<QString, QStringList> scripts;
    for (auto &id : keysOf({base, mine, theirs}))
      scripts[find(id)] << id;
    Obj out;
    for (auto &ids : scripts) {
      auto part = [&](const Obj &all) {
        Obj o;
        for (auto &id : ids)
          put(o, id, all.value(id));
        return o;
      };
      auto b = part(base), m = part(mine), t = part(theirs);
      // Changes to different blocks of a script fit together if it stays whole.
      Obj both;
      bool clash = false;
      for (auto &id : ids) {
        auto x = b.value(id), y = m.value(id), z = t.value(id);
        auto px = placeless(x), py = placeless(y), pz = placeless(z);
        if (py != pz && py != px && pz != px) {
          clash = true;
          break;
        }
        auto from = py == px ? z : y;
        if (from.isObject()) {
          auto o = from.toObject(), ox = x.toObject(), oy = y.toObject(), oz = z.toObject();
          if (o["topLevel"].toBool() && !oy.isEmpty() && !oz.isEmpty())
            for (auto at : {"x", "y"})
              if (auto v = quiet(ox.value(QLatin1String(at)), oy.value(QLatin1String(at)), oz.value(QLatin1String(at))); !v.isUndefined())
                o[QLatin1String(at)] = v;
          from = o;
        }
        put(both, id, from);
      }
      if (clash || !(sound(both) || b == m || b == t)) {
        QString first, start;
        for (auto &version : {m, t, b})
          for (auto it = version.begin(); it != version.end() && start.isEmpty(); ++it)
            if (auto o = it->toObject(); o["topLevel"].toBool()) {
              start = o["opcode"].toString();
              if (start == "procedures_definition")
                for (auto &other : version)
                  if (auto code = other.toObject()["mutation"].toObject()["proccode"].toString();
                      other.toObject()["opcode"] == "procedures_prototype")
                    start = "\n" + code;
            }
        both = ask("blocks", ids.first(), start) ? t : m;
      }
      for (auto it = both.begin(); it != both.end(); ++it)
        out[it.key()] = *it;
    }
    return out;
  }

  // ------------------------------------------------------------- sprites

  Obj target(const Obj &base, const Obj &mine, const Obj &theirs) {
    // What a running project changes by itself is not worth a question.
    static const QSet<QString> live{"x", "y", "direction", "size", "visible", "currentCostume", "layerOrder", "volume",
                                    "tempo", "rotationStyle", "draggable"};
    sprite = mine["name"].toString();
    Obj out;
    for (auto &key : keysOf({base, mine, theirs})) {
      auto b = base.value(key), m = mine.value(key), t = theirs.value(key);
      if (key == "blocks")
        out[key] = expandBlocks(blocks(compactBlocks(b.toObject()), compactBlocks(m.toObject()), compactBlocks(t.toObject())));
      else if (key == "variables" || key == "lists" || key == "tables" || key == "broadcasts" || key == "comments")
        out[key] = entries(b.toObject(), m.toObject(), t.toObject(), key);
      else if (key == "costumes" || key == "sounds")
        out[key] = named(b.toArray(), m.toArray(), t.toArray(), key, "name");
      else
        put(out, key, live.contains(key) ? quiet(b, m, t) : pick(b, m, t, key, {}, {}));
    }
    // A comment and its block may have come from different versions.
    auto all = out["blocks"].toObject(), comments = out["comments"].toObject();
    for (auto it = all.begin(); it != all.end(); ++it)
      if (auto o = it->toObject(); o.contains("comment") && !comments.contains(o["comment"].toString())) {
        o.remove("comment");
        *it = o;
      }
    for (auto it = comments.begin(); it != comments.end(); ++it)
      if (auto o = it->toObject(); o["blockId"].isString() && all.value(o["blockId"].toString()).toObject()["comment"].toString() != it.key()) {
        o["blockId"] = Value::Null;
        *it = o;
      }
    out["blocks"] = all;
    if (out.contains("comments"))
      out["comments"] = comments;
    out["currentCostume"] = qBound(0, out["currentCostume"].toInt(), qMax(0, int(out["costumes"].toArray().size()) - 1));
    return out;
  }
};

// Finds the sprite of another version that became this one. A renamed sprite
// still has most of its blocks or pictures.
int counterpart(const Project &in, const Project &other, int index) {
  auto byName = [](const Project &p, const QString &name) {
    for (int i = 0; i < p.targets.size(); ++i)
      if (p.targets[i]["name"].toString() == name)
        return i;
    return -1;
  };
  auto &t = in.targets[index];
  if (t["isStage"].toBool())
    return 0;
  if (int i = byName(other, t["name"].toString()); i > 0)
    return i;
  auto traits = [](const Obj &o) {
    QSet<QString> out;
    for (auto &k : compactBlocks(o["blocks"].toObject()).keys())
      out << k;
    for (auto c : o["costumes"].toArray())
      out << assetKey(c.toObject()) + c.toObject()["name"].toString();
    return out;
  };
  auto mine = traits(t);
  int best = -1;
  qsizetype most = 0;
  for (int i = 1; i < other.targets.size(); ++i) {
    if (byName(in, other.targets[i]["name"].toString()) >= 0)
      continue;
    auto theirs = traits(other.targets[i]);
    auto same = (mine & theirs).size();
    if (same * 2 > qMin(mine.size(), theirs.size()) && same > most) {
      most = same;
      best = i;
    }
  }
  return best;
}
} // namespace

Project mergeProjects(const Project &base, const Project &mine, const Project &theirs, const QSet<QString> &takeTheirs,
                      QVector<MergeConflict> &conflicts) {
  conflicts.clear();
  Merger m{takeTheirs, conflicts, {}};
  Project out;
  out.assets = std::make_shared<Assets>();
  // Settings of the project
  for (auto &key : Merger::keysOf({base.root, mine.root, theirs.root})) {
    auto b = base.root.value(key), x = mine.root.value(key), y = theirs.root.value(key);
    if (key == "extensions") {
      auto had = b.toArray(), left = x.toArray(), right = y.toArray();
      Arr list;
      for (auto &from : {left, right})
        for (auto v : from)
          if (!list.contains(v) && ((left.contains(v) && right.contains(v)) || !had.contains(v)))
            list << v;
      out.root[key] = list;
    } else if (key == "extensionURLs")
      out.root[key] = m.entries(b.toObject(), x.toObject(), y.toObject(), key);
    else if (key == "monitors") {
      // Their positions and values change while the project runs.
      Arr list = x.toArray();
      auto has = [](const Arr &a, const Value &v) {
        return std::any_of(a.begin(), a.end(), [&](auto o) { return o.toObject()["id"] == v.toObject()["id"]; });
      };
      for (auto v : y.toArray())
        if (!has(list, v) && !has(b.toArray(), v))
          list << v;
      out.root[key] = list;
    } else if (key == "customFonts")
      out.root[key] = m.named(b.toArray(), x.toArray(), y.toArray(), key, "family");
    else if (key == "meta")
      out.root[key] = Merger::quiet(b, x, y);
    else
      Merger::put(out.root, key, m.pick(b, x, y, key, {}, {}));
  }
  // Sprites, in my order
  QSet<int> usedBase, usedTheirs;
  auto add = [&](Obj t) {
    t["name"] = t["isStage"].toBool() ? t["name"].toString() : out.uniqueName(t["name"].toString());
    out.append(t);
  };
  for (int i = 0; i < mine.targets.size(); ++i) {
    int b = counterpart(mine, base, i), t = counterpart(mine, theirs, i);
    if (t < 0 && b >= 0)
      t = counterpart(base, theirs, b);
    if (b >= 0)
      usedBase << b;
    if (t >= 0)
      usedTheirs << t;
    if (t >= 0)
      add(m.target(b >= 0 ? base.targets[b] : Obj(), mine.targets[i], theirs.targets[t]));
    else {
      // New here, or deleted by them.
      m.sprite = mine.targets[i]["name"].toString();
      if (b < 0 || (mine.targets[i]["blocks"].toObject() != base.targets[b]["blocks"].toObject() &&
                    compactBlocks(mine.targets[i]["blocks"].toObject()) != compactBlocks(base.targets[b]["blocks"].toObject()) &&
                    !m.ask("sprite", {}, m.sprite)))
        add(mine.targets[i]);
    }
  }
  for (int i = 1; i < theirs.targets.size(); ++i) {
    if (usedTheirs.contains(i))
      continue;
    int b = counterpart(theirs, base, i);
    m.sprite = theirs.targets[i]["name"].toString();
    // New there, or deleted here.
    if (b < 0 || (compactBlocks(theirs.targets[i]["blocks"].toObject()) != compactBlocks(base.targets[b]["blocks"].toObject()) &&
                  m.ask("sprite", {}, m.sprite)))
      add(theirs.targets[i]);
  }
  // Each sprite needs a layer of its own.
  QVector<int> layers;
  for (int i = 1; i < out.targets.size(); ++i)
    layers << i;
  std::stable_sort(layers.begin(), layers.end(), [&](int a, int b) {
    return out.targets[a]["layerOrder"].toInt() < out.targets[b]["layerOrder"].toInt();
  });
  for (int i = 0; i < layers.size(); ++i)
    out.targets[layers[i]]["layerOrder"] = i + 1;
  for (auto &key : out.refs())
    for (auto &from : {mine.assets, theirs.assets})
      if (from && from->has(key)) {
        out.assets->add(key, from->get(key));
        break;
      }
  out.initialRefs = out.refs();
  return out;
}
