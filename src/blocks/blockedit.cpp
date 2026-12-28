#include "blocks/blockedit.h"

namespace blocks {
static Obj get(const Obj &all, const QString &id) { return all.value(id).toObject(); }
QSet<QString> changes(const Obj &a, const Obj &b) {
  QSet<QString> out;
  auto i = a.begin(), j = b.begin();
  while (i != a.end() || j != b.end()) {
    if (j == b.end()) {
      out << i.key();
      ++i;
    } else if (i == a.end()) {
      out << j.key();
      ++j;
    } else if (auto x = i.key(), y = j.key(); x == y) {
      if (i.value() != j.value())
        out << x;
      ++i;
      ++j;
    } else if (x < y) {
      out << x;
      ++i;
    } else {
      out << y;
      ++j;
    }
  }
  return out;
}
QString top(const Obj &all, QString id) {
  for (int guard = int(all.size()); guard >= 0; --guard) {
    auto b = get(all, id);
    auto p = b["parent"].toString();
    if (b["topLevel"].toBool() || p.isEmpty() || !all.contains(p))
      break;
    id = p;
  }
  return id;
}
void collect(const Obj &all, const QString &id, QStringList &out, bool following) {
  auto next = id;
  while (!next.isEmpty() && !out.contains(next)) {
    auto b = get(all, next);
    if (b.isEmpty())
      return;
    out << next;
    for (auto in : b["inputs"].toObject())
      for (auto v : in.toArray())
        if (v.isString())
          collect(all, v.toString(), out, true);
    if (!following)
      return;
    next = b["next"].toString();
  }
}
QString tail(const Obj &all, QString id) {
  for (int guard = int(all.size()); guard > 0; --guard) {
    auto n = get(all, id)["next"].toString();
    if (n.isEmpty())
      break;
    id = n;
  }
  return id;
}
bool capped(const Obj &all, const QString &id) {
  auto b = get(all, id);
  auto op = b["opcode"].toString();
  if (op == "control_stop")
    return b["fields"].toObject().value("STOP_OPTION").toArray().at(0) !=
           "other scripts in sprite";
  auto s = findSpec(op);
  return s && s->shape != Shape::Command && s->shape != Shape::Hat;
}
bool isHat(const Obj &all, const QString &id) {
  auto op = get(all, id)["opcode"].toString();
  auto s = findSpec(op);
  return op == "procedures_definition" || (s && s->shape == Shape::Hat);
}
static void set(Obj &all, const QString &id, const char *key, const QJsonValue &v) {
  auto b = get(all, id);
  b[QLatin1String(key)] = v;
  all[id] = b;
}
void placeTop(Obj &all, const QString &id, QPointF at) {
  auto b = get(all, id);
  b["topLevel"] = true;
  b["parent"] = QJsonValue::Null;
  b["x"] = std::round(at.x());
  b["y"] = std::round(at.y());
  all[id] = b;
}
static void own(Obj &all, const QString &id, const QString &parent) {
  auto b = get(all, id);
  b["topLevel"] = false;
  b["parent"] = parent;
  b.remove("x");
  b.remove("y");
  all[id] = b;
}
void detach(Obj &all, const QString &id, bool single) {
  auto b = get(all, id);
  auto parent = b["parent"].toString();
  auto next = single ? b["next"].toString() : QString();
  if (!parent.isEmpty() && all.contains(parent)) {
    auto p = get(all, parent);
    if (p["next"].toString() == id)
      p["next"] = next.isEmpty() ? QJsonValue() : QJsonValue(next);
    else {
      auto in = p["inputs"].toObject();
      for (auto it = in.begin(); it != in.end(); ++it) {
        auto a = it->toArray();
        if (a.at(1).toString() != id || !a.at(1).isString())
          continue;
        if (!next.isEmpty())
          *it = Arr{2, next};
        else if (a.size() > 2 && !a.at(2).isNull())
          *it = Arr{1, a.at(2)}; // the shadow shows again
        else
          in.erase(it);
        break;
      }
      p["inputs"] = in;
    }
    all[parent] = p;
    if (!next.isEmpty())
      own(all, next, parent);
  } else if (!next.isEmpty())
    placeTop(all, next, {b["x"].toDouble(), b["y"].toDouble()});
  if (!next.isEmpty()) {
    b["next"] = QJsonValue::Null;
  }
  b["parent"] = QJsonValue::Null;
  b["topLevel"] = true;
  all[id] = b;
}
static void bump(Obj &all, const QString &id, const QString &near) {
  auto t = get(all, top(all, near));
  placeTop(all, id, {t["x"].toDouble() + 48, t["y"].toDouble() + 48});
}
// Joins whatever used to follow an insertion point to the inserted stack.
static void rejoin(Obj &all, const QString &id, const QString &orphan) {
  if (orphan.isEmpty())
    return;
  auto b = get(all, id);
  auto s = findSpec(b["opcode"].toString());
  if (s && s->isC() && !b["inputs"].toObject().contains("SUBSTACK") &&
      b["next"].toString().isEmpty()) {
    auto in = b["inputs"].toObject();
    in["SUBSTACK"] = Arr{2, orphan};
    b["inputs"] = in;
    all[id] = b;
    own(all, orphan, id);
    return;
  }
  auto end = tail(all, id);
  if (capped(all, end)) {
    bump(all, orphan, id);
    return;
  }
  set(all, end, "next", orphan);
  own(all, orphan, end);
}
void attachNext(Obj &all, const QString &after, const QString &id) {
  auto orphan = get(all, after)["next"].toString();
  set(all, after, "next", id);
  own(all, id, after);
  rejoin(all, id, orphan);
}
void attachStmt(Obj &all, const QString &parent, const QString &name,
                const QString &id) {
  auto p = get(all, parent);
  auto in = p["inputs"].toObject();
  auto orphan = in.value(name).toArray().at(1).toString();
  in[name] = Arr{2, id};
  p["inputs"] = in;
  all[parent] = p;
  own(all, id, parent);
  rejoin(all, id, orphan);
}
void attachInput(Obj &all, const QString &parent, const QString &name,
                 const QString &id) {
  auto p = get(all, parent);
  auto in = p["inputs"].toObject();
  auto a = in.value(name).toArray();
  int kind = a.at(0).toInt();
  auto current = a.at(1);
  if (kind == 1 && (current.isArray() || !current.toString().isEmpty()))
    in[name] = Arr{3, id, current};
  else {
    if (current.isString() && !current.toString().isEmpty())
      bump(all, current.toString(), parent);
    in[name] = kind == 3 ? Arr{3, id, a.at(2)} : Arr{2, id};
  }
  p["inputs"] = in;
  all[parent] = p;
  own(all, id, parent);
}
void attachAbove(Obj &all, const QString &target, const QString &id, QPointF at) {
  placeTop(all, id, at);
  rejoin(all, id, target);
}
void remove(Obj &all, const QString &id, bool following) {
  detach(all, id, !following);
  QStringList gone;
  collect(all, id, gone, following);
  for (auto &g : gone)
    all.remove(g);
}
Obj extract(const Obj &all, const QString &id, bool following) {
  QStringList ids;
  collect(all, id, ids, following);
  QHash<QString, QString> fresh;
  for (auto &i : ids)
    fresh[i] = newId();
  Obj out;
  for (auto &i : ids) {
    auto b = get(all, i);
    auto in = b["inputs"].toObject();
    for (auto it = in.begin(); it != in.end(); ++it) {
      auto a = it->toArray();
      for (int k = 1; k < a.size(); ++k)
        if (a.at(k).isString())
          a[k] = fresh.value(a.at(k).toString(), a.at(k).toString());
      *it = a;
    }
    b["inputs"] = in;
    auto link = [&](const char *key) {
      auto to = fresh.value(b[QLatin1String(key)].toString());
      b[QLatin1String(key)] = to.isEmpty() ? QJsonValue() : QJsonValue(to);
    };
    link("next");
    link("parent");
    b.remove("comment");
    if (i == id) {
      if (!following)
        b["next"] = QJsonValue::Null;
      b["parent"] = QJsonValue::Null;
      b["topLevel"] = true;
      if (!b.contains("x")) {
        b["x"] = 0;
        b["y"] = 0;
      }
    }
    out[fresh[i]] = b;
  }
  return out;
}
QString rootOf(const Obj &part) {
  for (auto it = part.begin(); it != part.end(); ++it)
    if (it->toObject()["topLevel"].toBool())
      return it.key();
  return {};
}
} // namespace blocks
