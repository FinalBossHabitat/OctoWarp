#include "runtime/json.h"
#include "runtime/primitives.h"
#include "runtime/vm.h"
#include <cmath>

// Built-in versions of extension blocks that projects from TurboWarp often use.
// They keep the original opcodes, so nothing has to be downloaded or trusted.

namespace {
// ---------------------------------------------------------------- storage

QString storePath(Ctx &c) {
  return c.vm.storageDir + "/" + QString::fromLatin1(QCryptographicHash::hash(c.vm.storage.toUtf8(), QCryptographicHash::Sha1).toHex()) + ".json";
}
QJsonObject &store(Ctx &c) {
  auto &all = c.vm.stored;
  if (!all.contains(c.vm.storage)) {
    QJsonObject o;
    if (!c.vm.storageDir.isEmpty())
      if (QFile f(storePath(c)); f.open(QIODevice::ReadOnly))
        o = QJsonDocument::fromJson(f.readAll()).object();
    all[c.vm.storage] = o;
  }
  return all[c.vm.storage];
}
void keep(Ctx &c) {
  if (c.vm.storageDir.isEmpty())
    return;
  QDir().mkpath(c.vm.storageDir);
  QSaveFile f(storePath(c));
  if (f.open(QIODevice::WriteOnly)) {
    f.write(QJsonDocument(store(c)).toJson(QJsonDocument::Compact));
    f.commit();
  }
}

// ---------------------------------------------------------------- layers of characters

// Used by the "rngdepth" blocks: clones whose seat is 1 to 10 are characters.
struct Depth {
  Target &t;
  int seat = -1, owner = -1, depth = -1, fixed = -1, aura = -1;
  explicit Depth(Target &x) : t(x) {
    int *seats[] = {&seat, &owner, &depth, &fixed, &aura};
    const char *names[] = {"#복제본", "#원래 복제본", "#Y 좌표", "#레이어 고정", "#오라 이름"};
    for (int k = 0; k < 5; ++k)
      for (size_t i = 0; i < x.vars.size(); ++i)
        if (x.vars[i] && x.vars[i]->name == QString::fromUtf8(names[k]))
          *seats[k] = int(i);
  }
  static double num(Target &o, int i) { return i < 0 ? 0 : o.vars[size_t(i)]->value.num(); }
  static QString str(Target &o, int i) { return i < 0 ? QString() : o.vars[size_t(i)]->value.str(); }
};
void joinDepth(Ctx &c) {
  Depth d(c.t);
  if (d.seat < 0)
    return;
  int top = -1, now = -1;
  for (int i = 0; i < int(c.vm.order.size()); ++i) {
    auto &o = *c.vm.order[size_t(i)];
    if (&o == &c.t)
      now = i;
    else if (o.sprite == c.t.sprite && !o.original && Depth::num(o, d.seat) >= 1 && Depth::num(o, d.seat) <= 10)
      top = i;
  }
  c.vm.goLayer(&c.t, top < 0 ? int(c.vm.order.size()) : now < top ? top : top + 1);
}
void sortDepth(Ctx &c) {
  Depth d(c.t);
  if (d.seat < 0 || d.owner < 0 || d.depth < 0)
    return;
  struct Actor {
    int layer;
    double y, seat;
    std::vector<int> auras;
  };
  std::vector<Actor> actors;
  std::vector<int> auras;
  for (int i = 0; i < int(c.vm.order.size()); ++i) {
    auto &o = *c.vm.order[size_t(i)];
    if (o.sprite != c.t.sprite || o.original)
      continue;
    double n = Depth::num(o, d.seat);
    if (n >= 1 && n <= 10) {
      if (Depth::str(o, d.fixed) != "1")
        actors.push_back({i, Depth::num(o, d.depth), n, {}});
    } else if (n >= 2001 && n <= 2010 && !QStringList{"힘에오라", "퀘스트클리어"}.contains(Depth::str(o, d.aura)))
      auras.push_back(i);
  }
  auto far = [](auto &a, auto &b) { return a.y > b.y; };
  if (std::is_sorted(actors.begin(), actors.end(), far))
    return;
  for (int i : auras)
    for (auto &a : actors)
      if (a.seat == Depth::num(*c.vm.order[size_t(i)], d.owner)) {
        a.auras.push_back(i);
        break;
      }
  std::vector<int> places;
  for (auto &a : actors) {
    places.push_back(a.layer);
    places.insert(places.end(), a.auras.begin(), a.auras.end());
  }
  std::sort(places.begin(), places.end());
  std::stable_sort(actors.begin(), actors.end(), far);
  auto old = c.vm.order;
  size_t k = 0;
  for (auto &a : actors) {
    for (int i : a.auras)
      c.vm.order[size_t(places[k++])] = old[size_t(i)];
    c.vm.order[size_t(places[k++])] = old[size_t(a.layer)];
  }
  c.vm.redraw = true;
}
} // namespace

void addNativePrimitives(QHash<QString, PrimDef> &t) {
  // ---- temporary variables
  t["#eachThreadVariable"] = {DO { c.th.temps[a[1].str()] = a[0]; return {}; }, {}};
  t["lmsTempVars2_setThreadVariable"] = {DO { c.th.temps[a[0].str()] = a[1]; return {}; }, {"VAR", "STRING"}};
  t["lmsTempVars2_changeThreadVariable"] = {DO { auto &v = c.th.temps[a[0].str()]; v = v.num() + a[1].num(); return {}; }, {"VAR", "NUM"}};
  t["lmsTempVars2_getThreadVariable"] = {DO { return c.th.temps.value(a[0].str(), QString()); }, {"VAR"}};
  t["lmsTempVars2_threadVariableExists"] = {DO { return c.th.temps.contains(a[0].str()); }, {"VAR"}};
  t["lmsTempVars2_listThreadVariables"] = {DO { return QStringList(c.th.temps.keys()).join(","); }, {}};
  t["lmsTempVars2_setRuntimeVariable"] = {DO { c.vm.temps[a[0].str()] = a[1]; return {}; }, {"VAR", "STRING"}};
  t["lmsTempVars2_changeRuntimeVariable"] = {DO { auto &v = c.vm.temps[a[0].str()]; v = v.num() + a[1].num(); return {}; }, {"VAR", "NUM"}};
  t["lmsTempVars2_getRuntimeVariable"] = {DO { return c.vm.temps.value(a[0].str(), QString()); }, {"VAR"}};
  t["lmsTempVars2_runtimeVariableExists"] = {DO { return c.vm.temps.contains(a[0].str()); }, {"VAR"}};
  t["lmsTempVars2_deleteRuntimeVariable"] = {DO { c.vm.temps.remove(a[0].str()); return {}; }, {"VAR"}};
  t["lmsTempVars2_deleteAllRuntimeVariables"] = {DO { c.vm.temps.clear(); return {}; }, {}};
  t["lmsTempVars2_listRuntimeVariables"] = {DO { return QStringList(c.vm.temps.keys()).join(","); }, {}};
  addLookPrimitives(t);
  addJsonPrimitives(t);
  // ---- maths
  t["truefantommath_exponent_block"] = {DO { return std::pow(a[0].num(), a[1].num()); }, {"A", "B"}};
  t["truefantommath_root_block"] = {DO { return std::pow(a[1].num(), 1 / a[0].num()); }, {"A", "B"}};
  t["truefantommath_negative_block"] = {DO { return 0 - a[0].num(); }, {"A"}};
  t["truefantommath_more_or_equal_block"] = {DO { return Value::compare(a[0], a[1]) >= 0; }, {"A", "B"}};
  t["truefantommath_less_or_equal_block"] = {DO { return Value::compare(a[0], a[1]) <= 0; }, {"A", "B"}};
  t["truefantommath_not_equal_block"] = {DO { return Value::compare(a[0], a[1]) != 0; }, {"A", "B"}};
  t["truefantommath_nand_block"] = {DO { return !(a[0].truthy() && a[1].truthy()); }, {"A", "B"}};
  t["truefantommath_nor_block"] = {DO { return !(a[0].truthy() || a[1].truthy()); }, {"A", "B"}};
  t["truefantommath_xor_block"] = {DO { return a[0].truthy() != a[1].truthy(); }, {"A", "B"}};
  t["truefantommath_xnor_block"] = {DO { return a[0].truthy() == a[1].truthy(); }, {"A", "B"}};
  t["truefantommath_clamp_block"] = {DO { return Value::compare(a[0], a[1]) < 0 ? a[1] : Value::compare(a[0], a[2]) > 0 ? a[2] : a[0]; }, {"A", "B", "C"}};
  t["truefantommath_scale_block"] = {DO { return (a[0].num() - a[1].num()) * (a[4].num() - a[3].num()) / (a[2].num() - a[1].num()) + a[3].num(); }, {"A", "m1", "M1", "m2", "M2"}};
  t["truefantommath_trunc_block"] = {DO { return std::trunc(a[0].num()); }, {"A"}};
  t["truefantommath_trunc2_block"] = {DO { double k = std::pow(10, qMax(0., std::floor(a[1].num()))); return std::isinf(k) ? a[0].num() : std::trunc(a[0].num() * k) / k; }, {"A", "B"}};
  t["truefantommath_is_multiple_of_block"] = {DO { return std::fmod(a[0].num(), a[1].num()) == 0; }, {"A", "B"}};
  t["truefantommath_log_with_base_block"] = {DO { return std::log(a[0].num()) / std::log(a[1].num()); }, {"A", "B"}};
  auto exact = [](const Value *a) {
    auto number = [](const Value &v) { return v.isStr() && v.isBlank() ? double(NAN) : v.jsNum(); };
    double x = number(a[0]), y = number(a[1]);
    return std::isnan(x) || std::isnan(y) ? a[0].str() == a[1].str() : x == y;
  };
  static auto same = exact;
  t["truefantommath_exactly_equal_block"] = {DO { return same(a); }, {"A", "B"}};
  t["truefantommath_not_exactly_equal_block"] = {DO { return !same(a); }, {"A", "B"}};
  t["truefantommath_almost_equal_block"] = {DO { return std::fabs(Value::compare(a[0], a[1])) <= .5; }, {"A", "B"}};
  t["truefantommath_not_almost_equal_block"] = {DO { return !(std::fabs(Value::compare(a[0], a[1])) <= .5); }, {"A", "B"}};
  t["truefantommath_between_or_equal"] = {DO { return Value::compare(a[0], a[1]) <= 0 && Value::compare(a[1], a[2]) <= 0; }, {"A", "B", "C"}};
  t["truefantommath_between"] = {DO { return Value::compare(a[0], a[1]) < 0 && Value::compare(a[1], a[2]) < 0; }, {"A", "B", "C"}};
  t["truefantommath_exactly_cont_block"] = {DO { return a[0].str().contains(a[1].str()); }, {"A", "B"}};
  t["truefantommath_sign_of"] = {DO { double x = a[0].num(); return double((x > 0) - (x < 0)); }, {"A"}};
  t["truefantommath_true_math_op"] = {DO {
      auto f = a[0].str().toLower();
      double x = a[1].num();
      return f == "sin" ? std::sin(x) : f == "cos" ? std::cos(x) : f == "tan" ? std::tan(x)
             : f == "asin" ? std::asin(x) : f == "acos" ? std::acos(x) : f == "atan" ? std::atan(x) : 0.;
    }, {"OPERATOR", "NUM"}};
  t["truefantommath_is_int_block"] = {DO { double x = a[0].jsNum(); return !std::isnan(x) && !a[0].isBlank() && x == std::trunc(x) && !(a[0].isStr() && a[0].str().contains('.')); }, {"A"}};
  t["truefantommath_is_float_block"] = {DO { double x = a[0].jsNum(); return !std::isnan(x) && !a[0].isBlank() && (x != std::trunc(x) || (a[0].isStr() && a[0].str().contains('.'))); }, {"A"}};
  t["truefantommath_is_safe_number_block"] = {DO { double x = a[0].num(); return x == std::trunc(x) && std::fabs(x) <= 9007199254740991.; }, {"A"}};
  t["truefantommath_pi_block"] = {DO { return M_PI; }, {}};
  t["truefantommath_e_block"] = {DO { return M_E; }, {}};
  t["truefantommath_infinity_block"] = {DO { return INFINITY; }, {}};
  t["truefantommath_is_number_block"] = {DO { return !std::isnan(a[0].jsNum()); }, {"A"}};
  // ---- clones, storage, files
  // Clones of the running sprite, oldest first. Variables are given by id.
  static auto clonesOf = [](VM &vm, const SpriteP &s) {
    std::vector<TargetP> out;
    for (auto &o : vm.order)
      if (o->sprite == s && !o->original)
        out.push_back(o);
    std::sort(out.begin(), out.end(), [](auto &x, auto &y) { return x->born < y->born; });
    return out;
  };
  static auto variable = [](VM &vm, Target &t, const Value &id) -> Value * {
    auto key = id.str();
    for (auto o : {&t, &vm.stageTarget()})
      for (auto &v : o->vars)
        if (v && !key.isEmpty() && v->id == key)
          return &v->value;
    return nullptr;
  };
  static auto matching = [](Ctx &c, const Value &id, const Value &wanted) {
    auto all = clonesOf(c.vm, c.t.sprite);
    std::erase_if(all, [&](auto &o) {
      auto v = variable(c.vm, *o, id);
      return !v || Value::compare(*v, wanted) != 0;
    });
    return all;
  };
  static auto original = [](Ctx &c) -> Target * {
    for (auto &o : c.vm.order)
      if (o->sprite == c.t.sprite && o->original)
        return o.get();
    return nullptr;
  };
  static auto thing = [](Target *t, const QString &what) -> Value {
    return !t ? Value(QString()) : what == "x position" ? Value(t->x) : what == "y position" ? Value(t->y)
           : what == "direction" ? Value(t->dir) : what == "costume num" ? Value(t->costume + 1)
           : what == "costume name" ? Value(t->skin() ? t->skin()->name : QString())
           : what == "size" ? Value(t->size) : what == "volume" ? Value(t->volume) : Value(QString());
  };
  static auto stopScripts = [](Ctx &c, Target *t) {
    for (auto &th : c.vm.threads)
      if (th->target.get() == t) {
        th->done = true;
        th->poll = nullptr;
      }
  };
  static auto cloneWith = [](Ctx &c, Target *from, const Value *a) {
    if (auto made = from ? c.vm.clone(*from) : nullptr)
      if (auto v = variable(c.vm, *made, a[0]))
        *v = a[1];
  };
  t["lmsclonesplus_whenCloneStartsWithVar"] = {DO { auto v = c.t.original ? nullptr : variable(c.vm, c.t, a[0]); return v && Value::compare(*v, a[1]) == 0; }, {"INPUTA", "INPUTB"}};
  t["lmsclonesplus_createCloneOfMyselfWithVar"] = {DO { cloneWith(c, &c.t, a); return {}; }, {"INPUTA", "INPUTB"}};
  t["lmsclonesplus_createCloneWithVar"] = {DO { cloneWith(c, original(c), a); return {}; }, {"INPUTA", "INPUTB"}};
  t["lmsclonesplus_touchingCloneWithVar"] = {DO {
      for (auto &o : matching(c, a[0], a[1]))
        if (o.get() != &c.t && o->visible && c.vm.touches(c.t, *o))
          return true;
      return false;
    }, {"INPUTA", "INPUTB"}};
  t["lmsclonesplus_touchingMainSprite"] = {DO { auto o = original(c); return !c.t.original && o && o->visible && c.vm.touches(c.t, *o); }, {}};
  t["lmsclonesplus_setVariableOfClone"] = {DO {
      for (auto &o : matching(c, a[2], a[3]))
        if (auto v = variable(c.vm, *o, a[0]))
          *v = a[1];
      return {};
    }, {"INPUTA", "INPUTB", "INPUTC", "INPUTD"}};
  t["lmsclonesplus_getVariableOfClone"] = {DO {
      auto all = matching(c, a[1], a[2]);
      auto v = all.empty() ? nullptr : variable(c.vm, *all.front(), a[0]);
      return v ? *v : Value(QString());
    }, {"INPUTA", "INPUTB", "INPUTC"}};
  t["lmsclonesplus_setVariableOfMainSprite"] = {DO { auto o = original(c); if (auto v = o ? variable(c.vm, *o, a[0]) : nullptr) *v = a[1]; return {}; }, {"INPUTA", "INPUTB"}};
  t["lmsclonesplus_getVariableOfMainSprite"] = {DO { auto o = original(c); auto v = o ? variable(c.vm, *o, a[0]) : nullptr; return v ? *v : Value(QString()); }, {"INPUT"}};
  t["lmsclonesplus_cloneExists"] = {DO { return !matching(c, a[0], a[1]).empty(); }, {"INPUTA", "INPUTB"}};
  t["lmsclonesplus_getThingOfClone"] = {DO { auto all = matching(c, a[1], a[2]); return thing(all.empty() ? nullptr : all.front().get(), a[0].str()); }, {"INPUTA", "INPUTB", "INPUTC"}};
  t["lmsclonesplus_getThingOfMainSprite"] = {DO { return thing(original(c), a[0].str()); }, {"INPUT"}};
  t["lmsclonesplus_stopScriptsInSprite"] = {DO { if (auto o = c.vm.findTarget(a[0].str())) stopScripts(c, o); return {}; }, {"INPUT"}};
  t["lmsclonesplus_stopScriptsInClone"] = {DO { for (auto &o : matching(c, a[0], a[1])) stopScripts(c, o.get()); return {}; }, {"INPUTA", "INPUTB"}};
  t["lmsclonesplus_stopScriptsInMainSprite"] = {DO { stopScripts(c, original(c)); return {}; }, {}};
  t["lmsclonesplus_deleteClonesInSprite"] = {DO {
      if (auto o = c.vm.findTarget(a[0].str()))
        for (auto &x : clonesOf(c.vm, o->sprite))
          c.vm.removeClone(x.get());
      return {};
    }, {"INPUT"}};
  t["lmsclonesplus_deleteCloneWithVar"] = {DO { for (auto &o : matching(c, a[0], a[1])) c.vm.removeClone(o.get()); return {}; }, {"INPUTA", "INPUTB"}};
  t["lmsclonesplus_spriteCloneCount"] = {DO { auto o = c.vm.findTarget(a[0].str()); return o ? double(clonesOf(c.vm, o->sprite).size()) : 0.; }, {"INPUT"}};
  t["lmsclonesplus_isClone"] = {DO { return !c.t.original; }, {}};
  t["lmsclonesplus_cloneCount"] = {DO { return c.vm.cloneCount(); }, {}};
  t["localstorage_setProjectId"] = {DO { c.vm.storage = a[0].str(); return {}; }, {"ID"}};
  t["localstorage_get"] = {DO { return Value::fromJson(store(c).value(a[0].str())); }, {"KEY"}};
  t["localstorage_set"] = {DO { store(c)[a[0].str()] = a[1].json(); keep(c); return {}; }, {"KEY", "VALUE"}};
  t["localstorage_remove"] = {DO { store(c).remove(a[0].str()); keep(c); return {}; }, {"KEY"}};
  t["localstorage_removeAll"] = {DO { store(c) = {}; keep(c); return {}; }, {}};
  t["localstorage_getAll"] = {DO { return jsonNames(store(c).keys()); }, {}};
  t["localstorage_keyCount"] = {DO { return int(store(c).size()); }, {}};
  t["localstorage_itemOfKey"] = {DO { return store(c).keys().value(int(qBound(0., a[0].num(), 1e9)) - 1); }, {"NUM"}};
  t["files_download"] = {DO { emit c.vm.saveWanted(a[0].str(), a[1].str()); return {}; }, {"text", "file"}};
  addAssetPrimitives(t);
  // ---- drawing order
  t["rngdepth_sort"] = {DO { sortDepth(c); return {}; }, {}};
  t["rngdepth_join"] = {DO { joinDepth(c); return {}; }, {}};
  // ---- the blocks of RNG Unlimited, which joined the ones above under one name
  for (auto [name, old] : {std::pair{"tintSprite", "SPtintOnly_tintSprite"}, {"readTextFile", "textloader_readTextFile"}, {"readTextUrl", "textloader_readTextUrl"},
                           {"prefetch", "textloader_prefetch"}, {"depthSort", "rngdepth_sort"}, {"depthJoin", "rngdepth_join"}}) {
    auto same = t[old];
    t["rng_" + QString(name)] = same;
  }
  static const auto sharpen = [](Ctx &c, const QString &start, bool all) {
    for (auto &x : c.t.sprite->costumes)
      if (x->name.startsWith(start) && (all || !x->name.endsWith('C')))
        x->sharp = true;
    c.vm.changed(c.t);
  };
  t["rng_mapSharpen"] = {DO { sharpen(c, a[0].str(), false); return {}; }, {"PREFIX"}};
  t["rng_mapExact"] = {DO { sharpen(c, a[0].str(), true); return {}; }, {"PREFIX"}};
  t["rng_mapPixels"] = {
      DO {
        double n = 0;
        QSet<const Sprite *> seen;
        for (auto &o : c.vm.order)
          if (!seen.contains(o->sprite.get())) {
            seen << o->sprite.get();
            for (auto &x : o->sprite->costumes)
              if (x->sharp)
                for (auto &img : std::as_const(x->levels))
                  n += double(img.width()) * img.height();
          }
        return std::round(n / 1e5) / 10;
      },
      {}};
  t["rng_setFPS"] = {
      DO {
        double fps = a[0].num();
        c.vm.perDraw = fps > 0 ? int(qBound(1., std::round(60 / fps), 60.)) : 60;
        c.vm.untilDraw = 0;
        return {};
      },
      {"FPS"}};
  t["rng_getFPS"] = {DO { return 60. / c.vm.perDraw; }, {}};
  t["rng_drawOnly"] = {DO { c.th.drawOnly = true; return {}; }, {}};
}
