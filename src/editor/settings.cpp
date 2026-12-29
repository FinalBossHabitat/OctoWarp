#include "editor/editor.h"
#include "base/addons.h"
#include <cmath>

// ---------------------------------------------------------------- settings

static const char *configMark = " // _twconfig_";
void Editor::readConfig() {
  vm.opt = RuntimeOptions{.username = vm.opt.username};
  for (auto v : project.targets[0]["comments"].toObject())
    for (auto &line : v.toObject()["text"].toString().split('\n')) {
      if (!line.endsWith(configMark))
        continue;
      auto o = QJsonDocument::fromJson(line.chopped(qsizetype(strlen(configMark))).replace("Infinity", "1e300").toUtf8()).object();
      auto r = o["runtimeOptions"].toObject();
      vm.opt.fps = qBound(0., o["framerate"].toDouble(30), 250.);
      vm.opt.interpolate = o["interpolation"].toBool();
      vm.opt.turbo = o["turbo"].toBool();
      vm.opt.hqPen = o["hq"].toBool();
      vm.opt.width = qBound(64, o["width"].toInt(480), 4096);
      vm.opt.height = qBound(64, o["height"].toInt(360), 4096);
      vm.opt.infiniteClones = r.contains("maxClones") && r["maxClones"].toDouble(1e9) > 300;
      vm.opt.removeLimits = !r["miscLimits"].toBool(true);
      vm.opt.removeFencing = !r["fencing"].toBool(true);
    }
}
void Editor::writeConfig() {
  auto &o = vm.opt;
  Obj r{{"miscLimits", !o.removeLimits}, {"fencing", !o.removeFencing}};
  if (o.infiniteClones)
    r["maxClones"] = 1e9;
  Obj c{{"framerate", o.fps}, {"runtimeOptions", r}, {"interpolation", o.interpolate}, {"turbo", o.turbo},
        {"hq", o.hqPen}, {"width", o.width}, {"height", o.height}};
  auto text = "Configuration for https://turbowarp.org/\nYou can move, resize, and minimize this comment, but don't edit it by hand. "
              "This comment can be deleted to remove the stored settings.\n" +
              QString::fromUtf8(QJsonDocument(c).toJson(QJsonDocument::Compact)) + configMark;
  edit(T("Store settings"), project.uids[0], [&] {
    auto all = project.targets[0]["comments"].toObject();
    QString id = newId();
    Obj note{{"blockId", QJsonValue::Null}, {"x", 50}, {"y", 50}, {"width", 350}, {"height", 170}, {"minimized", false}};
    for (auto it = all.begin(); it != all.end(); ++it)
      if (it->toObject()["text"].toString().contains(configMark)) {
        id = it.key();
        note = it->toObject();
      }
    note["text"] = text;
    all[id] = note;
    project.targets[0]["comments"] = all;
  });
}
void Editor::askAboutWeb(const QString &site) {
  // One question at a time, and never while a block is still running.
  webQuestions << site;
  if (webQuestions.size() > 1)
    return;
  QTimer::singleShot(0, this, [this] {
    while (!webQuestions.isEmpty()) {
      auto site = webQuestions.first();
      Modal m(this, T("Web downloads"), {460, 0});
      auto text = new QLabel;
      text->setWordWrap(true);
      text->setTextFormat(Qt::PlainText);
      text->setText(site.isEmpty() ? T("This project wants to load files from the web. Web downloads are turned off.\n\nIf you turn them on, OctoWarp still asks before it contacts a site. You can turn them off again in Advanced Settings.")
                                   : T("This project wants to download files from this site:"));
      m.body->addWidget(text);
      if (!site.isEmpty()) {
        auto name = new QLabel(site);
        name->setTextFormat(Qt::PlainText);
        name->setObjectName("section");
        name->setWordWrap(true);
        m.body->addWidget(name);
        auto note = new QLabel(T("The site sees your internet address and the file addresses the project asks for. Your answer counts until another project is opened.") +
                               (site.startsWith("https:") ? QString() : "\n\n" + T("The connection is not encrypted.")));
        note->setWordWrap(true);
        note->setObjectName("hint");
        m.body->addWidget(note);
      }
      auto row = new QHBoxLayout;
      row->addStretch();
      auto no = new QPushButton(site.isEmpty() ? T("Not now") : T("Don't allow"));
      auto yes = new QPushButton(site.isEmpty() ? T("Turn on") : T("Allow"));
      no->setObjectName("quiet");
      yes->setObjectName("primary");
      no->setDefault(true);
      connect(no, &QPushButton::clicked, &m, &QDialog::reject);
      connect(yes, &QPushButton::clicked, &m, &QDialog::accept);
      row->addWidget(no);
      row->addWidget(yes);
      m.body->addLayout(row);
      bool allowed = m.exec() == QDialog::Accepted;
      webQuestions.removeOne(site);
      if (!site.isEmpty())
        vm.web.answer(site, allowed);
      else {
        if (allowed && !headless)
          settings.setValue("webDownloads", true);
        vm.web.answerOn(allowed);
      }
    }
  });
}
void Editor::advancedDialog() {
  Modal m(this, T("Advanced Settings"), {520, 0});
  auto section = [&](const QString &s) {
    auto h = new QLabel(s);
    h->setObjectName("section");
    m.body->addWidget(h);
  };
  auto check = [&](const QString &label, bool on, const QString &tip) {
    auto c = new QCheckBox(label);
    c->setChecked(on);
    c->setToolTip(tip);
    m.body->addWidget(c);
    return c;
  };
  auto spin = [](int lo, int hi, int v, const QString &name) {
    auto s = new QSpinBox;
    s->setRange(lo, hi);
    s->setValue(v);
    s->setButtonSymbols(QAbstractSpinBox::NoButtons);
    s->setAccessibleName(name);
    s->setFixedWidth(84);
    return s;
  };
  auto &o = vm.opt;
  section(T("Featured"));
  auto row = new QHBoxLayout;
  m.body->addLayout(row);
  row->addWidget(new QLabel(T("Steps of the project per second")));
  auto fps = spin(1, 250, int(o.fps > 0 ? o.fps : 60), T("Steps of the project per second"));
  fps->setToolTip(T("Most projects run faster with more steps. The number beside the stage only makes them smoother."));
  row->addWidget(fps);
  row->addStretch();
  auto smoothBox = check(T("Interpolation"), o.interpolate, T("Makes movement look smoother without changing project speed."));
  auto hq = check(T("High Quality Pen"), o.hqPen, T("Draws pen lines at the resolution of the screen."));
  auto warp = check(T("Warp Timer"), o.warpTimer, T("Stops long loops in blocks that run without screen refresh from freezing the editor."));
  section(T("Web"));
  auto web = check(T("Web downloads"), vm.web.on, T("Lets projects load files from the web. OctoWarp asks before it contacts a site."));
  section(T("Remove Limits"));
  auto clones = check(T("Infinite Clones"), o.infiniteClones, T("Removes the limit of 300 clones."));
  auto fence = check(T("Remove Fencing"), o.removeFencing, T("Lets sprites move fully off the stage."));
  auto misc = check(T("Remove Miscellaneous Limits"), o.removeLimits, T("Removes limits on sound effects, pen size and list length."));
  section(T("Danger Zone"));
  auto size = new QHBoxLayout;
  m.body->addLayout(size);
  size->addWidget(new QLabel(T("Custom Stage Size")));
  auto w = spin(64, 4096, o.width, T("Stage width")), h = spin(64, 4096, o.height, T("Stage height"));
  size->addWidget(w);
  size->addWidget(new QLabel("×"));
  size->addWidget(h);
  size->addStretch();
  auto shown = new QLabel(stageSizeText() + "\n" + T("This is the size the project works with. How large it appears is set by dragging the bar left of the stage."));
  shown->setObjectName("hint");
  shown->setWordWrap(true);
  shown->setFixedWidth(440);
  shown->setMinimumHeight(shown->heightForWidth(440));
  m.body->addWidget(shown);
  auto real = new QPushButton(T("Show at real size"));
  real->setAutoDefault(false);
  connect(real, &QPushButton::clicked, &m, [this, shown] {
    setStageWidth(vm.opt.width);
    settings.setValue("stageShare", stageShare);
    shown->setText(stageSizeText());
  });
  m.body->addWidget(real, 0, Qt::AlignLeft);
  auto store = check(T("Store settings in project"), false, T("Saves these settings as a comment on the stage, as TurboWarp does."));
  m.buttons(T("Apply"));
  if (m.exec() != QDialog::Accepted)
    return;
  o.fps = fps->value();
  o.interpolate = smoothBox->isChecked();
  o.hqPen = hq->isChecked();
  o.warpTimer = warp->isChecked();
  if (web->isChecked() != vm.web.on) {
    vm.web.answerOn(web->isChecked());
    if (!headless)
      settings.setValue("webDownloads", vm.web.on);
  }
  o.infiniteClones = clones->isChecked();
  o.removeFencing = fence->isChecked();
  o.removeLimits = misc->isChecked();
  if (o.width != w->value() || o.height != h->value()) {
    o.width = w->value();
    o.height = h->value();
    vm.penClear();
    layoutStage();
    paintSignature.clear(); // the page of the costume editor has another size
    refreshAssets();
  }
  startClock();
  if (store->isChecked())
    writeConfig();
  vm.redraw = true;
  refreshButtons();
}

// ---------------------------------------------------------------- preferences

QString Editor::stageSizeText() const {
  return T("%1 × %2 of the project, shown at %3%").arg(vm.opt.width).arg(vm.opt.height).arg(qRound(100. * stage->width() / vm.opt.width));
}
void Editor::applyPreferences() {
  if (headless)
    return;
  setWheelSpeed(settings.value("scrollSpeed", 100).toInt() / 100.);
  vm.finePen = settings.value("finePen", false).toBool();
  vm.smoothImages = settings.value("smoothImages", false).toBool();
  smoothMotion = settings.value("smoothMotion", false).toBool();
  Costume::later = true;
  vm.redraw = true;
}
void Editor::preferencesDialog() {
  Modal m(this, T("Size, scrolling and graphics"), {520, 0});
  auto section = [&](const QString &name) {
    auto l = new QLabel(name);
    l->setObjectName("section");
    m.body->addWidget(l);
  };
  auto hint = [&](const QString &text) {
    auto l = new QLabel(text);
    l->setObjectName("hint");
    l->setWordWrap(true);
    m.body->addWidget(l);
  };
  auto check = [&](const QString &label, const char *key, bool other, const QString &tip) {
    auto c = new QCheckBox(label);
    c->setChecked(settings.value(key, other).toBool());
    c->setToolTip(tip);
    m.body->addWidget(c);
    return c;
  };
  section(T("Size of the interface"));
  auto size = new QComboBox;
  int now = settings.value("interfaceSize", 0).toInt(); // 0 follows the screen
  size->addItem(T("Fits the screen"), 0);
  for (int n : {90, 100, 110, 120, 130, 140, 150, 175, 200})
    size->addItem(QString("%1%").arg(n), n);
  size->setCurrentIndex(qMax(0, size->findData(now)));
  size->setAccessibleName(T("Size of the interface"));
  m.body->addWidget(size);
  hint(T("Blocks, buttons and text all grow. Takes effect when OctoWarp starts again."));
  section(T("Scrolling speed"));
  auto row = new QHBoxLayout;
  m.body->addLayout(row);
  auto speed = new QSlider(Qt::Horizontal);
  speed->setRange(2, 40);
  speed->setValue(settings.value("scrollSpeed", 100).toInt() / 10);
  speed->setAccessibleName(T("Scrolling speed"));
  auto percent = new QLabel;
  percent->setFixedWidth(48);
  auto tell = [=] { percent->setText(QString("%1%").arg(speed->value() * 10)); };
  tell();
  connect(speed, &QSlider::valueChanged, percent, tell);
  row->addWidget(speed);
  row->addWidget(percent);
  section(T("Graphics"));
  auto gpu = check(T("Draw the stage with the graphics card"), "gpu", true, T("Much faster in projects with many or large sprites."));
  auto card = stage->card();
  hint(card.isEmpty() ? T("The processor draws the stage now.") : T("In use: %1").arg(card));
  auto edges = check(T("Smooth edges"), "smoothEdges", true, T("Smooths the edges of rotated pictures. Needs the graphics card."));
  auto pen = check(T("Sharp pen lines in every project"), "finePen", false, T("Draws pen lines at the resolution of the screen."));
  auto images = check(T("Soft pictures when enlarged"), "smoothImages", false, T("Blends the pixels of bitmap costumes instead of showing them as squares."));
  auto motion = check(T("Smoother movement in every project"), "smoothMotion", false, T("Makes movement look smoother without changing project speed."));
  auto best = new QPushButton(T("Best graphics"));
  best->setAutoDefault(false);
  connect(best, &QPushButton::clicked, &m, [=] {
    for (auto c : {gpu, edges, pen, images, motion})
      c->setChecked(true);
  });
  m.body->addWidget(best, 0, Qt::AlignLeft);
  m.buttons(T("Apply"));
  if (m.exec() != QDialog::Accepted)
    return;
  settings.setValue("scrollSpeed", speed->value() * 10);
  bool other = gpu->isChecked() != settings.value("gpu", true).toBool() || edges->isChecked() != settings.value("smoothEdges", true).toBool();
  settings.setValue("gpu", gpu->isChecked());
  settings.setValue("smoothEdges", edges->isChecked());
  settings.setValue("finePen", pen->isChecked());
  settings.setValue("smoothImages", images->isChecked());
  settings.setValue("smoothMotion", motion->isChecked());
  applyPreferences();
  if (other)
    stage->useGpu(gpu->isChecked(), edges->isChecked());
  stage->redraw();
  if (int next = size->currentData().toInt(); next != now) {
    settings.setValue("interfaceSize", next);
    settings.sync();
    if (QMessageBox::question(this, T("Size of the interface"), T("The new size is used after a restart. Restart OctoWarp now?")) == QMessageBox::Yes && discard()) {
      modified = false;
      QStringList args;
      if (!project.path.isEmpty())
        args << project.path;
      QProcess::startDetached(programPath(), args);
      close();
    }
  }
}

// ---------------------------------------------------------------- direction

namespace {
class Dial : public QWidget {
public:
  std::function<double()> get;
  std::function<void(double)> set;
  Dial() { setFixedSize(140, 140); }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPointF c(70, 70);
    p.setPen(QPen(theme().border, 2));
    p.setBrush(theme().panelAlt);
    p.drawEllipse(c, 58, 58);
    for (int i = 0; i < 24; ++i) {
      double a = i * M_PI / 12;
      p.drawLine(c + QPointF(std::cos(a), std::sin(a)) * 50, c + QPointF(std::cos(a), std::sin(a)) * 55);
    }
    double a = (get() - 90) * M_PI / 180;
    auto tip = c + QPointF(std::cos(a), std::sin(a)) * 46;
    p.setPen(QPen(theme().accent, 3));
    p.drawLine(c, tip);
    p.setBrush(theme().accent);
    p.setPen(QPen(Qt::white, 2));
    p.drawEllipse(tip, 9, 9);
  }
  void mouseMoveEvent(QMouseEvent *e) override {
    auto d = e->position() - QPointF(70, 70);
    double a = std::atan2(d.y(), d.x()) * 180 / M_PI + 90;
    if (!(e->modifiers() & Qt::ShiftModifier))
      a = std::round(a / 15) * 15;
    set(a);
    update();
  }
  void mousePressEvent(QMouseEvent *e) override { mouseMoveEvent(e); }
};
} // namespace
// Opens at the stage and stays open, so that the choices can be tried while the project runs.
void Editor::speedPopup() {
  auto f = new QFrame(this, Qt::Popup);
  f->setAttribute(Qt::WA_DeleteOnClose);
  f->setObjectName("panel");
  auto v = new QVBoxLayout(f);
  auto choices = [&](const QString &name, const QString &hint, const QList<double> &values, const QString &zero, QDoubleSpinBox *other, auto now, auto set) {
    auto head = new QLabel(name);
    head->setObjectName("section");
    v->addWidget(head);
    auto row = new QHBoxLayout;
    row->setSpacing(4);
    v->addLayout(row);
    QVector<QPushButton *> all;
    for (double value : values) {
      auto b = new QPushButton(value ? QString::number(value) : zero);
      b->setObjectName("choice");
      b->setCheckable(true);
      b->setFocusPolicy(Qt::NoFocus);
      b->setAccessibleName(name + " " + b->text());
      row->addWidget(b);
      all << b;
    }
    other->setButtonSymbols(QAbstractSpinBox::NoButtons);
    other->setFixedWidth(64);
    other->setKeyboardTracking(false); // not before the number is complete
    other->setAccessibleName(name);
    other->setToolTip(T("Any other number"));
    row->addWidget(other);
    auto mark = [=] {
      for (int i = 0; i < all.size(); ++i)
        all[i]->setChecked(values[i] == now());
      QSignalBlocker quiet(other);
      other->setValue(now());
    };
    for (int i = 0; i < all.size(); ++i)
      connect(all[i], &QPushButton::clicked, f, [=] {
        set(values[i]);
        mark();
      });
    connect(other, &QDoubleSpinBox::valueChanged, f, [=](double value) {
      set(value);
      mark();
    });
    mark();
    auto note = new QLabel(hint);
    note->setObjectName("hint");
    v->addWidget(note);
  };
  auto times = new QDoubleSpinBox;
  times->setRange(.1, 20);
  choices(T("Playback speed"), T("Waits, the timer and sounds change with it."), {.5, 1, 1.5, 2, 4, 8}, {}, times, [this] { return vm.speed(); },
          [this](double value) { setSpeed(value); });
  auto rate = new QDoubleSpinBox;
  rate->setDecimals(0);
  rate->setRange(0, 250);
  rate->setSpecialValueText("-");
  choices(T("Frames per second"), T("Only how smooth it looks. The speed stays the same."), {0, 30, 60, 120, 144}, T("Automatic"), rate, [this] { return double(frames); },
          [this](double value) { setFrames(int(value)); });
  f->adjustSize();
  // Above the button in full screen too, but never outside of the window.
  auto at = speedButton->mapTo(this, QPoint(speedButton->width() - f->width(), speedButton->height() + 4));
  f->move(mapToGlobal(QPoint(qBound(4, at.x(), qMax(4, width() - f->width() - 4)), at.y())));
  f->show();
}
void Editor::directionPopup() {
  auto t = vm.targetFor(current);
  if (!t || t->stage())
    return;
  auto f = new QFrame(this, Qt::Popup);
  f->setAttribute(Qt::WA_DeleteOnClose);
  f->setObjectName("panel");
  auto v = new QVBoxLayout(f);
  auto d = new Dial;
  std::weak_ptr<Target> weak = t;
  d->get = [weak] {
    auto t = weak.lock();
    return t ? t->dir : 90;
  };
  d->set = [this, weak](double a) {
    if (auto t = weak.lock()) {
      vm.setDirection(*t, a);
      vm.redraw = true;
      markModified();
      refreshInfo();
    }
  };
  v->addWidget(d);
  auto row = new QHBoxLayout;
  v->addLayout(row);
  for (auto [ic, tip, mode] : {std::tuple{"redo", "All Around", Target::All}, {"fliph", "Left/Right", Target::LeftRight}, {"trash", "Do not rotate", Target::None}}) {
    auto b = flatButton(mode == Target::None ? "eyeoff" : ic, T(tip), 32);
    b->setCheckable(true);
    b->setAutoExclusive(true);
    b->setChecked(t->rotation == mode);
    connect(b, &QPushButton::clicked, f, [this, weak, mode = mode] {
      if (auto t = weak.lock()) {
        t->rotation = mode;
        vm.redraw = true;
        markModified();
      }
    });
    row->addWidget(b);
  }
  f->adjustSize();
  f->move(dirEdit->mapToGlobal(QPoint(dirEdit->width() - f->width(), dirEdit->height() + 6)));
  f->show();
}

static const Korean texts{
    {"Size, scrolling and graphics...", "화면 크기·스크롤·그래픽..."},
    {"Size, scrolling and graphics", "화면 크기·스크롤·그래픽"},
    {"Size of the interface", "화면 요소 크기"},
    {"Fits the screen", "화면에 맞춤 (자동)"},
    {"Blocks, buttons and text all grow. Takes effect when OctoWarp starts again.", "블록, 버튼, 글자가 함께 커집니다. OctoWarp를 다시 시작하면 적용됩니다."},
    {"Scrolling speed", "스크롤 속도"},
    {"Graphics", "그래픽"},
    {"Draw the stage with the graphics card", "그래픽 카드로 무대 그리기"},
    {"Much faster in projects with many or large sprites.", "스프라이트가 많거나 큰 프로젝트에서 훨씬 빠릅니다."},
    {"The processor draws the stage now.", "지금은 CPU가 무대를 그리고 있습니다."},
    {"In use: %1", "사용 중: %1"},
    {"Smooth edges", "가장자리 부드럽게"},
    {"Smooths the edges of rotated pictures. Needs the graphics card.", "회전한 그림의 가장자리를 부드럽게 합니다. 그래픽 카드가 필요합니다."},
    {"Sharp pen lines in every project", "모든 프로젝트에서 고화질 펜"},
    {"Soft pictures when enlarged", "확대한 비트맵 그림 부드럽게"},
    {"Blends the pixels of bitmap costumes instead of showing them as squares.", "비트맵 모양을 확대할 때 네모난 픽셀 대신 부드럽게 보여줍니다."},
    {"Smoother movement in every project", "모든 프로젝트에서 움직임 부드럽게"},
    {"Best graphics", "가장 좋은 그래픽으로"},
    {"The new size is used after a restart. Restart OctoWarp now?", "새 크기는 다시 시작한 뒤에 적용됩니다. 지금 다시 시작할까요?"},
    {"%1 × %2 of the project, shown at %3%", "프로젝트 무대 %1 × %2, 화면에는 %3%로 표시 중"},
    {"This is the size the project works with. How large it appears is set by dragging the bar left of the stage.", "이 값은 프로젝트가 계산에 쓰는 크기입니다. 화면에 보이는 크기는 무대 왼쪽 막대를 끌어서 바꿉니다."},
    {"Show at real size", "실제 크기로 보기"},
    {"Drag to resize the stage. Double-click to show it at its real size.", "끌어서 무대 크기를 바꿉니다. 두 번 누르면 실제 크기로 보여줍니다."},
    {"Right-click for options", "마우스 오른쪽 버튼으로 설정"},
    {"HD Upload", "고화질로 업로드"},
    {"Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif)", "그림 (*.png *.jpg *.jpeg *.webp *.bmp *.gif)"},
    {"Images (*.svg *.png *.jpg *.jpeg *.webp *.bmp *.gif)", "그림 (*.svg *.png *.jpg *.jpeg *.webp *.bmp *.gif)"},
    {"Fonts (*.ttf *.otf *.woff *.woff2)", "글꼴 (*.ttf *.otf *.woff *.woff2)"},
    {"This font could not be read.", "이 글꼴을 읽을 수 없습니다."},
    {"Fonts in this project", "이 프로젝트의 글꼴"},
    {"These fonts are saved inside the project file and can be used in every costume.", "이 글꼴들은 프로젝트 파일 안에 저장되고 모든 모양에서 함께 쓸 수 있습니다."},
    {"Project permissions", "프로젝트 권한"},
    {"This project asks for the following. Only allow it if you trust the project.", "이 프로젝트가 아래 항목을 요청합니다. 믿을 수 있는 프로젝트일 때만 허용하세요."},
    {"Load files from these sites", "이 사이트에서 파일 가져오기"},
    {"A site sees your internet address and the file addresses the project asks for.", "사이트에는 내 인터넷 주소와 프로젝트가 요청한 파일 주소가 보입니다."},
    {"Run custom extensions", "사용자 지정 확장 기능 실행"},
    {"%1 (from %2)", "%1 (%2에서 내려받음)"},
    {"%1 (inside the project)", "%1 (프로젝트에 들어 있음)"},
    {"Run without sandbox", "샌드박스 없이 실행"},
    {"Extensions that need full access to TurboWarp only partly work here. They cannot see your files either way.", "터보워프 내부 기능을 직접 쓰는 확장은 여기서 일부만 작동합니다. 어느 쪽이든 내 파일은 볼 수 없습니다."},
    {"Allow selected", "허용함"},
    {"The file could not be downloaded.", "파일을 내려받을 수 없습니다."},
    {"Press a key", "원하는 키를 누르세요"},
    {"Now: %1", "지금: %1"},
    {"Any key", "아무 키"},
    {"Red", "빨강"},
    {"Green", "초록"},
    {"Blue", "파랑"},
    {"Hue", "색조"},
    {"Lightness", "명도"},
    {"Opacity", "불투명도"},
    {"No color", "색 없음"},
};
