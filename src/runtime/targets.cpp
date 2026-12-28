#include "runtime/vm.h"
#include <QtConcurrent>
#include <cmath>

double wrapDirection(double d) {
  if (!std::isfinite(d))
    return 90;
  return d - std::floor((d + 179) / 360) * 360;
}

// ---------------------------------------------------------------- input

void VM::mouse(double x, double y, bool down, int button) {
  mouseX = qBound(-opt.width / 2., x, opt.width / 2.);
  mouseY = qBound(-opt.height / 2., y, opt.height / 2.);
  if (button)
    mouseButtons = down ? mouseButtons | button : mouseButtons & ~button;
}
void VM::click(double x, double y) {
  if (paused)
    return;
  auto t = pick(x, y);
  startHats(!t || t->stage() ? "event_whenstageclicked"
                             : "event_whenthisspriteclicked",
            {}, t ? t : &stageTarget());
}
void VM::key(const QString &name, bool down) {
  if (!down) {
    keys.remove(name);
    return;
  }
  bool fresh = !keys.contains(name);
  keys.insert(name);
  lastKey = name;
  if (paused)
    return;
  startHats("event_whenkeypressed", name, nullptr, false);
  startHats("event_whenkeypressed", "any", nullptr, false);
  if (!fresh)
    return;
  static const QHash<QString, QString> makey = {{"space", "SPACE"},
                                                {"up arrow", "UP"},
                                                {"down arrow", "DOWN"},
                                                {"left arrow", "LEFT"},
                                                {"right arrow", "RIGHT"}};
  auto code = makey.value(name, name.toUpper());
  startHats("makeymakey_whenMakeyKeyPressed", code, nullptr, false);
  static QStringList recent;
  recent << code;
  if (recent.size() > 12)
    recent.removeFirst();
  for (int n = 1; n <= recent.size(); ++n)
    startHats("makeymakey_whenCodePressed",
              QStringList(recent.mid(recent.size() - n)).join(' '), nullptr,
              false);
}
bool VM::keyDown(const QString &name) const {
  return name == "any" ? !keys.isEmpty() : keys.contains(name);
}
QString keyNameFromScratch(const Value &v) {
  if (v.isNum() || (!v.isBlank() && !std::isnan(v.jsNum()) && v.str().size() > 1)) {
    double n = v.num();
    if (n >= 48 && n <= 90)
      return QString(QChar(int(n))).toLower();
    static const QHash<int, QString> codes = {
        {32, "space"},      {37, "left arrow"}, {38, "up arrow"},
        {39, "right arrow"}, {40, "down arrow"}};
    if (auto s = codes.value(int(n)); !s.isEmpty())
      return s;
  }
  auto s = v.str();
  static const QSet<QString> named = {
      "space",     "left arrow", "up arrow", "right arrow", "down arrow",
      "enter",     "any",        "backspace", "delete",     "shift",
      "caps lock", "scroll lock", "control", "escape",      "insert",
      "home",      "end",        "page up",  "page down",   "tab"};
  if (named.contains(s.toLower()))
    return s.toLower();
  if (s == " ")
    return "space";
  return s.left(1).toLower();
}
void VM::answerQuestion(const QString &text) {
  answer = text;
  asking = false;
  question.clear();
}

// ---------------------------------------------------------------- targets

TargetP VM::targetFor(int uid) const {
  for (auto &t : order)
    if (t->original && t->sprite->uid == uid)
      return t;
  return {};
}
Target *VM::findTarget(const QString &name) const {
  for (auto &t : order)
    if (t->original && !t->stage() && t->sprite->name == name)
      return t.get();
  return nullptr;
}
void VM::setDirection(Target &t, double d) {
  if (t.stage() || !std::isfinite(d))
    return;
  t.dir = wrapDirection(d);
  changed(t);
}
void VM::setSize(Target &t, double s) {
  if (t.stage())
    return;
  if (auto c = t.skin(); c && !opt.removeFencing) {
    c->load(*assets);
    double w = qMax(1., c->size.width()), h = qMax(1., c->size.height());
    double low = qMin(1., qMax(5 / w, 5 / h));
    double high = qMin(1.5 * opt.width / w, 1.5 * opt.height / h);
    s = qMax(low, qMin(s / 100, high)) * 100;
  }
  t.size = qMax(0., s);
  changed(t);
}
void VM::setCostumeIndex(Target &t, double index) {
  int n = int(t.sprite->costumes.size());
  if (!n)
    return;
  index = std::isfinite(index) ? std::floor(index + .5) : 0;
  index -= std::floor(index / n) * n;
  if (t.text)
    t.text->shown = false;
  bool same = t.costume == int(index);
  t.costume = int(index);
  if (t.stage() && !same)
    emit backdropChanged();
  changed(t);
}
void VM::setCostume(Target &t, const Value &v, bool backdrop) {
  auto &list = t.sprite->costumes;
  if (v.isNum()) {
    setCostumeIndex(t, v.raw() - 1);
    return;
  }
  auto s = v.str();
  for (int i = 0; i < list.size(); ++i)
    if (list[i]->name == s) {
      setCostumeIndex(t, i);
      return;
    }
  if (s == (backdrop ? "next backdrop" : "next costume"))
    setCostumeIndex(t, t.costume + 1);
  else if (s == (backdrop ? "previous backdrop" : "previous costume"))
    setCostumeIndex(t, t.costume - 1);
  else if (backdrop && s == "random backdrop") {
    int n = int(list.size());
    if (n > 1) {
      int k = QRandomGenerator::global()->bounded(n - 1);
      setCostumeIndex(t, k + (k >= t.costume));
    }
  } else if (double n = v.jsNum(); !std::isnan(n) && !v.isBlank())
    setCostumeIndex(t, n - 1);
}
void VM::moveTo(Target &t, double x, double y, bool force) {
  if (t.stage() || std::isnan(x) || std::isnan(y))
    return;
  double ox = t.x, oy = t.y;
  if (!force && !opt.removeFencing) {
    auto b = bounds(t);
    double w = opt.width / 2., h = opt.height / 2.;
    double inset = std::floor(qMin(b.width(), b.height()) / 2);
    double sx = w - qMin(15., inset), sy = h - qMin(15., inset);
    double left = b.left(), right = b.right(), low = b.top(),
           high = b.bottom();
    if (right + x - ox < -sx)
      x = std::ceil(ox - (sx + right));
    else if (left + x - ox > sx)
      x = std::floor(ox + (sx - left));
    if (high + y - oy < -sy)
      y = std::ceil(oy - (sy + high));
    else if (low + y - oy > sy)
      y = std::floor(oy + (sy - low));
  }
  t.x = x;
  t.y = y;
  if (t.pen.down && !force)
    penLine(t, ox, oy, x, y);
  changed(t);
}
void VM::say(Target &t, const QString &text, bool think) {
  static int serial = 0;
  t.bubble.text = text.left(330);
  t.bubble.think = think;
  t.bubble.serial = ++serial;
  redraw = true;
}
void VM::goLayer(Target *t, int to) {
  auto it = std::find_if(order.begin(), order.end(),
                         [&](auto &o) { return o.get() == t; });
  if (it == order.end() || t->stage())
    return;
  auto p = *it;
  order.erase(it);
  order.insert(order.begin() + qBound(1, to, int(order.size())), p);
  redraw = true;
}
TargetP VM::clone(Target &t) {
  if (t.stage() || ((clones >= 300 && !opt.infiniteClones)))
    return {};
  auto c = std::make_shared<Target>(t);
  c->original = false;
  c->bubble = {};
  c->edges.clear();
  if (c->vfx)
    c->vfx = std::make_shared<Vfx>(*c->vfx);
  if (c->text) {
    // The outline starts over, as in the original extension.
    auto &from = *t.text;
    c->text = std::make_shared<TextLook>(from);
    c->text->anim = TextLook::Still;
    c->text->outline = 0;
    c->text->outlineColor = "#000000";
    ++c->text->serial;
  }
  for (auto &v : c->vars)
    v = std::make_shared<Var>(*v);
  for (auto &l : c->lists)
    l = std::make_shared<List>(*l);
  for (auto &x : c->tables)
    x = std::make_shared<Table>(*x);
  c->born = ++births;
  auto it = std::find_if(order.begin(), order.end(),
                         [&](auto &o) { return o.get() == &t; });
  order.insert(it, c);
  ++clones;
  applyAudio(*c);
  startHats("control_start_as_clone", {}, c.get());
  changed(*c);
  return c;
}
void VM::removeClone(Target *t) {
  if (t->original)
    return;
  for (auto &th : threads)
    if (th->target.get() == t)
      finish(*th);
  mixer.stopOwner(t);
  std::erase_if(order, [&](auto &o) { return o.get() == t; });
  --clones;
  redraw = true;
}
void VM::applyAudio(Target &t) {
  mixer.setOwner(&t, t.volume, t.pitch, t.pan);
}
int VM::playSound(Target &t, const Value &which) {
  auto &list = t.sprite->sounds;
  if (list.isEmpty())
    return 0;
  int index = -1;
  auto s = which.str();
  for (int i = 0; i < list.size() && index < 0; ++i)
    if (list[i].name == s)
      index = i;
  if (index < 0) {
    double n = which.jsNum();
    if (std::isnan(n) || which.isBlank())
      return 0;
    n = std::floor(n) - 1;
    n -= std::floor(n / double(list.size())) * double(list.size());
    index = int(n);
  }
  auto &d = list[index];
  if (!d.loaded) {
    d.loaded = true;
    try {
      // Music takes long enough to decode that the picture would stop.
      if (auto data = assets->get(d.key); data.size() > 300 * 1024)
        d.job = QtConcurrent::run(decodeAudio, data);
      else
        d.clip = decodeAudio(data);
    } catch (const QString &) {
    }
  }
  applyAudio(t);
  if (d.job.isValid()) {
    if (!d.job.isFinished())
      return mixer.play(d.job, &t);
    d.clip = d.job.result();
    d.job = {};
  }
  return mixer.play(d.clip, &t);
}
