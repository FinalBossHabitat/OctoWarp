#include "specs.h"
#include "vm.h"
#include <QDateTime>
#include <QProcess>
#include <cmath>

namespace {
double randomIn(double a, double b) {
  return a + (b - a) * QRandomGenerator::global()->generateDouble();
}
void waitUntil(Ctx &c, std::function<bool(Ctx &, Value &)> fn) {
  c.th.poll = std::move(fn);
}
void waitFor(Ctx &c, double seconds) {
  double end = c.vm.now() + qMax(0., seconds * 1000);
  c.vm.redraw = true;
  waitUntil(c, [end](Ctx &x, Value &) { return x.vm.now() >= end; });
}
void waitThreads(Ctx &c, std::vector<ThreadP> started) {
  if (started.empty())
    return;
  waitUntil(c, [started](Ctx &, Value &) {
    return std::all_of(started.begin(), started.end(),
                       [](auto &t) { return t->done; });
  });
}
bool locate(Ctx &c, const QString &name, double &x, double &y) {
  if (name == "_mouse_") {
    x = c.vm.mouseX;
    y = c.vm.mouseY;
  } else if (name == "_random_") {
    x = std::round(randomIn(-.5, .5) * c.vm.opt.width);
    y = std::round(randomIn(-.5, .5) * c.vm.opt.height);
  } else if (auto t = c.vm.findTarget(name)) {
    x = t->x;
    y = t->y;
  } else
    return false;
  return true;
}
void glide(Ctx &c, double seconds, double x, double y) {
  if (seconds <= 0) {
    c.vm.moveTo(c.t, x, y);
    return;
  }
  double start = c.vm.now(), sx = c.t.x, sy = c.t.y;
  c.vm.redraw = true;
  waitUntil(c, [=](Ctx &k, Value &) {
    double f = (k.vm.now() - start) / (seconds * 1000);
    if (f >= 1) {
      k.vm.moveTo(k.t, x, y);
      return true;
    }
    k.vm.moveTo(k.t, sx + (x - sx) * f, sy + (y - sy) * f);
    return false;
  });
}
int effectIndex(const QString &s) {
  static const QStringList names = {"COLOR",  "FISHEYE",    "WHIRL", "PIXELATE",
                                    "MOSAIC", "BRIGHTNESS", "GHOST"};
  return int(names.indexOf(s.toUpper()));
}
void setEffect(Ctx &c, int i, double v) {
  if (i < 0)
    return;
  if (i == FxGhost)
    v = qBound(0., v, 100.);
  if (i == FxBrightness)
    v = qBound(-100., v, 100.);
  c.t.fx[i] = v;
  c.vm.changed(c.t);
}
void setSoundEffect(Ctx &c, const QString &name, double v) {
  if (name.toUpper() == "PITCH")
    c.t.pitch = c.vm.opt.removeLimits ? v : qBound(-360., v, 360.);
  else
    c.t.pan = qBound(-100., v, 100.);
  c.vm.applyAudio(c.t);
  // Scratch yields here so that sound loops do not starve the frame.
  c.vm.redraw = true;
}
double degrees(double d, double (*f)(double)) {
  return std::round(f(d * M_PI / 180) * 1e10) / 1e10;
}
double mathop(const QString &op, double n) {
  if (op == "abs") return std::fabs(n);
  if (op == "floor") return std::floor(n);
  if (op == "ceiling") return std::ceil(n);
  if (op == "sqrt") return std::sqrt(n);
  if (op == "sin") return degrees(n, std::sin);
  if (op == "cos") return degrees(n, std::cos);
  if (op == "tan") {
    double a = std::fmod(n, 360);
    if (a == 90 || a == -270) return INFINITY;
    if (a == -90 || a == 270) return -INFINITY;
    return degrees(a, std::tan);
  }
  if (op == "asin") return std::asin(n) * 180 / M_PI;
  if (op == "acos") return std::acos(n) * 180 / M_PI;
  if (op == "atan") return std::atan(n) * 180 / M_PI;
  if (op == "ln") return std::log(n);
  if (op == "log") return std::log(n) / M_LN10;
  if (op == "e ^") return std::exp(n);
  if (op == "10 ^") return std::pow(10, n);
  return 0;
}
List &listAt(Ctx &c, const Value &slot) {
  int i = int(slot.raw());
  return i < 0 ? *c.vm.stageTarget().lists[-1 - i] : *c.t.lists[i];
}
enum { Invalid = 0, All = -1 };
int listIndex(const Value &v, size_t size, bool all) {
  double n;
  if (v.isNum())
    n = v.raw();
  else {
    auto s = v.str();
    if (s == "all")
      return all ? All : Invalid;
    if (s == "last")
      return int(size);
    if (s == "random" || s == "any")
      return size ? QRandomGenerator::global()->bounded(int(size)) + 1 : Invalid;
    n = v.num();
  }
  n = std::floor(n);
  return n >= 1 && n <= double(size) ? int(n) : Invalid;
}
QString listText(const List &l) {
  bool single = !l.items.empty();
  for (auto &v : l.items)
    if (!v.isStr() || v.str().size() != 1) {
      single = false;
      break;
    }
  QStringList parts;
  for (auto &v : l.items)
    parts << v.str();
  return parts.join(single ? "" : " ");
}
QRgb colorOf(const Value &v) {
  auto s = v.str();
  if (s.startsWith('#')) {
    QColor c(s);
    return c.isValid() ? c.rgb() : qRgb(0, 0, 0);
  }
  auto n = quint32(qint64(v.num()));
  return n | (n >> 24 ? 0 : 0xff000000u);
}
void penParam(Ctx &c, const QString &name, double v, bool change) {
  auto &p = c.t.pen;
  auto wrap = [](double x) { return x - std::floor(x / 100) * 100; };
  auto set = [&](double &slot, bool cyclic) {
    double x = change ? slot + v : v;
    slot = cyclic ? wrap(x) : qBound(0., x, 100.);
  };
  if (name == "color") set(p.hue, true);
  else if (name == "saturation") set(p.sat, false);
  else if (name == "brightness") set(p.bright, false);
  else if (name == "transparency") set(p.alpha, false);
}
void legacyPen(Pen &p, double shade) {
  // Scratch 2 shade: 50 is the pure hue, 0 black, 100 white.
  p.shade = shade - std::floor(shade / 200) * 200;
  double s = p.shade > 100 ? 200 - p.shade : p.shade;
  auto base = QColor::fromHsvF(float(p.hue / 100), 1, 1);
  auto mix = [&](double to, double f) {
    return QColor::fromRgbF(float(base.redF() + (to - base.redF()) * f),
                            float(base.greenF() + (to - base.greenF()) * f),
                            float(base.blueF() + (to - base.blueF()) * f));
  };
  double hue = p.hue;
  p.setColor(s < 50 ? mix(0, 1 - (10 + s) / 60) : mix(1, (s - 50) / 60));
  p.hue = hue;
}
void penSize(Ctx &c, double v) {
  c.t.pen.size = c.vm.opt.removeLimits ? qMax(0., v) : qBound(1., v, 1200.);
}
double beats(Ctx &c, const Value &v) {
  double b = v.num();
  return (c.vm.opt.removeLimits ? qMax(0., b) : qBound(0., b, 100.)) * 60 /
         c.vm.tempo;
}
void setTempo(Ctx &c, double v) {
  c.vm.tempo = c.vm.opt.removeLimits ? qMax(1., v) : qBound(20., v, 500.);
}
Value current(const QString &what) {
  auto now = QDateTime::currentDateTime();
  auto k = what.toLower();
  if (k == "year") return now.date().year();
  if (k == "month") return now.date().month();
  if (k == "date") return now.date().day();
  if (k == "dayofweek") return now.date().dayOfWeek() % 7 + 1;
  if (k == "hour") return now.time().hour();
  if (k == "minute") return now.time().minute();
  if (k == "second") return now.time().second();
  return 0;
}
Value attribute(Ctx &c, const QString &property, const QString &object) {
  Target *t = object == "_stage_" ? &c.vm.stageTarget() : c.vm.findTarget(object);
  if (!t)
    return 0;
  auto costumeName = [&] { return t->skin() ? t->skin()->name : QString(); };
  if (t->stage()) {
    if (property == "background #" || property == "backdrop #")
      return t->costume + 1;
    if (property == "backdrop name") return costumeName();
  } else {
    if (property == "x position") return t->x;
    if (property == "y position") return t->y;
    if (property == "direction") return t->dir;
    if (property == "costume #") return t->costume + 1;
    if (property == "costume name") return costumeName();
    if (property == "size") return std::round(t->size);
  }
  if (property == "volume")
    return t->volume;
  for (int i = 0; i < t->sprite->varIds.size(); ++i)
    if (!t->sprite->varIds[i].isEmpty() && t->vars[i]->name == property)
      return t->vars[i]->value;
  return 0;
}
bool touchingObject(Ctx &c, const QString &name) {
  if (name == "_mouse_")
    return c.vm.touchesPoint(c.t, c.vm.mouseX, c.vm.mouseY);
  if (name == "_edge_") {
    auto b = c.vm.bounds(c.t);
    double w = c.vm.opt.width / 2., h = c.vm.opt.height / 2.;
    return b.left() < -w || b.right() > w || b.top() < -h || b.bottom() > h;
  }
  for (auto &o : c.vm.order)
    if (!o->stage() && o->sprite->name == name && o.get() != &c.t &&
        o->visible && c.vm.touches(c.t, *o))
      return true;
  return false;
}
void speakText(Ctx &c, const QString &text) {
  // Speech runs in espeak-ng when it is installed; the text goes in on stdin.
  // Windows brings its own voices, so those are used there instead.
  static const auto espeak = QStandardPaths::findExecutable("espeak-ng");
#ifdef Q_OS_WIN
  static const bool own = espeak.isEmpty();
  static const auto tool = own ? QStandardPaths::findExecutable("powershell") : espeak;
#else
  static const bool own = false;
  static const auto &tool = espeak;
#endif
  if (tool.isEmpty())
    return;
  struct Voice {
    const char *variant;
    int pitch, speed;
  };
  static const QHash<QString, Voice> voices = {{"ALTO", {"f3", 55, 165}},
                                               {"TENOR", {"m3", 45, 165}},
                                               {"SQUEAK", {"f4", 95, 190}},
                                               {"GIANT", {"m7", 5, 125}},
                                               {"KITTEN", {"f5", 99, 175}}};
  auto v = voices.value(c.t.voice, voices["ALTO"]);
  auto lang = c.vm.stageTarget().voice;
  static const QRegularExpression code("^[a-z]{2,3}(-[a-z]{2,4})?$");
  if (!code.match(lang).hasMatch())
    lang = "en";
  auto p = std::shared_ptr<QProcess>(new QProcess, [](QProcess *q) {
    q->kill();
    q->deleteLater();
  });
  auto words = c.t.voice == "KITTEN"
                   ? QString(text).replace(QRegularExpression("\\S+"), "meow")
                   : text;
  if (own) {
    auto script = QString("$ErrorActionPreference='Stop';"
                          "Add-Type -AssemblyName System.Speech;"
                          "$in=New-Object IO.StreamReader([Console]::OpenStandardInput(),[Text.Encoding]::UTF8);"
                          "$s=New-Object Speech.Synthesis.SpeechSynthesizer;"
                          "try{$s.SelectVoiceByHints('NotSet','NotSet',0,'%1')}catch{};"
                          "$s.Rate=%2;$m=New-Object IO.MemoryStream;$s.SetOutputToWaveStream($m);"
                          "$s.Speak($in.ReadToEnd());$s.Dispose();"
                          "$o=[Console]::OpenStandardOutput();$b=$m.ToArray();$o.Write($b,0,$b.Length);$o.Flush()")
                      .arg(lang)
                      .arg(qBound(-10, (v.speed - 165) / 8, 10));
    p->start(tool, {"-NoProfile", "-NonInteractive", "-Command", script});
  } else
    p->start(tool, {"--stdin", "--stdout", "-v", lang + "+" + v.variant, "-p",
                  QString::number(v.pitch), "-s", QString::number(v.speed)});
  p->write(words.toUtf8());
  p->closeWriteChannel();
  auto sound = std::make_shared<int>(-1);
  waitUntil(c, [p, sound](Ctx &x, Value &) {
    if (*sound < 0) {
      if (p->state() != QProcess::NotRunning && !p->waitForFinished(0))
        return false;
      *sound = x.vm.mixer.play(decodeAudio(p->readAllStandardOutput()), &x.t);
    }
    return !*sound || !x.vm.mixer.playing(*sound);
  });
}
} // namespace

#define DO [](Ctx & c, Value * a) -> Value
#define NOTHING (void)c, (void)a, Value()

static const QHash<QString, PrimDef> &corePrimitives() {
  static const QHash<QString, PrimDef> table = {
      // ---- motion
      {"motion_movesteps",
       {DO {
          double r = (90 - c.t.dir) * M_PI / 180, n = a[0].num();
          c.vm.moveTo(c.t, c.t.x + n * std::cos(r), c.t.y + n * std::sin(r));
          return {};
        },
        {"STEPS"}}},
      {"motion_turnright",
       {DO { c.vm.setDirection(c.t, c.t.dir + a[0].num()); return {}; },
        {"DEGREES"}}},
      {"motion_turnleft",
       {DO { c.vm.setDirection(c.t, c.t.dir - a[0].num()); return {}; },
        {"DEGREES"}}},
      {"motion_goto",
       {DO {
          double x, y;
          if (locate(c, a[0].str(), x, y))
            c.vm.moveTo(c.t, x, y);
          return {};
        },
        {"TO"}}},
      {"motion_gotoxy",
       {DO { c.vm.moveTo(c.t, a[0].num(), a[1].num()); return {}; }, {"X", "Y"}}},
      {"motion_glideto",
       {DO {
          double x, y;
          if (locate(c, a[1].str(), x, y))
            glide(c, a[0].num(), x, y);
          return {};
        },
        {"SECS", "TO"}}},
      {"motion_glidesecstoxy",
       {DO { glide(c, a[0].num(), a[1].num(), a[2].num()); return {}; },
        {"SECS", "X", "Y"}}},
      {"motion_pointindirection",
       {DO { c.vm.setDirection(c.t, a[0].num()); return {}; }, {"DIRECTION"}}},
      {"motion_pointtowards",
       {DO {
          double x, y;
          auto s = a[0].str();
          if (s == "_random_")
            c.vm.setDirection(c.t, std::round(randomIn(-180, 180)));
          else if (locate(c, s, x, y))
            c.vm.setDirection(
                c.t, 90 - std::atan2(y - c.t.y, x - c.t.x) * 180 / M_PI);
          return {};
        },
        {"TOWARDS"}}},
      {"motion_changexby",
       {DO { c.vm.moveTo(c.t, c.t.x + a[0].num(), c.t.y); return {}; }, {"DX"}}},
      {"motion_setx",
       {DO { c.vm.moveTo(c.t, a[0].num(), c.t.y); return {}; }, {"X"}}},
      {"motion_changeyby",
       {DO { c.vm.moveTo(c.t, c.t.x, c.t.y + a[0].num()); return {}; }, {"DY"}}},
      {"motion_sety",
       {DO { c.vm.moveTo(c.t, c.t.x, a[0].num()); return {}; }, {"Y"}}},
      {"motion_ifonedgebounce",
       {DO {
          auto b = c.vm.bounds(c.t);
          double w = c.vm.opt.width / 2., h = c.vm.opt.height / 2.;
          double gap[4] = {qMax(0., w + b.left()), qMax(0., h - b.bottom()),
                           qMax(0., w - b.right()), qMax(0., h + b.top())};
          int near = 0;
          for (int i = 1; i < 4; ++i)
            if (gap[i] < gap[near])
              near = i;
          if (gap[near] > 0)
            return {};
          double r = (90 - c.t.dir) * M_PI / 180;
          double dx = std::cos(r), dy = -std::sin(r);
          if (near == 0) dx = qMax(.2, std::fabs(dx));
          if (near == 1) dy = qMax(.2, std::fabs(dy));
          if (near == 2) dx = -qMax(.2, std::fabs(dx));
          if (near == 3) dy = -qMax(.2, std::fabs(dy));
          c.vm.setDirection(c.t, std::atan2(dy, dx) * 180 / M_PI + 90);
          b = c.vm.bounds(c.t);
          double x = c.t.x, y = c.t.y;
          if (b.left() < -w) x += -w - b.left();
          if (b.right() > w) x += w - b.right();
          if (b.bottom() > h) y += h - b.bottom();
          if (b.top() < -h) y += -h - b.top();
          c.vm.moveTo(c.t, x, y);
          return {};
        },
        {}}},
      {"motion_setrotationstyle",
       {DO {
          auto s = a[0].str();
          c.t.rotation = s == "left-right"     ? Target::LeftRight
                         : s == "don't rotate" ? Target::None
                                               : Target::All;
          c.vm.changed(c.t);
          return {};
        },
        {"STYLE"}}},
      {"motion_xposition", {DO { (void)a; return c.t.x; }, {}}},
      {"motion_yposition", {DO { (void)a; return c.t.y; }, {}}},
      {"motion_direction", {DO { (void)a; return c.t.dir; }, {}}},
      {"motion_scroll_right", {DO { return NOTHING; }, {}}},
      {"motion_scroll_up", {DO { return NOTHING; }, {}}},
      {"motion_align_scene", {DO { return NOTHING; }, {}}},
      {"motion_xscroll", {DO { return NOTHING; }, {}}},
      {"motion_yscroll", {DO { return NOTHING; }, {}}},
      // ---- looks
      {"looks_say", {DO { c.vm.say(c.t, a[0].str(), false); return {}; }, {"MESSAGE"}}},
      {"looks_think", {DO { c.vm.say(c.t, a[0].str(), true); return {}; }, {"MESSAGE"}}},
      {"looks_sayforsecs",
       {DO {
          c.vm.say(c.t, a[0].str(), false);
          double end = c.vm.now() + 1000 * a[1].num();
          waitUntil(c, [end, n = c.t.bubble.serial](Ctx &x, Value &) {
            if (x.vm.now() < end)
              return false;
            if (x.t.bubble.serial == n)
              x.vm.say(x.t, "", false);
            return true;
          });
          return {};
        },
        {"MESSAGE", "SECS"}}},
      {"looks_thinkforsecs",
       {DO {
          c.vm.say(c.t, a[0].str(), true);
          double end = c.vm.now() + 1000 * a[1].num();
          waitUntil(c, [end, n = c.t.bubble.serial](Ctx &x, Value &) {
            if (x.vm.now() < end)
              return false;
            if (x.t.bubble.serial == n)
              x.vm.say(x.t, "", true);
            return true;
          });
          return {};
        },
        {"MESSAGE", "SECS"}}},
      {"looks_switchcostumeto",
       {DO { c.vm.setCostume(c.t, a[0]); return {}; }, {"COSTUME"}}},
      {"looks_nextcostume",
       {DO { (void)a; c.vm.setCostumeIndex(c.t, c.t.costume + 1); return {}; }, {}}},
      {"looks_switchbackdropto",
       {DO {
          auto &s = c.vm.stageTarget();
          c.vm.setCostume(s, a[0], true);
          if (s.skin())
            c.vm.startHats("event_whenbackdropswitchesto", s.skin()->name);
          return {};
        },
        {"BACKDROP"}}},
      {"looks_switchbackdroptoandwait",
       {DO {
          auto &s = c.vm.stageTarget();
          c.vm.setCostume(s, a[0], true);
          if (s.skin())
            waitThreads(c, c.vm.startHats("event_whenbackdropswitchesto",
                                          s.skin()->name));
          return {};
        },
        {"BACKDROP"}}},
      {"looks_nextbackdrop",
       {DO {
          (void)a;
          auto &s = c.vm.stageTarget();
          c.vm.setCostumeIndex(s, s.costume + 1);
          if (s.skin())
            c.vm.startHats("event_whenbackdropswitchesto", s.skin()->name);
          return {};
        },
        {}}},
      {"looks_changesizeby",
       {DO { c.vm.setSize(c.t, c.t.size + a[0].num()); return {}; }, {"CHANGE"}}},
      {"looks_setsizeto", {DO { c.vm.setSize(c.t, a[0].num()); return {}; }, {"SIZE"}}},
      {"looks_changeeffectby",
       {DO {
          int i = effectIndex(a[0].str());
          if (i >= 0)
            setEffect(c, i, c.t.fx[i] + a[1].num());
          return {};
        },
        {"EFFECT", "CHANGE"}}},
      {"looks_seteffectto",
       {DO { setEffect(c, effectIndex(a[0].str()), a[1].num()); return {}; },
        {"EFFECT", "VALUE"}}},
      {"looks_cleargraphiceffects",
       {DO {
          (void)a;
          std::fill(c.t.fx, c.t.fx + FxCount, 0.);
          c.t.tint = 0xffffffff;
          c.vm.changed(c.t);
          return {};
        },
        {}}},
      {"looks_show",
       {DO { (void)a; c.t.visible = true; c.vm.redraw = true; return {}; }, {}}},
      {"looks_hide",
       {DO { (void)a; c.vm.changed(c.t); c.t.visible = false; return {}; }, {}}},
      {"looks_gotofrontback",
       {DO {
          c.vm.goLayer(&c.t, a[0].str() == "front" ? int(c.vm.order.size()) : 1);
          return {};
        },
        {"FRONT_BACK"}}},
      {"looks_goforwardbackwardlayers",
       {DO {
          auto &o = c.vm.order;
          int at = 0;
          while (at < int(o.size()) && o[at].get() != &c.t)
            ++at;
          double n = qBound(-1e6, a[1].num(), 1e6);
          c.vm.goLayer(&c.t, at + int(a[0].str() == "forward" ? n : -n));
          return {};
        },
        {"FORWARD_BACKWARD", "NUM"}}},
      {"looks_costumenumbername",
       {DO {
          if (a[0].str() == "number")
            return c.t.costume + 1;
          return c.t.skin() ? c.t.skin()->name : QString();
        },
        {"NUMBER_NAME"}}},
      {"looks_backdropnumbername",
       {DO {
          auto &s = c.vm.stageTarget();
          if (a[0].str() == "number")
            return s.costume + 1;
          return s.skin() ? s.skin()->name : QString();
        },
        {"NUMBER_NAME"}}},
      {"looks_size", {DO { (void)a; return std::round(c.t.size); }, {}}},
      {"looks_hideallsprites", {DO { return NOTHING; }, {}}},
      {"looks_changestretchby", {DO { return NOTHING; }, {}}},
      {"looks_setstretchto", {DO { return NOTHING; }, {}}},
      // ---- sound
      {"sound_play", {DO { c.vm.playSound(c.t, a[0]); return {}; }, {"SOUND_MENU"}}},
      {"sound_playuntildone",
       {DO {
          if (int id = c.vm.playSound(c.t, a[0]))
            waitUntil(c, [id](Ctx &x, Value &) { return !x.vm.mixer.playing(id); });
          return {};
        },
        {"SOUND_MENU"}}},
      {"sound_stopallsounds", {DO { (void)a; c.vm.mixer.stopAll(); return {}; }, {}}},
      {"sound_changeeffectby",
       {DO {
          auto n = a[0].str();
          setSoundEffect(c, n, (n.toUpper() == "PITCH" ? c.t.pitch : c.t.pan) + a[1].num());
          return {};
        },
        {"EFFECT", "VALUE"}}},
      {"sound_seteffectto",
       {DO { setSoundEffect(c, a[0].str(), a[1].num()); return {}; }, {"EFFECT", "VALUE"}}},
      {"sound_cleareffects",
       {DO {
          (void)a;
          c.t.pitch = c.t.pan = 0;
          c.vm.applyAudio(c.t);
          return {};
        },
        {}}},
      {"sound_changevolumeby",
       {DO {
          c.t.volume = qBound(0., c.t.volume + a[0].num(), 100.);
          c.vm.applyAudio(c.t);
          c.vm.redraw = true;
          return {};
        },
        {"VOLUME"}}},
      {"sound_setvolumeto",
       {DO {
          c.t.volume = qBound(0., a[0].num(), 100.);
          c.vm.applyAudio(c.t);
          c.vm.redraw = true;
          return {};
        },
        {"VOLUME"}}},
      {"sound_volume", {DO { (void)a; return c.t.volume; }, {}}},
      // ---- events
      {"event_broadcast",
       {DO {
          if (auto s = a[0].str(); !s.isEmpty())
            c.vm.startHats("event_whenbroadcastreceived", s);
          return {};
        },
        {"BROADCAST_INPUT"}}},
      {"event_broadcastandwait",
       {DO {
          if (auto s = a[0].str(); !s.isEmpty())
            waitThreads(c, c.vm.startHats("event_whenbroadcastreceived", s));
          return {};
        },
        {"BROADCAST_INPUT"}}},
      // ---- control
      {"control_wait", {DO { waitFor(c, a[0].num()); return {}; }, {"DURATION"}}},
      {"control_stop",
       {DO {
          (void)a;
          for (auto &th : c.vm.threads)
            if (th.get() != &c.th && th->target.get() == &c.t)
              th->done = true;
          return {};
        },
        {}}},
      {"control_create_clone_of",
       {DO {
          auto s = a[0].str();
          auto t = s == "_myself_" ? &c.t : c.vm.findTarget(s);
          if (t)
            c.vm.clone(*t);
          return {};
        },
        {"CLONE_OPTION"}}},
      {"control_delete_this_clone",
       {DO { (void)a; c.vm.removeClone(&c.t); return {}; }, {}}},
      {"control_get_counter", {DO { (void)a; return c.vm.counter; }, {}}},
      {"control_incr_counter", {DO { (void)a; ++c.vm.counter; return {}; }, {}}},
      {"control_clear_counter", {DO { (void)a; c.vm.counter = 0; return {}; }, {}}},
      // ---- sensing
      {"sensing_touchingobject",
       {DO { return touchingObject(c, a[0].str()); }, {"TOUCHINGOBJECTMENU"}}},
      {"sensing_touchingcolor",
       {DO { return c.vm.touchingColor(c.t, colorOf(a[0])); }, {"COLOR"}}},
      {"sensing_coloristouchingcolor",
       {DO {
          QRgb mask = colorOf(a[0]);
          return c.vm.touchingColor(c.t, colorOf(a[1]), &mask);
        },
        {"COLOR", "COLOR2"}}},
      {"sensing_distanceto",
       {DO {
          double x, y;
          if (c.t.stage() || !locate(c, a[0].str(), x, y))
            return 10000;
          return std::hypot(x - c.t.x, y - c.t.y);
        },
        {"DISTANCETOMENU"}}},
      {"sensing_askandwait",
       {DO {
          auto text = a[0].str();
          auto mine = std::make_shared<bool>(false);
          waitUntil(c, [text, mine](Ctx &x, Value &) {
            if (!*mine) {
              if (x.vm.asking)
                return false;
              *mine = x.vm.asking = true;
              bool bubble = !x.t.stage() && x.t.visible;
              x.vm.question = bubble ? QString() : text;
              if (bubble)
                x.vm.say(x.t, text, false);
              x.vm.redraw = true;
              return false;
            }
            if (x.vm.asking)
              return false;
            if (!x.t.stage())
              x.vm.say(x.t, "", false);
            return true;
          });
          return {};
        },
        {"QUESTION"}}},
      {"sensing_answer", {DO { (void)a; return c.vm.answer; }, {}}},
      {"sensing_keypressed",
       {DO { return c.vm.keyDown(keyNameFromScratch(a[0])); }, {"KEY_OPTION"}}},
      {"sensing_mousedown", {DO { (void)a; return c.vm.mouseButtons != 0; }, {}}},
      {"sensing_mousex", {DO { (void)a; return std::round(c.vm.mouseX); }, {}}},
      {"sensing_mousey", {DO { (void)a; return std::round(c.vm.mouseY); }, {}}},
      {"sensing_setdragmode",
       {DO { c.t.draggable = a[0].str() == "draggable"; return {}; }, {"DRAG_MODE"}}},
      {"sensing_loudness", {DO { (void)a; return c.vm.loudness(); }, {}}},
      {"sensing_loud", {DO { (void)a; return c.vm.loudness() > 10; }, {}}},
      {"sensing_timer", {DO { (void)a; return c.vm.timerSeconds(); }, {}}},
      {"sensing_resettimer", {DO { (void)a; c.vm.resetTimer(); return {}; }, {}}},
      {"sensing_of",
       {DO { return attribute(c, a[0].str(), a[1].str()); }, {"PROPERTY", "OBJECT"}}},
      {"sensing_current",
       {DO { (void)c; return current(a[0].str()); }, {"CURRENTMENU"}}},
      {"sensing_dayssince2000",
       {DO {
          (void)c, (void)a;
          auto start = QDateTime({2000, 1, 1}, {0, 0});
          auto now = QDateTime::currentDateTime();
          double ms = double(start.msecsTo(now)) +
                      1000. * (now.offsetFromUtc() - start.offsetFromUtc());
          return ms / 86400000;
        },
        {}}},
      {"sensing_username", {DO { (void)a; return c.vm.opt.username; }, {}}},
      {"sensing_userid", {DO { return NOTHING; }, {}}},
      // OctoWarp never connects a project to the network.
      {"sensing_online", {DO { (void)c, (void)a; return false; }, {}}},
      // ---- operators not covered by bytecode
      {"operator_random",
       {DO {
          (void)c;
          double x = a[0].num(), y = a[1].num();
          double lo = qMin(x, y), hi = qMax(x, y);
          if (lo == hi)
            return lo;
          if (a[0].isInt() && a[1].isInt())
            return lo + std::floor(randomIn(0, 1) * (hi + 1 - lo));
          return randomIn(lo, hi);
        },
        {"FROM", "TO"}}},
      {"operator_join",
       {DO { (void)c; return a[0].str() + a[1].str(); }, {"STRING1", "STRING2"}}},
      {"operator_letter_of",
       {DO {
          (void)c;
          auto s = a[1].str();
          double n = std::trunc(a[0].num() - 1);
          return n >= 0 && n < double(s.size()) && a[0].num() >= 1
                     ? QString(s[qsizetype(n)])
                     : QString();
        },
        {"LETTER", "STRING"}}},
      {"operator_length",
       {DO { (void)c; return double(a[0].str().size()); }, {"STRING"}}},
      {"operator_contains",
       {DO {
          (void)c;
          return a[0].str().toLower().contains(a[1].str().toLower());
        },
        {"STRING1", "STRING2"}}},
      {"operator_mathop",
       {DO { (void)c; return mathop(a[0].str().toLower(), a[1].num()); },
        {"OPERATOR", "NUM"}}},
      // ---- lists; the first argument is a compiled slot
      {"data_listcontents", {DO { return listText(listAt(c, a[0])); }, {"LIST"}}},
      {"data_addtolist",
       {DO {
          auto &l = listAt(c, a[0]);
          if (l.items.size() < 200000 || c.vm.opt.removeLimits) {
            l.items.push_back(a[1]);
            ++l.revision;
          }
          return {};
        },
        {"LIST", "ITEM"}}},
      {"data_deleteoflist",
       {DO {
          auto &l = listAt(c, a[0]);
          int i = listIndex(a[1], l.items.size(), true);
          if (i == All)
            l.items.clear();
          else if (i != Invalid)
            l.items.erase(l.items.begin() + i - 1);
          ++l.revision;
          return {};
        },
        {"LIST", "INDEX"}}},
      {"data_deletealloflist",
       {DO { auto &l = listAt(c, a[0]); l.items.clear(); ++l.revision; return {}; },
        {"LIST"}}},
      {"data_insertatlist",
       {DO {
          auto &l = listAt(c, a[0]);
          int i = listIndex(a[1], l.items.size() + 1, false);
          if (i != Invalid && (l.items.size() < 200000 || c.vm.opt.removeLimits)) {
            l.items.insert(l.items.begin() + i - 1, a[2]);
            ++l.revision;
          }
          return {};
        },
        {"LIST", "INDEX", "ITEM"}}},
      {"data_replaceitemoflist",
       {DO {
          auto &l = listAt(c, a[0]);
          int i = listIndex(a[1], l.items.size(), false);
          if (i != Invalid) {
            l.items[i - 1] = a[2];
            ++l.revision;
          }
          return {};
        },
        {"LIST", "INDEX", "ITEM"}}},
      {"data_itemoflist",
       {DO {
          auto &l = listAt(c, a[0]);
          int i = listIndex(a[1], l.items.size(), false);
          return i == Invalid ? Value(QString()) : l.items[i - 1];
        },
        {"LIST", "INDEX"}}},
      {"data_itemnumoflist",
       {DO {
          auto &l = listAt(c, a[0]);
          for (size_t i = 0; i < l.items.size(); ++i)
            if (Value::compare(l.items[i], a[1]) == 0)
              return double(i + 1);
          return 0;
        },
        {"LIST", "ITEM"}}},
      {"data_lengthoflist",
       {DO { return double(listAt(c, a[0]).items.size()); }, {"LIST"}}},
      {"data_listcontainsitem",
       {DO {
          for (auto &v : listAt(c, a[0]).items)
            if (Value::compare(v, a[1]) == 0)
              return true;
          return false;
        },
        {"LIST", "ITEM"}}},
      {"data_showvariable", {DO { c.vm.showMonitor(a[0].str(), true); return {}; }, {"#id"}}},
      {"data_hidevariable", {DO { c.vm.showMonitor(a[0].str(), false); return {}; }, {"#id"}}},
      {"data_showlist", {DO { c.vm.showMonitor(a[0].str(), true); return {}; }, {"#id"}}},
      {"data_hidelist", {DO { c.vm.showMonitor(a[0].str(), false); return {}; }, {"#id"}}},
      // ---- pen
      {"pen_clear", {DO { (void)a; c.vm.penClear(); c.vm.redraw = true; return {}; }, {}}},
      {"pen_stamp", {DO { (void)a; c.vm.penStamp(c.t); c.vm.redraw = true; return {}; }, {}}},
      {"pen_penDown",
       {DO {
          (void)a;
          if (!c.t.stage()) {
            c.t.pen.down = true;
            c.vm.penLine(c.t, c.t.x, c.t.y, c.t.x, c.t.y);
            c.vm.redraw = true;
          }
          return {};
        },
        {}}},
      {"pen_penUp", {DO { (void)a; c.t.pen.down = false; return {}; }, {}}},
      {"pen_setPenColorToColor",
       {DO {
          QRgb v = colorOf(a[0]);
          c.t.pen.setColor(QColor::fromRgba(v));
          return {};
        },
        {"COLOR"}}},
      {"pen_changePenColorParamBy",
       {DO { penParam(c, a[0].str(), a[1].num(), true); return {}; },
        {"COLOR_PARAM", "VALUE"}}},
      {"pen_setPenColorParamTo",
       {DO { penParam(c, a[0].str(), a[1].num(), false); return {}; },
        {"COLOR_PARAM", "VALUE"}}},
      {"pen_changePenSizeBy",
       {DO { penSize(c, c.t.pen.size + a[0].num()); return {}; }, {"SIZE"}}},
      {"pen_setPenSizeTo", {DO { penSize(c, a[0].num()); return {}; }, {"SIZE"}}},
      {"pen_setPenShadeToNumber",
       {DO { legacyPen(c.t.pen, a[0].num()); return {}; }, {"SHADE"}}},
      {"pen_changePenShadeBy",
       {DO { legacyPen(c.t.pen, c.t.pen.shade + a[0].num()); return {}; }, {"SHADE"}}},
      {"pen_setPenHueToNumber",
       {DO {
          penParam(c, "color", a[0].num() / 2, false);
          c.t.pen.alpha = 0;
          legacyPen(c.t.pen, c.t.pen.shade);
          return {};
        },
        {"HUE"}}},
      {"pen_changePenHueBy",
       {DO {
          penParam(c, "color", a[0].num() / 2, true);
          legacyPen(c.t.pen, c.t.pen.shade);
          return {};
        },
        {"HUE"}}},
      // ---- music
      {"music_playDrumForBeats",
       {DO {
          int d = int(std::fmod(qMax(0., a[0].num() - 1), 18)) + 1;
          static QHash<int, ClipP> kit;
          if (!kit.contains(d))
            kit[d] = synthDrum(d);
          c.vm.applyAudio(c.t);
          c.vm.mixer.play(kit[d], &c.t);
          waitFor(c, beats(c, a[1]));
          return {};
        },
        {"DRUM", "BEATS"}}},
      {"music_restForBeats", {DO { waitFor(c, beats(c, a[0])); return {}; }, {"BEATS"}}},
      {"music_playNoteForBeats",
       {DO {
          double seconds = beats(c, a[1]);
          double note = qBound(0., a[0].num(), 130.);
          static QHash<QString, ClipP> notes;
          auto key = QString("%1/%2/%3").arg(c.t.instrument).arg(note).arg(seconds);
          if (seconds > 0) {
            if (notes.size() > 256)
              notes.clear();
            if (!notes.contains(key))
              notes[key] = synthNote(c.t.instrument, note, seconds);
            c.vm.applyAudio(c.t);
            c.vm.mixer.play(notes[key], &c.t);
          }
          waitFor(c, seconds);
          return {};
        },
        {"NOTE", "BEATS"}}},
      {"music_setInstrument",
       {DO {
          double n = std::round(a[0].num()) - 1;
          c.t.instrument = int(n - std::floor(n / 21) * 21) + 1;
          return {};
        },
        {"INSTRUMENT"}}},
      {"music_setTempo", {DO { setTempo(c, a[0].num()); return {}; }, {"TEMPO"}}},
      {"music_changeTempo",
       {DO { setTempo(c, c.vm.tempo + a[0].num()); return {}; }, {"TEMPO"}}},
      {"music_getTempo", {DO { (void)a; return c.vm.tempo; }, {}}},
      // ---- speech
      {"text2speech_speakAndWaitBlock",
       {DO { speakText(c, a[0].str()); return {}; }, {"WORDS"}}},
      {"text2speech_setVoiceBlock",
       {DO { c.t.voice = a[0].str().toUpper(); return {}; }, {"VOICE"}}},
      {"text2speech_setLanguageBlock",
       {DO { c.vm.stageTarget().voice = a[0].str().toLower(); return {}; }, {"LANGUAGE"}}},
      // ---- TurboWarp
      {"tw_getLastKeyPressed", {DO { (void)a; return c.vm.lastKey; }, {}}},
      {"tw_getButtonIsDown",
       {DO {
          int n = int(a[0].num());
          return bool(c.vm.mouseButtons & (n == 0 ? 1 : n == 1 ? 4 : 2));
        },
        {"MOUSE_BUTTON"}}}};
  return table;
}

const QHash<QString, PrimDef> &primitives() {
  static const QHash<QString, PrimDef> all = [] {
    auto t = corePrimitives();
    addNativePrimitives(t);
    addTablePrimitives(t);
    return t;
  }();
  return all;
}
