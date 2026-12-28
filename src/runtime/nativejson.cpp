#include "runtime/json.h"
#include "runtime/primitives.h"
#include "runtime/vm.h"
#include <cmath>

// The JSON extension.

namespace {
// 1 is the first item and -1 the last one.
qint64 place(const Value &v, size_t size) {
  double i = v.num();
  if (i > 0)
    --i;
  else if (i < 0)
    i += double(size);
  else
    return -1;
  return i == std::floor(i) && i >= 0 && i < double(size) ? qint64(i) : -1;
}
List *listNamed(Ctx &c, const QString &what) {
  for (auto t : {&c.t, &c.vm.stageTarget()})
    for (auto &l : t->lists)
      if (l && l->id == what)
        return l.get();
  for (auto t : {&c.t, &c.vm.stageTarget()})
    for (auto &l : t->lists)
      if (l && l->name == what)
        return l.get();
  return nullptr;
}
Json keysOf(const Json &j) {
  Json out;
  out.kind = Json::Array;
  for (size_t i = 0; i < j.items.size(); ++i)
    out.items.push_back(Json::from(j.list() ? QString::number(i) : j.keys[qsizetype(i)]));
  return out;
}
} // namespace

void addJsonPrimitives(QHash<QString, PrimDef> &t) {
  // ---- JSON
  t["skyhigh173JSON_json_is_valid"] = {DO { Json j; return Json::parse(a[0].str(), j) && j.nested(); }, {"json"}};
  t["skyhigh173JSON_json_is"] = {DO { Json j; return Json::parse(a[0].str(), j) && j.nested() && (a[1].str() == "Array") == j.list(); }, {"json", "types"}};
  t["skyhigh173JSON_json_new"] = {DO { return a[0].str() == "Object" ? "{}" : a[0].str() == "Array" ? "[]" : ""; }, {"json"}};
  t["skyhigh173JSON_json_minify"] = {DO { return withJson(a[0], [](Json &j) { return Value(j.write()); }); }, {"json"}};
  t["skyhigh173JSON_json_get"] = {
      DO {
        return withJson(a[1], [&](Json &j) {
          if (j.list() && a[0].str() == "length")
            return Value(double(j.items.size()));
          auto v = j.nested() ? j.find(a[0].str()) : nullptr;
          return v ? v->value() : Value(QString());
        });
      },
      {"item", "json"}};
  t["skyhigh173JSON_json_set"] = {DO { return withJson(a[2], [&](Json &j) { if (j.nested()) j.put(a[0].str(), Json::guess(a[1])); return Value(j.write()); }); }, {"item", "value", "json"}};
  t["skyhigh173JSON_json_delete"] = {DO { return withJson(a[1], [&](Json &j) { if (j.nested()) j.drop(a[0].str()); return Value(j.write()); }); }, {"item", "json"}};
  t["skyhigh173JSON_json_has_key"] = {DO { Json j; return Json::parse(a[0].str(), j) && j.nested() && j.find(a[1].str()); }, {"json", "key"}};
  t["skyhigh173JSON_json_has_value"] = {
      DO {
        Json j, v = Json::guess(a[1]);
        if (!Json::parse(a[0].str(), j))
          return false;
        if (j.kind == Json::Text)
          return j.s.contains(a[1].str());
        return j.list() && std::any_of(j.items.begin(), j.items.end(), [&](auto &x) { return x.same(v); });
      },
      {"json", "value"}};
  t["skyhigh173JSON_json_length"] = t["skyhigh173JSON_json_jlength"] = {
      DO {
        Json j;
        if (!Json::parse(a[0].str(), j) || j.kind == Json::Null)
          return " ";
        return j.kind == Json::Text ? double(j.s.size()) : double(j.items.size());
      },
      {"json"}};
  t["skyhigh173JSON_json_get_all"] = {
      DO {
        return withJson(a[1], [&](Json &j) {
          auto keys = keysOf(j), out = keys;
          auto what = a[0].str();
          for (size_t i = 0; i < j.items.size() && what != "keys"; ++i) {
            auto v = j.items[i].kind == Json::Null ? Json::from(QString()) : j.items[i];
            if (what == "values")
              out.items[i] = v;
            else {
              Json pair;
              pair.kind = Json::Array;
              pair.items = {keys.items[i], v};
              out.items[i] = pair;
            }
          }
          return Value(what == "keys" || what == "values" || what == "datas" ? out.write() : QString());
        });
      },
      {"Stype", "json"}};
  t["skyhigh173JSON_json_equal"] = {DO { Json x, y; return Json::parse(a[0].str(), x) && Json::parse(a[2].str(), y) && x.equal(y) == (a[1].str() == "="); }, {"json1", "equal", "json2"}};
  t["skyhigh173JSON_json_array_get"] = {DO { return withJson(a[1], [&](Json &j) { auto i = j.list() ? place(a[0], j.items.size()) : -1; return i < 0 ? Value(QString()) : j.items[size_t(i)].value(); }); }, {"item", "json"}};
  t["skyhigh173JSON_json_array_push"] = {DO { return withJson(a[1], [&](Json &j) { if (!j.list()) return Value(QString()); j.items.push_back(Json::guess(a[0])); return Value(j.write()); }); }, {"item", "json"}};
  t["skyhigh173JSON_json_array_set"] = {DO { return withJson(a[2], [&](Json &j) { if (j.nested()) j.put(formatNumber(a[1].num() - 1), Json::guess(a[0])); return Value(j.write()); }); }, {"item", "pos", "json"}};
  t["skyhigh173JSON_json_array_insert"] = {
      DO {
        return withJson(a[2], [&](Json &j) {
          if (!j.list())
            return Value(QString());
          double n = double(j.items.size()), i = std::trunc(a[1].num() - 1);
          i = i < 0 ? qMax(0., n + i) : qMin(i, n);
          j.items.insert(j.items.begin() + qint64(i), Json::guess(a[0]));
          return Value(j.write());
        });
      },
      {"item", "pos", "json"}};
  t["skyhigh173JSON_json_array_delete"] = {
      DO {
        return withJson(a[1], [&](Json &j) {
          if (!j.list())
            return Value(QString());
          double n = double(j.items.size()), i = std::trunc(a[0].num() - 1);
          i = i < 0 ? qMax(0., n + i) : i;
          if (i < n)
            j.items.erase(j.items.begin() + qint64(i));
          return Value(j.write());
        });
      },
      {"item", "json"}};
  t["skyhigh173JSON_json_array_remove_all"] = {DO { return withJson(a[1], [&](Json &j) { if (!j.list()) return Value(QString()); auto v = Json::guess(a[0]); std::erase_if(j.items, [&](auto &x) { return x.same(v); }); return Value(j.write()); }); }, {"item", "json"}};
  t["skyhigh173JSON_json_array_itemH"] = {
      DO {
        return withJson(a[1], [&](Json &j) {
          if (!j.list())
            return Value(QString());
          auto v = Json::guess(a[0]);
          auto it = std::find_if(j.items.begin(), j.items.end(), [&](auto &x) { return x.same(v); });
          return Value(it == j.items.end() ? "0" : QString::number(it - j.items.begin() + 1));
        });
      },
      {"item", "json"}};
  t["skyhigh173JSON_json_array_reverse"] = {DO { return withJson(a[0], [](Json &j) { if (!j.list()) return Value(QString()); std::reverse(j.items.begin(), j.items.end()); return Value(j.write()); }); }, {"json"}};
  t["skyhigh173JSON_json_array_concat"] = {
      DO {
        return withJson(a[0], [&](Json &j) {
          Json k;
          if (!j.list() || !Json::parse(a[1].str(), k))
            return Value(QString());
          if (k.list())
            j.items.insert(j.items.end(), k.items.begin(), k.items.end());
          else
            j.items.push_back(k);
          return Value(j.write());
        });
      },
      {"json", "json2"}};
  t["skyhigh173JSON_json_merge"] = {
      DO {
        return withJson(a[0], [&](Json &j) {
          Json k;
          if (!Json::parse(a[1].str(), k) || j.kind != k.kind || !j.nested())
            return Value(QString());
          if (j.list())
            j.items.insert(j.items.end(), k.items.begin(), k.items.end());
          else
            for (size_t i = 0; i < k.items.size(); ++i)
              j.put(k.keys[qsizetype(i)], k.items[i]);
          return Value(j.write());
        });
      },
      {"json1", "json2"}};
  t["skyhigh173JSON_json_vm_getlist"] = {
      DO {
        auto l = listNamed(c, a[0].str());
        if (!l)
          return QString();
        Json j;
        j.kind = Json::Array;
        for (auto &v : l->items)
          j.items.push_back(Json::from(v));
        return j.write();
      },
      {"list"}};
  t["skyhigh173JSON_json_vm_setlist"] = {
      DO {
        auto l = listNamed(c, a[0].str());
        Json j;
        if (l && Json::parse(a[1].str(), j) && j.list()) {
          l->items.clear();
          for (auto &v : j.items)
            l->items.push_back(v.value());
          ++l->revision;
          c.vm.redraw = true;
        }
        return {};
      },
      {"list", "json"}};
}
