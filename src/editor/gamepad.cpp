#include "editor/editor.h"
#include "base/addons.h"
#include <cmath>

// ---------------------------------------------------------------- playing with a gamepad

static const Korean texts{
    {"Gamepad", "게임패드"},
    {"Connect a gamepad and press one of its buttons.", "게임패드를 연결하고 아무 버튼이나 누르세요."},
    {"Click a field and press the key that the button should press. Click again for a mouse click, or press Escape for nothing.",
     "칸을 누른 뒤 버튼이 대신 누를 키를 누르세요. 한 번 더 누르면 마우스 클릭, Esc를 누르면 비워 둡니다."},
    {"Press a key", "키를 누르세요"},
    {"Mouse click", "마우스 클릭"},
    {"Nothing", "없음"},
    {"Up", "위쪽"},
    {"Down", "아래쪽"},
    {"Left stick", "왼쪽 스틱"},
    {"Right stick", "오른쪽 스틱"},
    {"Arrow keys", "화살표 키"},
    {"Mouse pointer", "마우스 포인터"},
    {"Choose by itself", "자동으로 정하기"},
    {"Change gamepad buttons", "게임패드 버튼 바꾸기"},
    {"Gamepad settings. OctoWarp and TurboWarp read them from this comment.", "게임패드 설정입니다. OctoWarp와 TurboWarp가 이 메모에서 읽습니다."},
};

// Settings travel in a comment of the stage, in the form of TurboWarp's addon.
static const QString magic = " // _gamepad_";
static const std::pair<const char *, const char *> webNames[] = {
    {"ArrowUp", "up arrow"}, {"ArrowDown", "down arrow"}, {"ArrowLeft", "left arrow"}, {"ArrowRight", "right arrow"}, {" ", "space"},
    {"Enter", "enter"},      {"Shift", "shift"},          {"Control", "control"},      {"CapsLock", "caps lock"},     {"ScrollLock", "scroll lock"},
    {"Insert", "insert"},    {"Home", "home"},            {"End", "end"},              {"PageUp", "page up"},         {"PageDown", "page down"},
    {"Backspace", "backspace"}, {"Delete", "delete"},     {"Tab", "tab"},              {"Escape", "escape"}};
static QString fromWeb(const QString &key) {
  for (auto [web, ours] : webNames)
    if (key == web)
      return ours;
  return key.toLower();
}
static QString toWeb(const QString &key) {
  for (auto [web, ours] : webNames)
    if (key == ours)
      return web;
  return key;
}
static Obj keyMapping(const QString &high, const QString &low = {}) {
  auto value = [](const QString &k) { return k.isEmpty() ? QJsonValue() : QJsonValue(toWeb(k)); };
  return {{"type", "key"}, {"high", value(high)}, {"low", value(low)}, {"deadZone", .5}};
}
static Arr stick(const QString &kind) {
  if (kind == "arrows")
    return {keyMapping("right arrow", "left arrow"), keyMapping("down arrow", "up arrow")};
  if (kind == "wasd")
    return {keyMapping("d", "a"), keyMapping("s", "w")};
  if (kind == "cursor")
    return {Obj{{"type", "virtual_cursor"}, {"high", "+x"}, {"low", "-x"}, {"sensitivity", .6}, {"deadZone", .2}},
            Obj{{"type", "virtual_cursor"}, {"high", "-y"}, {"low", "+y"}, {"sensitivity", .6}, {"deadZone", .2}}};
  return {keyMapping({}), keyMapping({})};
}
// The comment with the settings, and the settings in it.
static QString padComment(const Obj &stage, Obj *found = nullptr) {
  auto all = stage["comments"].toObject();
  for (auto it = all.begin(); it != all.end(); ++it)
    for (auto &line : it->toObject()["text"].toString().split('\n'))
      if (line.endsWith(magic)) {
        auto json = QJsonDocument::fromJson(line.chopped(magic.size()).toUtf8()).object();
        if (!json["buttons"].isArray() || !json["axes"].isArray())
          continue;
        if (found)
          *found = json;
        return it.key();
      }
  return {};
}
// Without settings the buttons press what the project listens to.
static Obj padDefaults(const Project &project) {
  QStringList used;
  for (auto &t : project.targets)
    for (auto v : t["blocks"].toObject()) {
      auto b = v.toObject();
      auto op = b["opcode"].toString();
      if (op != "event_whenkeypressed" && (op != "sensing_keyoptions" || b["parent"].toString().isEmpty()))
        continue;
      auto key = keyNameFromScratch(Value(b["fields"].toObject()["KEY_OPTION"].toArray().at(0).toString()));
      if (!key.isEmpty() && !used.contains(key))
        used << key;
    }
  used.sort();
  auto has = [&](const char *k) { return used.contains(QLatin1String(k)); };
  bool arrows = has("up arrow") || has("down arrow") || has("left arrow") || has("right arrow");
  bool wasd = (has("w") && has("s")) || (has("a") && has("d"));
  QStringList left = used, wanted{"space", "enter", "e", "f", "z", "x", "c"}, menu{"p", "q", "r"};
  if (wasd)
    for (auto k : {"w", "a", "s", "d"})
      left.removeAll(k);
  for (auto &k : used)
    if (k.size() == 1 && !menu.contains(k))
      wanted << k;
  auto take = [&](const QStringList &from) {
    for (auto &k : from)
      if (left.removeAll(k))
        return k;
    return QString();
  };
  // The lowest button jumps, which is what most games use the upper key for.
  QStringList four{has("up arrow") ? "up arrow" : wasd && has("w") ? "w" : take(wanted)};
  while (four.size() < 4)
    four << take(wanted);
  if (four[1].isEmpty())
    four = {four[0], four[0], four[0], four[0]};
  else if (four[2].isEmpty())
    four = {four[0], four[1], four[0], four[1]};
  Arr buttons;
  for (auto &k : four)
    buttons << keyMapping(k);
  for (int i = 0; i < 4; ++i)
    buttons << Obj{{"type", "mousedown"}, {"button", 0}};
  auto start = take(menu), back = take(menu);
  buttons << keyMapping(back) << keyMapping(start) << keyMapping({}) << keyMapping({});
  bool letters = wasd && !arrows;
  for (auto k : letters ? QStringList{"w", "s", "a", "d"} : QStringList{"up arrow", "down arrow", "left arrow", "right arrow"})
    buttons << keyMapping(k);
  auto axes = stick(wasd ? "wasd" : arrows ? "arrows" : "cursor");
  for (auto v : stick("cursor"))
    axes << v;
  return {{"buttons", buttons}, {"axes", axes}};
}
Obj Editor::padSettings() {
  Obj out;
  if (project.targets.isEmpty() || padComment(project.targets[0], &out).isEmpty())
    out = padDefaults(project);
  return out;
}
void Editor::storePad(const Obj &pad) {
  edit(T("Change gamepad buttons"), project.uids[0], [&] {
    auto &t = project.targets[0];
    auto all = t["comments"].toObject();
    auto id = padComment(t);
    if (pad.isEmpty())
      all.remove(id);
    else {
      auto c = id.isEmpty() ? Obj{{"blockId", QJsonValue::Null}, {"x", 50}, {"y", 50}, {"width", 350}, {"height", 150}, {"minimized", true}} : all[id].toObject();
      c["text"] = T("Gamepad settings. OctoWarp and TurboWarp read them from this comment.") + "\n" +
                  QString::fromUtf8(QJsonDocument(pad).toJson(QJsonDocument::Compact)) + magic;
      all[id.isEmpty() ? newId() : id] = c;
    }
    t["comments"] = all;
  });
  padDirty = true;
}
void Editor::playWithPad() {
  const bool was = pad.connected();
  if (addonOn("gamepad") && (!headless || padTest))
    pad.poll();
  if (was != pad.connected())
    refreshPad();
  // Not while typing the keys for its buttons, or in another program.
  const bool usable = addonOn("gamepad") && pad.connected() && (padTest || (isActiveWindow() && !QApplication::activeModalWidget()));
  const double ms = padClock.isValid() ? qMin(100., double(padClock.nsecsElapsed()) / 1e6) : 0;
  padClock.start();
  if (padDirty && usable && padKeys.isEmpty() && !padMouse) {
    padMap = padSettings();
    padDirty = false;
  }
  QSet<QString> keys;
  bool mouse = false;
  double dx = 0, dy = 0;
  auto press = [&](const QString &web) {
    if (!web.isEmpty())
      keys << fromWeb(web);
  };
  if (usable) {
    auto buttons = padMap["buttons"].toArray(), axes = padMap["axes"].toArray();
    for (int i = 0; i < qMin(int(buttons.size()), int(Gamepad::ButtonEnd)); ++i)
      if (pad.buttons[size_t(i)]) {
        auto b = buttons[i].toObject();
        b["type"] == "mousedown" ? void(mouse = true) : press(b["high"].toString());
      }
    for (int i = 0; i < qMin(int(axes.size()), 4); ++i) {
      auto a = axes[i].toObject();
      double v = pad.axes[size_t(i)], still = qBound(.05, a["deadZone"].toDouble(.5), .95), size = std::fabs(v);
      if (size < still)
        continue;
      auto what = a[v > 0 ? "high" : "low"].toString();
      if (a["type"] != "virtual_cursor") {
        press(what);
        continue;
      }
      double far = std::pow((size - still) / (1 - still), 2) * a["sensitivity"].toDouble(.6) * ms;
      if (what.size() == 2)
        (what[1] == 'x' ? dx : dy) += what[0] == '-' ? -far : far;
    }
  }
  for (auto &k : std::as_const(padKeys))
    if (!keys.contains(k))
      vm.key(k, false);
  // Held keys repeat like the ones of a keyboard.
  bool again = padHeld.isValid() && padHeld.elapsed() > 500 && padRepeat.elapsed() > 30;
  for (auto &k : std::as_const(keys))
    if (again || !padKeys.contains(k))
      vm.key(k, true);
  if (again)
    padRepeat.start();
  if (keys != padKeys) {
    padHeld.start();
    padRepeat.start();
    padKeys = keys;
  }
  if (dx || dy || mouse != padMouse) {
    vm.mouse(vm.mouseX + dx, vm.mouseY + dy, mouse, mouse != padMouse ? 1 : 0);
    if (mouse && !padMouse)
      vm.click(vm.mouseX, vm.mouseY);
    padMouse = mouse;
    stage->pointer = true;
    stage->redraw();
  }
}
void Editor::refreshPad() {
  padButton->setVisible(pieceShown("gamepad") && (::arranging() || pad.connected() || !addonFlag("gamepad", "hide")));
}

namespace {
// Shows the key that a button presses, and takes another one.
class KeyField : public QPushButton {
public:
  std::function<void(const Obj &)> chosen;
  KeyField(const Obj &m) {
    setFixedSize(150, 30);
    setAutoDefault(false);
    show(m);
  }
  void show(const Obj &m) {
    waiting = false;
    auto key = fromWeb(m["high"].toString());
    setText(m["type"] == "mousedown" ? T("Mouse click") : key.isEmpty() ? T("Nothing") : T(key));
    setDown(false);
  }

protected:
  void mousePressEvent(QMouseEvent *) override {
    if (waiting)
      return choose({{"type", "mousedown"}, {"button", 0}});
    waiting = true;
    setFocus();
    setText(T("Press a key"));
    setDown(true);
  }
  void mouseReleaseEvent(QMouseEvent *) override {}
  void keyPressEvent(QKeyEvent *e) override {
    if (!waiting)
      return QPushButton::keyPressEvent(e);
    if (e->key() == Qt::Key_Escape)
      choose(keyMapping({}));
    else if (auto k = keyName(e); !k.isEmpty())
      choose(keyMapping(k));
  }
  bool focusNextPrevChild(bool next) override { return !waiting && QPushButton::focusNextPrevChild(next); }
  bool event(QEvent *e) override {
    if (e->type() == QEvent::ShortcutOverride && waiting) {
      e->accept();
      return true;
    }
    return QPushButton::event(e);
  }
  void focusOutEvent(QFocusEvent *e) override {
    if (waiting && chosen)
      chosen({});
    QPushButton::focusOutEvent(e);
  }

private:
  void choose(const Obj &m) {
    show(m);
    if (chosen)
      chosen(m);
  }
  bool waiting = false;
};
} // namespace
void Editor::padDialog() {
  Modal m(this, T("Gamepad"), {560, 0});
  auto who = new QLabel;
  who->setObjectName("section");
  m.body->addWidget(who);
  auto hint = new QLabel(T("Click a field and press the key that the button should press. Click again for a mouse click, or press Escape for nothing."));
  hint->setObjectName("hint");
  hint->setWordWrap(true);
  m.body->addWidget(hint);
  auto now = padSettings();
  const auto before = now;
  auto grid = new QGridLayout;
  grid->setHorizontalSpacing(12);
  m.body->addLayout(grid);
  const std::pair<int, const char *> rows[] = {{Gamepad::A, "A"}, {Gamepad::B, "B"}, {Gamepad::X, "X"}, {Gamepad::Y, "Y"},
      {Gamepad::Up, "Up"}, {Gamepad::Down, "Down"}, {Gamepad::Left, "Left"}, {Gamepad::Right, "Right"},
      {Gamepad::LeftBumper, "LB"}, {Gamepad::RightBumper, "RB"}, {Gamepad::LeftTrigger, "LT"}, {Gamepad::RightTrigger, "RT"},
      {Gamepad::Back, "Back"}, {Gamepad::Start, "Start"}};
  QHash<int, KeyField *> fields;
  QHash<int, QLabel *> labels;
  int n = 0;
  for (auto [button, name] : rows) {
    auto l = labels[button] = new QLabel(QString(name).size() > 2 && button < Gamepad::Up ? QString(name) : T(name));
    auto f = fields[button] = new KeyField(now["buttons"].toArray()[button].toObject());
    f->setAccessibleName(l->text());
    f->chosen = [&, button, f](const Obj &chosen) {
      auto all = now["buttons"].toArray();
      while (all.size() < Gamepad::ButtonEnd)
        all << keyMapping({});
      if (chosen.isEmpty()) { // left without choosing
        f->show(all[button].toObject());
        return;
      }
      all[button] = chosen;
      now["buttons"] = all;
    };
    grid->addWidget(l, n / 2, n % 2 * 2);
    grid->addWidget(f, n / 2, n % 2 * 2 + 1);
    ++n;
  }
  QComboBox *sticks[2];
  for (int i = 0; i < 2; ++i) {
    auto c = sticks[i] = new QComboBox;
    for (auto [name, kind] : {std::pair{"Nothing", ""}, {"Arrow keys", "arrows"}, {"WASD", "wasd"}, {"Mouse pointer", "cursor"}})
      c->addItem(T(name), kind);
    c->setFixedWidth(150);
    grid->addWidget(new QLabel(i ? T("Right stick") : T("Left stick")), n / 2, i * 2);
    grid->addWidget(c, n / 2, i * 2 + 1);
    connect(c, &QComboBox::activated, &m, [&, i, c] {
      auto all = now["axes"].toArray();
      while (all.size() < 4)
        all << keyMapping({});
      auto two = stick(c->currentData().toString());
      all[i * 2] = two[0];
      all[i * 2 + 1] = two[1];
      now["axes"] = all;
    });
  }
  auto fill = [&] {
    for (auto it = fields.begin(); it != fields.end(); ++it)
      it.value()->show(now["buttons"].toArray()[it.key()].toObject());
    for (int i = 0; i < 2; ++i) {
      auto a = now["axes"].toArray()[i * 2].toObject();
      auto high = a["high"].toString();
      sticks[i]->setCurrentIndex(a["type"] == "virtual_cursor" ? 3 : high == "ArrowRight" ? 1 : high == "d" ? 2 : 0);
    }
  };
  fill();
  bool reset = false;
  auto row = new QHBoxLayout;
  m.body->addSpacing(8);
  m.body->addLayout(row);
  auto own = new QPushButton(T("Choose by itself"));
  own->setAutoDefault(false);
  connect(own, &QPushButton::clicked, &m, [&] {
    now = padDefaults(project);
    reset = true;
    fill();
  });
  row->addWidget(own);
  row->addStretch();
  auto done = new QPushButton(T("Done"));
  done->setObjectName("primary");
  done->setAutoDefault(false);
  connect(done, &QPushButton::clicked, &m, &QDialog::accept);
  row->addWidget(done);
  // Pressed buttons light up, to find out which is which.
  QTimer watch;
  auto look = [&] {
    who->setText(pad.connected() ? pad.name() : T("Connect a gamepad and press one of its buttons."));
    for (auto it = labels.begin(); it != labels.end(); ++it)
      it.value()->setStyleSheet(pad.buttons[size_t(it.key())] ? "font-weight:bold;color:" + theme().accent.name() + ";" : QString());
  };
  connect(&watch, &QTimer::timeout, &m, look);
  watch.start(50);
  look();
  if (m.exec() != QDialog::Accepted || now == before)
    return;
  storePad(reset && now == padDefaults(project) ? Obj() : now);
}
