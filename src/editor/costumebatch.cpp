#include "editor/editor.h"
#include "base/addons.h"
#include "costumes/vectortools.h"
#include <cmath>

// ---------------------------------------------------------------- many costumes

namespace {
struct Art {
  QByteArray data;
  QString format;
  QPointF center;
  double resolution = 1;
};
QString sizeText(qint64 n) { return n < 1024 ? QString("%1 B").arg(n) : n < 1048576 ? QString("%1 KB").arg(n / 1024., 0, 'f', 1) : QString("%1 MB").arg(n / 1048576., 0, 'f', 2); }
QPixmap picture(const Art &a, QSize size) {
  QPixmap pm(size);
  pm.fill(theme().dark ? QColor("#262626") : QColor("#f2f2f2"));
  QPainter p(&pm);
  p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  auto fit = [&](QSizeF s) {
    s.scale(size - QSize(16, 16), Qt::KeepAspectRatio);
    return QRectF(QPointF((size.width() - s.width()) / 2, (size.height() - s.height()) / 2), s);
  };
  if (a.format == "svg") {
    auto r = SvgArt::load(a.data);
    if (r.valid && !r.box.isEmpty())
      r.render(p, fit(r.box.size()));
  } else if (auto img = QImage::fromData(a.data); !img.isNull())
    p.drawImage(fit(img.size()), img);
  return pm;
}
} // namespace

// A window with a preview and a choice of costumes, shared by the batch tools.
// change returns false for costumes it leaves alone.
static void batch(QWidget *parent, Project &project, int uid, int selected, const QString &title, bool copies,
                  const std::function<void(QFormLayout *, const std::function<void()> &)> &controls,
                  const std::function<bool(Art &)> &change,
                  const std::function<void(const std::function<void()> &)> &edit) {
  auto load = [&](const Obj &c) {
    Art a;
    a.format = c["dataFormat"].toString();
    a.center = {c["rotationCenterX"].toDouble(), c["rotationCenterY"].toDouble()};
    a.resolution = qMax(1., c["bitmapResolution"].toDouble(1));
    try {
      a.data = project.assets->get(assetKey(c));
    } catch (const QString &) {
    }
    return a;
  };
  Modal m(parent, title, {620, 0});
  auto looks = new QHBoxLayout;
  QLabel *views[2], *notes[2];
  for (int i : {0, 1}) {
    auto col = new QVBoxLayout;
    auto h = new QLabel(i ? T("After") : T("Before"));
    h->setObjectName("head");
    col->addWidget(h);
    views[i] = new QLabel;
    views[i]->setFixedSize(270, 190);
    col->addWidget(views[i]);
    notes[i] = new QLabel;
    notes[i]->setObjectName("hint");
    col->addWidget(notes[i]);
    looks->addLayout(col);
  }
  m.body->addLayout(looks);
  auto form = new QFormLayout;
  m.body->addLayout(form);
  auto list = project.targets[project.indexOf(uid)]["costumes"].toArray();
  auto first = selected >= 0 && selected < list.size() ? load(list[selected].toObject()) : Art{};
  views[0]->setPixmap(picture(first, views[0]->size()));
  notes[0]->setText(sizeText(first.data.size()));
  QTimer later;
  later.setSingleShot(true);
  later.setInterval(120);
  QObject::connect(&later, &QTimer::timeout, &m, [&] {
    auto a = first;
    change(a);
    views[1]->setPixmap(picture(a, views[1]->size()));
    notes[1]->setText(sizeText(a.data.size()));
  });
  controls(form, [&] { later.start(); });
  auto scope = new QComboBox;
  scope->addItems({T("This costume"), T("All costumes of this sprite"), T("All costumes in the project")});
  form->addRow(T("Apply to"), scope);
  auto result = new QComboBox;
  result->addItems({T("Replace the costume"), T("Add as a new costume")});
  if (copies) {
    form->addRow(T("Result"), result);
    QObject::connect(scope, &QComboBox::currentIndexChanged, &m, [&](int i) {
      result->setEnabled(i == 0);
      if (i)
        result->setCurrentIndex(0);
    });
  }
  m.buttons(T("Apply"));
  later.start();
  if (m.exec() != QDialog::Accepted)
    return;
  later.stop();
  struct Job {
    int target, index;
    Obj costume;
  };
  QVector<Job> jobs;
  for (int t = 0; t < project.targets.size(); ++t) {
    if (scope->currentIndex() < 2 && project.uids[t] != uid)
      continue;
    auto all = project.targets[t]["costumes"].toArray();
    for (int i = 0; i < all.size(); ++i)
      if (scope->currentIndex() > 0 || i == selected)
        jobs << Job{t, i, all[i].toObject()};
  }
  QProgressDialog wait(T("Working on the costumes..."), T("Cancel"), 0, int(jobs.size()), parent);
  wait.setWindowModality(Qt::WindowModal);
  wait.setMinimumDuration(400);
  qint64 before = 0, after = 0;
  int count = 0;
  QHash<QString, Obj> done; // the same drawing is often used many times
  for (int i = 0; i < jobs.size(); ++i) {
    wait.setValue(i);
    if (wait.wasCanceled())
      return;
    auto &c = jobs[i].costume;
    auto old = load(c), a = old;
    auto key = QString("%1|%2|%3").arg(assetKey(c)).arg(old.center.x()).arg(old.center.y());
    Obj made;
    if (done.contains(key))
      made = done[key];
    else if (!old.data.isEmpty() && change(a) && (a.data != old.data || a.center != old.center)) {
      made = makeCostume(*project.assets, "", a.data, a.format, a.center.x(), a.center.y(), int(a.resolution));
      // Zero and negative centres are valid here.
      made["rotationCenterX"] = a.center.x();
      made["rotationCenterY"] = a.center.y();
      before += old.data.size();
      after += a.data.size();
    }
    done[key] = made;
    if (made.isEmpty()) {
      c = {};
      continue;
    }
    made["name"] = c["name"];
    c = made;
    ++count;
  }
  wait.setValue(int(jobs.size()));
  if (count)
    edit([&] {
      for (auto &j : jobs) {
        if (j.costume.isEmpty())
          continue;
        auto all = project.targets[j.target]["costumes"].toArray();
        if (result->currentIndex() == 1) {
          QStringList names;
          for (auto v : all)
            names << v.toObject()["name"].toString();
          j.costume["name"] = uniqueIn(names, j.costume["name"].toString());
          all.insert(j.index + 1, j.costume);
        } else
          all[j.index] = j.costume;
        project.targets[j.target]["costumes"] = all;
      }
    });
  QMessageBox::information(parent, title, count ? T("%1 costumes changed: %2 before, %3 now.").arg(count).arg(sizeText(before), sizeText(after))
                                                : T("Nothing needed to change."));
}
static QSlider *slider(QFormLayout *f, const QString &label, int from, int to, int value, const std::function<void()> &changed) {
  auto row = new QHBoxLayout;
  auto s = new QSlider(Qt::Horizontal);
  s->setRange(from, to);
  s->setValue(value);
  s->setAccessibleName(label);
  auto n = new QLabel(QString::number(value));
  n->setFixedWidth(38);
  QObject::connect(s, &QSlider::valueChanged, n, [n, changed](int v) {
    n->setText(QString::number(v));
    changed();
  });
  row->addWidget(s);
  row->addWidget(n);
  f->addRow(label, row);
  return s;
}
QVector<PaintEditor::Ghost> Editor::ghosts() {
  QVector<PaintEditor::Ghost> out;
  auto list = target()["costumes"].toArray();
  int at = costumes->selected;
  auto n = [](const char *s, double other) { return addonValue("onion-skinning", s).toDouble(other); };
  bool tint = addonValue("onion-skinning", "mode").toString() == "tint";
  int back = int(n("previous", 1)), ahead = int(n("next", 1));
  // Far ones first, so that near ones are drawn over them.
  for (int d = qMax(back, ahead); d > 0; --d)
    for (int side : {-1, 1}) {
      int i = at + side * d;
      double opacity = (n("opacity", 25) - n("opacityStep", 10) * (d - 1)) / 100;
      if (d > (side < 0 ? back : ahead) || i < 0 || i >= list.size() || at < 0 || opacity <= 0)
        continue;
      auto c = list[i].toObject();
      try {
        auto data = project.assets->get(assetKey(c));
        QPointF center(c["rotationCenterX"].toDouble(), c["rotationCenterY"].toDouble());
        PaintEditor::Ghost g;
        if (c["dataFormat"] == "svg") {
          auto r = SvgArt::load(data);
          auto box = r.box;
          auto size = (box.size() * 2).toSize();
          if (size.isEmpty() || size.width() > 4000 || size.height() > 4000)
            continue;
          g.image = QImage(size, QImage::Format_ARGB32_Premultiplied);
          g.image.fill(Qt::transparent);
          QPainter p(&g.image);
          p.setRenderHint(QPainter::Antialiasing);
          r.render(p, QRectF(QPointF(), QSizeF(size)));
        } else {
          double k = qMax(1., c["bitmapResolution"].toDouble(1));
          auto img = QImage::fromData(data);
          g.image = img.scaled((QSizeF(img.size()) * 2 / k).toSize().expandedTo({1, 1})).convertToFormat(QImage::Format_ARGB32_Premultiplied);
          center /= k;
        }
        g.at = -center;
        g.opacity = opacity;
        g.previous = side < 0;
        if (tint) {
          QPainter p(&g.image);
          p.setCompositionMode(QPainter::CompositionMode_SourceAtop);
          p.fillRect(g.image.rect(), side < 0 ? QColor("#ff3b3b") : QColor("#3b6bff"));
        }
        out << g;
      } catch (const QString &) {
      }
    }
  return out;
}
void Editor::costumeTool(const QString &what) {
  int at = costumes->selected;
  auto run = [&](const QString &title, bool copies, auto controls, const std::function<bool(Art &)> &change) {
    batch(front(), project, current, at, title, copies, controls, change, [&](const std::function<void()> &fn) {
      paintSignature.clear();
      edit(title, current, fn);
    });
  };
  if (what == "optimize") {
    QSlider *decimals = nullptr;
    QCheckBox *strong = nullptr, *hidden = nullptr;
    run(T("Optimize costumes"), true, [&](QFormLayout *f, const std::function<void()> &changed) {
      decimals = slider(f, T("Decimal places"), 0, 4, 2, changed);
      strong = new QCheckBox(T("Remove needless points"));
      strong->setChecked(true);
      hidden = new QCheckBox(T("Remove shapes that are fully covered"));
      f->addRow(strong);
      f->addRow(hidden);
      for (auto b : {strong, hidden})
        connect(b, &QCheckBox::toggled, b, changed);
      auto note = new QLabel(T("A costume that would look different is only tidied or left alone."));
      note->setObjectName("hint");
      f->addRow(note);
    }, [&](Art &a) {
      if (a.format != "svg")
        return false;
      auto next = optimizeSvg(a.data, a.center, decimals->value(), strong->isChecked(), hidden->isChecked());
      bool better = next.size() < a.data.size();
      if (better)
        a.data = next;
      return better;
    });
  } else if (what == "resize") {
    QSpinBox *percent = nullptr;
    QComboBox *anchor = nullptr;
    // The middle of all costumes of the sprite, measured from their centres.
    QRectF all;
    for (auto v : target()["costumes"].toArray()) {
      auto c = v.toObject();
      try {
        auto data = project.assets->get(assetKey(c));
        double k = qMax(1., c["bitmapResolution"].toDouble(1));
        auto size = c["dataFormat"] == "svg" ? svgBox(data, QSvgRenderer(readySvg(data))).size() : QSizeF(QImage::fromData(data).size()) / k;
        all = all.united(QRectF(QPointF(-c["rotationCenterX"].toDouble() / k, -c["rotationCenterY"].toDouble() / k), size));
      } catch (const QString &) {
      }
    }
    run(T("Resize costumes"), false, [&](QFormLayout *f, const std::function<void()> &changed) {
      percent = new QSpinBox;
      percent->setRange(5, 1000);
      percent->setValue(100);
      percent->setSuffix("%");
      percent->setButtonSymbols(QAbstractSpinBox::NoButtons);
      f->addRow(T("Size"), percent);
      anchor = new QComboBox;
      anchor->addItems({T("Rotation center"), T("Middle of all costumes of this sprite")});
      f->addRow(T("Keep in place"), anchor);
      connect(percent, &QSpinBox::valueChanged, percent, changed);
    }, [&](Art &a) {
      double k = percent->value() / 100.;
      if (k == 1)
        return false;
      auto fixed = anchor->currentIndex() ? all.center() : QPointF();
      if (a.format == "svg") {
        auto doc = VecDoc::parse(a.data, a.center);
        if (doc.items.isEmpty())
          return false;
        for (auto &i : doc.items)
          i.transform(QTransform::fromTranslate(-fixed.x(), -fixed.y()) * QTransform::fromScale(k, k) * QTransform::fromTranslate(fixed.x(), fixed.y()));
        a.data = doc.write(a.center);
        return true;
      }
      auto img = QImage::fromData(a.data);
      auto size = (QSizeF(img.size()) * k).toSize().expandedTo({1, 1});
      if (img.isNull() || size.width() > 8192 || size.height() > 8192)
        return false;
      a.center = a.center * k - fixed * a.resolution * (1 - k);
      a.data = pngOf(img.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
      a.format = "png";
      return true;
    });
  } else if (what == "recolor") {
    QSlider *hue = nullptr, *sat = nullptr, *light = nullptr;
    run(T("Adjust colors"), true, [&](QFormLayout *f, const std::function<void()> &changed) {
      hue = slider(f, T("Color"), -180, 180, 0, changed);
      sat = slider(f, T("Saturation"), -100, 100, 0, changed);
      light = slider(f, T("Brightness"), -100, 100, 0, changed);
    }, [&](Art &a) {
      int dh = hue->value(), ds = sat->value(), dl = light->value();
      if (!dh && !ds && !dl)
        return false;
      auto fn = [=](QColor c) {
        float h, s, l, o;
        c.getHslF(&h, &s, &l, &o);
        h = h < 0 ? 0 : h + dh / 360.f;
        h -= std::floor(h);
        s = qBound(0.f, ds < 0 ? s * (1 + ds / 100.f) : s + (s > 0 ? (1 - s) * ds / 100.f : 0), 1.f);
        l = qBound(0.f, dl < 0 ? l * (1 + dl / 100.f) : l + (1 - l) * dl / 100.f, 1.f);
        return QColor::fromHslF(qMin(h, .9999f), s, l, o);
      };
      if (a.format == "svg") {
        a.data = recolorSvg(a.data, fn);
        return true;
      }
      auto img = QImage::fromData(a.data).convertToFormat(QImage::Format_ARGB32);
      if (img.isNull())
        return false;
      QHash<QRgb, QRgb> known;
      for (int y = 0; y < img.height(); ++y) {
        auto row = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x)
          if (qAlpha(row[x])) {
            auto it = known.find(row[x]);
            if (it == known.end())
              it = known.insert(row[x], fn(QColor::fromRgba(row[x])).rgba());
            row[x] = *it;
          }
      }
      a.data = pngOf(img);
      a.format = "png";
      return true;
    });
  } else if (what == "font") {
    QStringList used;
    for (auto &t : project.targets)
      for (auto v : t["costumes"].toArray())
        if (auto c = v.toObject(); c["dataFormat"] == "svg")
          try {
            for (auto &n : svgFonts(project.assets->get(assetKey(c))))
              if (!used.contains(n))
                used << n;
          } catch (const QString &) {
          }
    if (used.isEmpty()) {
      QMessageBox::information(this, T("Change font"), T("No costume contains text."));
      return;
    }
    QComboBox *from = nullptr, *to = nullptr;
    run(T("Change font"), false, [&](QFormLayout *f, const std::function<void()> &changed) {
      from = new QComboBox;
      from->addItem(T("Every font"), QString());
      for (auto &n : used)
        from->addItem(n, n);
      to = new QComboBox;
      to->addItems({"Sans Serif", "Serif", "Handwriting", "Marker", "Curly", "Pixel", "Scratch"});
      for (auto v : project.root["customFonts"].toArray())
        to->addItem(v.toObject()["family"].toString());
      f->addRow(T("Replace"), from);
      f->addRow(T("With"), to);
      connect(from, &QComboBox::currentIndexChanged, from, changed);
      connect(to, &QComboBox::currentTextChanged, to, changed);
    }, [&](Art &a) {
      if (a.format != "svg" || to->currentText().trimmed().isEmpty() || svgFonts(a.data).isEmpty())
        return false;
      a.data = refontSvg(a.data, from->currentData().toString(), to->currentText().trimmed());
      return true;
    });
  }
}

static const Korean texts{
    {"Vector tools", "벡터 도구"},
    {"Optimize costumes", "모양 최적화"},
    {"Resize costumes", "모양 크기 조절"},
    {"Adjust colors", "색 조절"},
    {"Change font", "글꼴 바꾸기"},
    {"Line widths", "선 굵기 조절"},
    {"Turn lines into shapes", "선을 도형으로"},
    {"Turn text into shapes", "글자를 도형으로"},
    {"Brush shape", "붓 모양"},
    {"Round brush", "둥근 붓"},
    {"Ribbon", "리본"}, {"Shape brush", "도형 브러시"}, {"Draw an outline: it becomes a clean, filled shape", "윤곽을 그리면 깔끔하게 채워진 도형이 됩니다"},
    {"Circles", "원"},
    {"Squares", "사각형"},
    {"Stars", "별"},
    {"Hearts", "하트"},
    {"Square eraser", "사각 지우개"},
    {"Canvas color", "캔버스 색"},
    {"Same as the theme", "테마에 맞춤"},
    {"White", "흰색"}, {"Light gray", "밝은 회색"}, {"Gray", "회색"}, {"Dark gray", "어두운 회색"}, {"Black", "검은색"},
    {"Checkerboard", "체크무늬"},
    {"Choose a color...", "색 고르기..."},
    {"Drag away from a point to make the line thicker there. The line becomes a shape.", "점에서 바깥으로 끌면 그 부분이 굵어집니다. 선은 도형으로 바뀝니다."},
    {"Before", "전"},
    {"After", "후"},
    {"This costume", "이 모양"},
    {"All costumes of this sprite", "이 스프라이트의 모든 모양"},
    {"All costumes in the project", "프로젝트의 모든 모양"},
    {"Apply to", "적용 대상"},
    {"Apply", "적용"},
    {"Result", "결과"},
    {"Replace the costume", "원래 모양을 바꾸기"},
    {"Add as a new costume", "새 모양으로 추가"},
    {"Working on the costumes...", "모양을 처리하는 중..."},
    {"%1 costumes changed: %2 before, %3 now.", "모양 %1개를 바꿨습니다: %2 → %3"},
    {"Nothing needed to change.", "바꿀 것이 없습니다."},
    {"Decimal places", "소수점 자릿수"},
    {"Remove needless points", "필요 없는 점 지우기"},
    {"Remove shapes that are fully covered", "완전히 가려진 도형 지우기"},
    {"A costume that would look different is only tidied or left alone.", "모양이 달라질 수 있으면 숫자만 정리하거나 그대로 둡니다."},
    {"Rotation center", "회전 중심"},
    {"Middle of all costumes of this sprite", "이 스프라이트 모든 모양의 가운데"},
    {"Keep in place", "기준점"},
    {"No costume contains text.", "글자가 있는 모양이 없습니다."},
    {"Every font", "모든 글꼴"},
    {"Replace", "바꿀 글꼴"},
    {"With", "새 글꼴"},
    {"Select a line first.", "먼저 선을 선택하세요."},
    {"Select text first.", "먼저 글자를 선택하세요."},
};
