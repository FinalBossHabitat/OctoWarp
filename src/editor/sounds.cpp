#include "editor/sounds.h"
#include <cmath>

SoundEditor::SoundEditor(Mixer &m, QWidget *parent) : QWidget(parent), mixer(m) {
  auto outer = new QVBoxLayout(this);
  outer->setContentsMargins(12, 12, 12, 12);
  empty = new QWidget;
  auto none = new QVBoxLayout(empty);
  auto hint = new QLabel(T("This sprite has no sounds yet."));
  hint->setObjectName("hint");
  hint->setAlignment(Qt::AlignCenter);
  none->addStretch();
  none->addWidget(hint);
  auto ways = new QHBoxLayout;
  none->addSpacing(8);
  none->addLayout(ways);
  none->addStretch();
  ways->addStretch();
  auto add = new QPushButton(T("Upload Sound"));
  add->setIcon(icon("upload"));
  connect(add, &QPushButton::clicked, this, &SoundEditor::uploadWanted);
  ways->addWidget(add);
  auto record = new QPushButton(T("Record"));
  record->setIcon(icon("record"));
  connect(record, &QPushButton::clicked, this, &SoundEditor::recordWanted);
  ways->addWidget(record);
  ways->addStretch();
  outer->addWidget(empty, 1);
  content = new QWidget;
  outer->addWidget(content, 1);
  auto l = new QVBoxLayout(content);
  l->setContentsMargins(0, 0, 0, 0);
  l->setSpacing(14);
  tools = new QWidget;
  l->addWidget(tools);
  auto row = new QHBoxLayout(tools);
  row->setContentsMargins(0, 0, 0, 0);
  auto head = new QLabel(T("Sound"));
  head->setObjectName("head");
  head->setProperty("wideOnly", true);
  row->addWidget(head);
  name = new QLineEdit;
  name->setMinimumWidth(60);
  name->setMaximumWidth(140);
  name->setAccessibleName(T("Sound name"));
  row->addWidget(name);
  connect(name, &QLineEdit::editingFinished, this, [this] { emit renamed(name->text()); });
  auto tool = [this](QLayout *to, const QString &icon, const QString &label,
                     std::function<void()> fn) {
    auto b = new QToolButton;
    b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    b->setText(label);
    b->setIconSize({22, 22});
    b->setFocusPolicy(Qt::NoFocus);
    b->setAccessibleName(label);
    if (to != tools->layout())
      b->setMinimumWidth(58);
    connect(b, &QToolButton::clicked, this, fn);
    icons << qMakePair(b, icon);
    to->addWidget(b);
    return b;
  };
  row->addSpacing(8);
  undoButton = tool(row, "undo", T("Undo"), [this] {
    if (undo.isEmpty())
      return;
    redo << clip;
    clip = undo.takeLast();
    emit edited(clip, T("Undo sound edit"));
    refresh();
  });
  redoButton = tool(row, "redo", T("Redo"), [this] {
    if (redo.isEmpty())
      return;
    undo << clip;
    clip = redo.takeLast();
    emit edited(clip, T("Redo sound edit"));
    refresh();
  });
  row->addSpacing(8);
  tool(row, "copy", T("Copy"), [this] { copySelection(); });
  paste = tool(row, "paste", T("Paste"), [this] {
    if (!copied)
      return;
    auto next = std::make_shared<Clip>(*clip);
    auto r = range();
    std::vector<float> in;
    qint64 frames = qint64(copied->frames() * double(clip->rate) / copied->rate);
    for (qint64 i = 0; i < frames; ++i) {
      auto k = qMin(copied->frames() - 1, qint64(i * double(copied->rate) / clip->rate));
      for (int c = 0; c < clip->channels; ++c)
        in.push_back(copied->data[k * copied->channels + qMin(c, copied->channels - 1)]);
    }
    auto &d = next->data;
    if (from == to)
      r.second = r.first = qint64(from * clip->frames());
    d.erase(d.begin() + r.first * clip->channels, d.begin() + r.second * clip->channels);
    d.insert(d.begin() + r.first * clip->channels, in.begin(), in.end());
    push(next, T("Paste sound"));
  });
  tool(row, "addsound", T("As new"), [this] {
    copySelection();
    if (copied)
      emit edited(copied, "new");
  });
  tool(row, "trash", T("Delete"), [this] {
    if (from == to)
      return;
    apply(T("Delete selection"), [](auto &d, int, int) { d.clear(); });
  });
  tool(row, "trim", T("Trim"), [this] {
    if (from == to)
      return;
    auto r = range();
    auto next = std::make_shared<Clip>();
    next->rate = clip->rate;
    next->channels = clip->channels;
    next->data.assign(clip->data.begin() + r.first * clip->channels,
                      clip->data.begin() + r.second * clip->channels);
    from = to = 0;
    push(next, T("Trim sound"));
  });
  row->addStretch();
  wave = new QWidget;
  wave->setMinimumHeight(110);
  wave->setMaximumHeight(210);
  wave->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
  wave->installEventFilter(this);
  wave->setCursor(Qt::IBeamCursor);
  l->addWidget(wave, 1);
  auto lower = new QHBoxLayout;
  lower->setSpacing(14);
  l->addLayout(lower);
  play = new QPushButton;
  play->setFixedSize(56, 56);
  play->setIconSize({26, 26});
  play->setFocusPolicy(Qt::NoFocus);
  play->setCursor(Qt::PointingHandCursor);
  connect(play, &QPushButton::clicked, this, [this] { togglePlay(); });
  lower->addWidget(play, 0, Qt::AlignTop);
  auto effects = new QWidget;
  auto controls = new FlowLayout(effects, 6);
  auto fit = effects->sizePolicy();
  fit.setHeightForWidth(true);
  effects->setSizePolicy(fit);
  lower->addWidget(effects, 1);
  auto gain = [](float g) {
    return [g](std::vector<float> &d, int, int) {
      for (auto &v : d)
        v = qBound(-1.f, v * g, 1.f);
    };
  };
  tool(controls, "louder", T("Louder"), [=, this] { apply(T("Louder"), gain(1.25f)); });
  tool(controls, "softer", T("Softer"), [=, this] { apply(T("Softer"), gain(.75f)); });
  auto speed = [](double f) {
    return [f](std::vector<float> &d, int ch, int) {
      auto n = qint64(d.size()) / ch;
      auto m = qMax<qint64>(1, qint64(double(n) / f));
      std::vector<float> out(size_t(m * ch));
      for (qint64 i = 0; i < m; ++i) {
        double at = double(i) * f;
        auto k = qMin(n - 1, qint64(at)), next = qMin(n - 1, k + 1);
        float t = float(at - double(k));
        for (int c = 0; c < ch; ++c)
          out[size_t(i * ch + c)] = d[size_t(k * ch + c)] * (1 - t) + d[size_t(next * ch + c)] * t;
      }
      d = std::move(out);
    };
  };
  tool(controls, "faster", T("Faster"), [=, this] { apply(T("Faster"), speed(1.25)); });
  tool(controls, "slower", T("Slower"), [=, this] { apply(T("Slower"), speed(.8)); });
  tool(controls, "mute", T("Mute"), [=, this] { apply(T("Mute"), gain(0)); });
  auto fade = [](bool in) {
    return [in](std::vector<float> &d, int ch, int) {
      auto n = d.size() / size_t(ch);
      for (size_t i = 0; i < d.size(); ++i) {
        float f = float(i / size_t(ch)) / float(n);
        d[i] *= in ? f : 1 - f;
      }
    };
  };
  tool(controls, "fadein", T("Fade in"), [=, this] { apply(T("Fade in"), fade(true)); });
  tool(controls, "fadeout", T("Fade out"), [=, this] { apply(T("Fade out"), fade(false)); });
  tool(controls, "reverse", T("Reverse"), [this] {
    apply(T("Reverse"), [](std::vector<float> &d, int ch, int) {
      auto n = d.size() / size_t(ch);
      for (size_t i = 0; i < n / 2; ++i)
        for (size_t c = 0; c < size_t(ch); ++c)
          std::swap(d[i * size_t(ch) + c], d[(n - 1 - i) * size_t(ch) + c]);
    });
  });
  tool(controls, "robot", T("Robot"), [this] {
    apply(T("Robot"), [](std::vector<float> &d, int ch, int rate) {
      for (size_t i = 0; i < d.size(); ++i)
        d[i] = qBound(-1.f, d[i] * float(std::sin(2 * M_PI * 50 * double(i / size_t(ch)) / rate)) * 1.3f, 1.f);
    });
  });
  tool(controls, "echo", T("Echo"), [this] {
    apply(T("Echo"), [](std::vector<float> &d, int ch, int rate) {
      auto step = size_t(rate / 5) * size_t(ch);
      d.resize(d.size() + step * 3, 0);
      for (size_t i = step; i < d.size(); ++i)
        d[i] = qBound(-1.f, d[i] + d[i - step] * .45f, 1.f);
    });
  });
  static const QHash<QString, QString> pieces = {{"undo", "undo"}, {"redo", "undo"}, {"copy", "clipboard"}, {"paste", "clipboard"}, {"addsound", "new"},
                                                 {"trash", "delete"}, {"trim", "trim"}, {"louder", "volume"}, {"softer", "volume"},
                                                 {"faster", "speed"}, {"slower", "speed"}, {"mute", "mute"}, {"fadein", "fade"}, {"fadeout", "fade"},
                                                 {"reverse", "reverse"}, {"robot", "effects"}, {"echo", "effects"}};
  for (auto &i : icons)
    makePiece(i.first, "sound-buttons/" + pieces.value(i.second));
  orderLayout(row, "sound-tools");
  orderLayout(controls, "sound-effects");
  if (addonOn("editor-compact"))
    compactTools(effects, true);
  info = new QLabel;
  info->setObjectName("hint");
  l->addWidget(info);
  l->addStretch();
  ticker.setInterval(30);
  connect(&ticker, &QTimer::timeout, this, [this] {
    if (!mixer.playing(voice)) {
      ticker.stop();
      voice = 0;
      restyle();
    }
    wave->update();
  });
  clearSound();
}
void SoundEditor::restyle() {
  for (auto &i : icons)
    i.first->setIcon(icon(i.second, theme().dark ? QColor("#99aacc") : theme().accent));
  play->setIcon(icon(voice ? "stopsquare" : "play", Qt::white));
  play->setStyleSheet(QString("QPushButton{background:%1;border:4px solid %2;border-radius:28px;}QPushButton:hover{background:%3;}")
                          .arg(theme().accent.name(), theme().accent.lighter(theme().dark ? 70 : 165).name(), theme().accent.lighter(108).name()));
  play->setToolTip(voice ? T("Stop") : T("Play"));
  play->setAccessibleName(play->toolTip());
  wave->update();
}
void SoundEditor::setSound(const QString &label, ClipP c) {
  if (voice)
    mixer.stop(voice);
  voice = 0;
  ticker.stop();
  clip = c ? c : std::make_shared<Clip>();
  undo.clear();
  redo.clear();
  from = to = 0;
  name->setText(label);
  content->show();
  empty->hide();
  refresh();
}
void SoundEditor::clearSound() {
  if (voice)
    mixer.stop(voice);
  voice = 0;
  clip = std::make_shared<Clip>();
  content->hide();
  empty->show();
}
void SoundEditor::refresh() {
  undoButton->setEnabled(!undo.isEmpty());
  redoButton->setEnabled(!redo.isEmpty());
  paste->setEnabled(copied != nullptr);
  double s = clip->seconds();
  info->setText(clip->frames() ? QString(T("%1 seconds   ·   %2 Hz %3   ·   drag over the waveform to select a part"))
                                     .arg(s, 0, 'f', 2).arg(clip->rate).arg(clip->channels == 1 ? "mono" : "stereo")
                               : T("This sound could not be decoded."));
  restyle();
}
void SoundEditor::push(ClipP next, const QString &label) {
  undo << clip;
  if (undo.size() > 40)
    undo.removeFirst();
  redo.clear();
  clip = next;
  from = qMin(from, 1.);
  to = qMin(to, 1.);
  emit edited(clip, label);
  refresh();
}
QPair<qint64, qint64> SoundEditor::range() const {
  auto n = clip->frames();
  if (from == to)
    return {0, n};
  return {qint64(qMin(from, to) * n), qint64(qMax(from, to) * n)};
}
void SoundEditor::copySelection() {
  auto r = range();
  auto c = std::make_shared<Clip>();
  c->rate = clip->rate;
  c->channels = clip->channels;
  c->data.assign(clip->data.begin() + r.first * clip->channels, clip->data.begin() + r.second * clip->channels);
  copied = c;
  refresh();
}
void SoundEditor::apply(const QString &label,
                        std::function<void(std::vector<float> &, int, int)> fn, bool) {
  if (!clip->frames())
    return;
  auto r = range();
  std::vector<float> part(clip->data.begin() + r.first * clip->channels,
                          clip->data.begin() + r.second * clip->channels);
  if (part.empty())
    return;
  fn(part, clip->channels, clip->rate);
  auto next = std::make_shared<Clip>();
  next->rate = clip->rate;
  next->channels = clip->channels;
  auto &d = next->data;
  d.assign(clip->data.begin(), clip->data.begin() + r.first * clip->channels);
  auto start = d.size();
  d.insert(d.end(), part.begin(), part.end());
  auto stop = d.size();
  d.insert(d.end(), clip->data.begin() + r.second * clip->channels, clip->data.end());
  if (d.empty())
    return;
  if (from != to) {
    from = double(start) / double(d.size());
    to = double(stop) / double(d.size());
  }
  push(next, label);
}
void SoundEditor::togglePlay() {
  if (voice) {
    mixer.stop(voice);
    voice = 0;
  } else {
    auto r = range();
    auto part = std::make_shared<Clip>();
    part->rate = clip->rate;
    part->channels = clip->channels;
    part->data.assign(clip->data.begin() + r.first * clip->channels, clip->data.begin() + r.second * clip->channels);
    voice = mixer.play(part, this);
    if (voice)
      ticker.start();
  }
  restyle();
}
bool SoundEditor::eventFilter(QObject *o, QEvent *e) {
  if (o != wave)
    return false;
  auto at = [&] {
    return qBound(0., static_cast<QMouseEvent *>(e)->position().x() / qMax(1, wave->width()), 1.);
  };
  if (e->type() == QEvent::MouseButtonPress) {
    anchor = from = to = at();
    wave->update();
  } else if (e->type() == QEvent::MouseMove) {
    from = qMin(anchor, at());
    to = qMax(anchor, at());
    if (to - from < .004)
      from = to = anchor;
    wave->update();
  } else if (e->type() == QEvent::Paint) {
    QPainter p(wave);
    p.setRenderHint(QPainter::Antialiasing);
    QRectF r(wave->rect());
    auto color = QColor("#cf63cf");
    p.setPen(QPen(theme().border, 1));
    p.setBrush(theme().dark ? QColor("#1e1e1e") : QColor("#fbeefb"));
    p.drawRoundedRect(r.adjusted(.5, .5, -.5, -.5), 8, 8);
    auto n = clip->frames();
    double mid = r.height() / 2;
    if (n) {
      QPainterPath top, low;
      int w = qMax(1, int(r.width()));
      top.moveTo(0, mid);
      for (int x = 0; x < w; ++x) {
        auto a = n * x / w, b = qMax(a + 1, n * (x + 1) / w);
        auto step = qMax<qint64>(1, (b - a) / 64);
        float peak = 0;
        for (auto i = a; i < b && i < n; i += step)
          peak = qMax(peak, std::fabs(clip->data[i * clip->channels]));
        top.lineTo(x, mid - qMax(.6, peak * (mid - 8)));
      }
      top.lineTo(w, mid);
      top.closeSubpath();
      p.setPen(Qt::NoPen);
      p.setBrush(color);
      p.drawPath(top);
      p.save();
      p.translate(0, 2 * mid);
      p.scale(1, -1);
      p.drawPath(top);
      p.restore();
    }
    if (from != to) {
      auto c = theme().accent;
      c.setAlpha(60);
      QRectF s(from * r.width(), 0, (to - from) * r.width(), r.height());
      p.fillRect(s, c);
      p.setPen(QPen(theme().accent, 2));
      p.drawLine(s.topLeft(), s.bottomLeft());
      p.drawLine(s.topRight(), s.bottomRight());
    }
    if (voice) {
      double f = mixer.position(voice);
      if (f >= 0) {
        double x = (from != to ? from + f * (to - from) : f) * r.width();
        p.setPen(QPen(theme().text, 2));
        p.drawLine(QPointF(x, 0), QPointF(x, r.height()));
      }
    }
    return true;
  }
  return false;
}

static const Korean texts{
    {"Faster", "빠르게"},
    {"Slower", "느리게"},
    {"Fade in", "점점 크게"},
    {"Fade out", "점점 작게"},
    {"Reverse", "뒤집기"},
    {"Robot", "로봇"},
    {"Echo", "울림"},
};
