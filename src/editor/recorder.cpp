#include "editor/sounds.h"
#include <cmath>

namespace {
struct Meter : QWidget {
  std::vector<float> bars; // 0..1, one for every look at the microphone
  bool live = false;
  Meter() { setFixedHeight(110); }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(theme().border, 1));
    p.setBrush(theme().dark ? QColor("#1e1e1e") : QColor("#fbeefb"));
    p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 8, 8);
    p.setPen(QPen(QColor("#cf63cf"), 3, Qt::SolidLine, Qt::RoundCap));
    int room = (width() - 20) / 5, n = int(bars.size());
    double mid = height() / 2.;
    for (int k = 0; k < room && n; ++k) {
      float peak = 0;
      if (live) { // the newest at the right
        if (int i = n - room + k; i >= 0)
          peak = bars[size_t(i)];
        else
          continue;
      } else
        for (int i = int(qint64(k) * n / room), end = qMax(i + 1, int(qint64(k + 1) * n / room)); i < end && i < n; ++i)
          peak = qMax(peak, bars[size_t(i)]);
      double h = qMax(.5, std::sqrt(double(peak)) * (mid - 10));
      p.drawLine(QPointF(12 + k * 5, mid - h), QPointF(12 + k * 5, mid + h));
    }
  }
};
} // namespace

// Nothing is recorded before the button is pressed, or kept without "Save".
ClipP recordSound(QWidget *parent, Mixer &mixer, const std::function<void(bool)> &quiet) {
  constexpr double longest = 5 * 60;
  Modal m(parent, T("Record a sound"), {440, 0});
  auto meter = new Meter;
  m.body->addWidget(meter);
  auto time = new QLabel;
  time->setAlignment(Qt::AlignCenter);
  m.body->addWidget(time);
  auto big = new QPushButton;
  big->setObjectName("record");
  big->setFixedSize(72, 72);
  big->setIconSize({34, 34});
  big->setCursor(Qt::PointingHandCursor);
  m.body->addWidget(big, 0, Qt::AlignHCenter);
  auto hint = new QLabel;
  hint->setObjectName("hint");
  hint->setAlignment(Qt::AlignCenter);
  hint->setWordWrap(true);
  m.body->addWidget(hint);
  auto trim = new QCheckBox(T("Cut the silence at both ends"));
  trim->setChecked(true);
  m.body->addWidget(trim, 0, Qt::AlignHCenter);
  auto row = new QHBoxLayout;
  m.body->addSpacing(8);
  m.body->addLayout(row);
  auto again = new QPushButton(T("Record again")), cancel = new QPushButton(T("Cancel")), save = new QPushButton(T("Save"));
  cancel->setObjectName("quiet");
  save->setObjectName("primary");
  row->addWidget(again);
  row->addStretch();
  row->addWidget(cancel);
  row->addWidget(save);
  for (auto b : {big, again, cancel, save})
    b->setAutoDefault(false);

  Recorder mic;
  mic.keep = true;
  ClipP whole, result;
  size_t seen = 0;
  int voice = 0;
  QTimer ticker;
  ticker.setInterval(40);
  auto show = [&] {
    bool on = mic.active();
    auto color = on || !whole ? QColor("#e6394a") : theme().accent;
    big->setIcon(icon(on || voice ? "stopsquare" : whole ? "play" : "record", Qt::white));
    big->setStyleSheet(QString("QPushButton{background:%1;border:0;border-radius:36px;}QPushButton:hover{background:%2;}")
                           .arg(color.name(), color.lighter(112).name()));
    big->setToolTip(on || voice ? T("Stop") : whole ? T("Play") : T("Record"));
    big->setAccessibleName(big->toolTip());
    double s = on ? mic.clip->seconds() : result ? result->seconds() : 0;
    time->setText(QString("%1:%2").arg(int(s) / 60).arg(int(s) % 60, 2, 10, QChar('0')));
    again->setVisible(whole && !on);
    trim->setVisible(whole && !on);
    save->setVisible(whole && !on);
    meter->live = on;
    meter->update();
  };
  auto addBars = [&](const Clip &c, size_t &at, size_t step) {
    for (; at + step <= c.data.size(); at += step) {
      float peak = 0;
      for (size_t i = at; i < at + step; ++i)
        peak = qMax(peak, std::fabs(c.data[i]));
      meter->bars.push_back(qMin(1.f, peak));
    }
  };
  auto silence = [&] {
    if (voice)
      mixer.stop(voice);
    voice = 0;
  };
  auto settle = [&] { // what will be saved
    silence();
    result = trim->isChecked() ? withoutSilence(*whole) : whole;
    meter->bars.clear();
    size_t at = 0;
    addBars(*result, at, size_t(result->rate / 25));
  };
  auto start = [&] {
    silence();
    whole = result = nullptr;
    meter->bars.clear();
    seen = 0;
    quiet(true); // the project would be heard in the recording
    if (mic.start()) {
      hint->setText(T("Recording. Press the button to stop."));
      ticker.start();
    } else {
      quiet(false);
      hint->setText(T("No microphone is available."));
    }
    show();
  };
  auto stop = [&] {
    ticker.stop();
    auto made = mic.stop();
    quiet(false);
    if (!made || !made->frames())
      hint->setText(T("Nothing was heard. Is the microphone connected and turned on?"));
    else {
      whole = made;
      settle();
      float peak = 0;
      for (float v : whole->data)
        peak = qMax(peak, std::fabs(v));
      hint->setText(peak < .01f ? T("Nothing was heard. Is the microphone connected and turned on?") : T("Listen to it, then save it or record again."));
    }
    show();
  };
  QObject::connect(&ticker, &QTimer::timeout, &m, [&] {
    if (mic.active()) {
      mic.poll();
      addBars(*mic.clip, seen, 44100 / 25);
      if (mic.clip->seconds() >= longest)
        return stop();
    } else if (!voice || !mixer.playing(voice)) {
      ticker.stop();
      voice = 0;
    }
    show();
  });
  QObject::connect(big, &QPushButton::clicked, &m, [&] {
    if (mic.active())
      return stop();
    if (!whole)
      return start();
    if (voice)
      silence();
    else if ((voice = mixer.play(result, &m)))
      ticker.start();
    show();
  });
  QObject::connect(again, &QPushButton::clicked, &m, start);
  QObject::connect(trim, &QCheckBox::toggled, &m, [&] {
    if (whole)
      settle();
    show();
  });
  QObject::connect(cancel, &QPushButton::clicked, &m, &QDialog::reject);
  QObject::connect(save, &QPushButton::clicked, &m, &QDialog::accept);
  hint->setText(T("Press the button and speak."));
  show();
  big->setFocus();
  bool kept = m.exec() == QDialog::Accepted;
  ticker.stop();
  silence();
  if (mic.active()) {
    mic.stop();
    quiet(false);
  }
  return kept ? result : nullptr;
}

static const Korean texts{
    {"Record", "녹음하기"},
    {"Record a sound", "소리 녹음하기"},
    {"Record again", "다시 녹음"},
    {"recording1", "녹음1"},
    {"Cut the silence at both ends", "앞뒤의 조용한 부분 자르기"},
    {"Press the button and speak.", "버튼을 누르고 말하세요."},
    {"Recording. Press the button to stop.", "녹음 중입니다. 멈추려면 버튼을 누르세요."},
    {"Listen to it, then save it or record again.", "들어 보고, 저장하거나 다시 녹음하세요."},
    {"Nothing was heard. Is the microphone connected and turned on?", "아무 소리도 들리지 않았습니다. 마이크가 연결되어 켜져 있나요?"},
};
