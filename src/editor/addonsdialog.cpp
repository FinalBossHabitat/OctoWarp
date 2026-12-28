#include "editor/editor.h"
#include "base/addons.h"
#include <cmath>

// ---------------------------------------------------------------- addon settings

namespace {
class Switch : public QCheckBox {
public:
  Switch() {
    setFixedSize(40, 24);
    setCursor(Qt::PointingHandCursor);
  }
  bool hitButton(const QPoint &p) const override { return rect().contains(p); }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(hasFocus() ? QPen(theme().text, 1) : QPen(Qt::NoPen));
    p.setBrush(isChecked() ? theme().accent : theme().scrollbar);
    p.drawRoundedRect(QRectF(1, 2, 38, 20), 10, 10);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawEllipse(QPointF(isChecked() ? 29 : 11, 12), 7.5, 7.5);
  }
};
const char *addonGroup(const QString &id) {
  static const QSet<QString> paint = {"onion-skinning", "paint-snap", "paint-skew", "bitmap-copy", "disable-paste-offset", "vector-tools", "color-picker", "pick-colors-from-stage"},
                             stage = {"pause", "mute-project", "vol-slider", "clones", "fps", "mouse-pos", "disable-stage-drag-select", "hide-new-variables"},
                             files = {"folders", "move-to-top-bottom", "expanded-backpack", "drag-drop", "mp3-sounds", "variable-manager", "block-count"};
  return paint.contains(id) ? "Costume editor" : stage.contains(id) ? "Stage" : files.contains(id) ? "Sprites and files" : "Blocks and scripts";
}
} // namespace
void Editor::addonsDialog() {
  Modal m(this, T("Addons"), {qMin(900, width() - 60), qMin(700, height() - 60)});
  auto parts = new QHBoxLayout;
  parts->setSpacing(18);
  m.body->addLayout(parts, 1);
  auto leftSide = new QVBoxLayout;
  parts->addLayout(leftSide);
  auto search = new QLineEdit;
  search->setPlaceholderText(T("Search"));
  search->setAccessibleName(T("Search"));
  search->setClearButtonEnabled(true);
  search->setFixedWidth(190);
  leftSide->addWidget(search);
  leftSide->addSpacing(6);
  auto groups = new QListWidget;
  groups->setFixedWidth(190);
  groups->setAccessibleName(T("Addons"));
  groups->setStyleSheet(QString("QListWidget::item{padding:9px 10px;border-radius:6px;font-size:13px;}"
                                "QListWidget::item:selected{background:%1;color:white;}").arg(theme().accent.name()));
  for (auto g : {"All", "Turned on", "Blocks and scripts", "Costume editor", "Stage", "Sprites and files"}) {
    auto i = new QListWidgetItem(T(g), groups);
    i->setData(Qt::UserRole, QString(g));
  }
  groups->setCurrentRow(0);
  leftSide->addWidget(groups, 1);
  auto scroll = new QScrollArea;
  scroll->setWidgetResizable(true);
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  parts->addWidget(scroll, 1);
  bool changed = false;
  auto filter = [&] {
    if (!scroll->widget())
      return;
    auto group = groups->currentItem() ? groups->currentItem()->data(Qt::UserRole).toString() : "All";
    auto words = search->text().trimmed();
    for (auto c : scroll->widget()->findChildren<QFrame *>("panel", Qt::FindDirectChildrenOnly)) {
      bool in = group == "All" || (group == "Turned on" ? addonOn(c->property("addon").toString()) : c->property("group") == group);
      c->setVisible((in || !words.isEmpty()) && c->property("words").toString().contains(words, Qt::CaseInsensitive));
    }
  };
  auto fill = [&] {
    auto w = new QWidget;
    w->setObjectName("body");
    auto l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 8, 0);
    l->setSpacing(8);
    for (auto &a : addonList()) {
      QString id = a.id;
      auto card = new QFrame;
      card->setObjectName("panel");
      card->setProperty("words", T(a.name) + " " + T(a.about) + " " + a.name);
      card->setProperty("addon", id);
      card->setProperty("group", QString(addonGroup(id)));
      auto v = new QVBoxLayout(card);
      v->setContentsMargins(14, 10, 14, 12);
      v->setSpacing(4);
      auto top = new QHBoxLayout;
      top->setSpacing(10);
      v->addLayout(top);
      auto label = new QLabel(T(a.name));
      label->setStyleSheet("font-weight:bold;font-size:14px;");
      top->addWidget(label, 1);
      auto gear = new QToolButton;
      gear->setIcon(icon("gear", theme().text, 18));
      gear->setIconSize({18, 18});
      gear->setFixedSize(28, 28);
      gear->setCheckable(true);
      gear->setToolTip(T("Options"));
      gear->setAccessibleName(T("Options"));
      top->addWidget(gear);
      auto box = new Switch;
      box->setAccessibleName(T(a.name));
      box->setChecked(addonOn(id));
      top->addWidget(box);
      auto about = new QLabel(T(a.about));
      about->setObjectName("hint");
      about->setWordWrap(true);
      about->setStyleSheet("font-size:13px;");
      v->addWidget(about);
      auto more = new QWidget;
      auto form = new QFormLayout(more);
      form->setContentsMargins(0, 8, 0, 0);
      form->setHorizontalSpacing(16);
      form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
      for (auto &s : a.settings) {
        QString key = s.key;
        auto now = addonValue(id, key);
        auto set = [&changed, id, key](const QJsonValue &x) {
          setAddonValue(id, key, x);
          changed = true;
        };
        if (*s.choices) {
          auto c = new QComboBox;
          for (auto &pair : QString(s.choices).split('|'))
            c->addItem(T(pair.section('=', 1)), pair.section('=', 0, 0));
          c->setCurrentIndex(qMax(0, c->findData(now.toString())));
          c->setMaximumWidth(220);
          connect(c, &QComboBox::activated, &m, [c, set] { set(c->currentData().toString()); });
          form->addRow(T(s.label), c);
        } else if (now.isDouble()) {
          auto n = new QSpinBox;
          n->setRange(s.least, s.most);
          n->setValue(now.toInt());
          n->setButtonSymbols(QAbstractSpinBox::NoButtons);
          n->setMaximumWidth(90);
          connect(n, &QSpinBox::valueChanged, &m, [set](int x) { set(x); });
          form->addRow(T(s.label), n);
        } else {
          auto c = new QCheckBox(T(s.label));
          c->setChecked(now.toBool());
          connect(c, &QCheckBox::toggled, &m, [set](bool x) { set(x); });
          form->addRow(c);
        }
      }
      more->hide();
      gear->setVisible(!a.settings.isEmpty());
      gear->setEnabled(box->isChecked());
      v->addWidget(more);
      connect(gear, &QToolButton::toggled, more, [gear, more](bool on) {
        more->setVisible(on);
        gear->setIcon(icon("gear", on ? QColor(Qt::white) : theme().text, 18));
      });
      connect(box, &QCheckBox::toggled, &m, [&changed, id, gear](bool on) {
        setAddonOn(id, on);
        gear->setEnabled(on);
        if (!on)
          gear->setChecked(false);
        changed = true;
      });
      l->addWidget(card);
    }
    l->addStretch();
    scroll->setWidget(w);
    filter();
  };
  fill();
  connect(search, &QLineEdit::textChanged, &m, filter);
  connect(groups, &QListWidget::currentRowChanged, &m, [&] {
    search->clear();
    filter();
    scroll->verticalScrollBar()->setValue(0);
  });
  auto row = new QHBoxLayout;
  m.body->addLayout(row);
  auto button = [&](const QString &text, auto fn) {
    auto b = new QPushButton(text);
    b->setAutoDefault(false);
    connect(b, &QPushButton::clicked, &m, fn);
    row->addWidget(b);
    return b;
  };
  button(T("Import"), [&] {
    QFile f(QFileDialog::getOpenFileName(&m, T("Import addon settings"), {}, T("Settings (*.json)")));
    if (f.fileName().isEmpty())
      return;
    if (!f.open(QIODevice::ReadOnly) || !importAddons(QJsonDocument::fromJson(f.readAll()).object())) {
      warn(T("Could not import the settings"), T("This is not an addon settings file."));
      return;
    }
    changed = true;
    fill();
  });
  button(T("Export"), [&] {
    auto path = QFileDialog::getSaveFileName(&m, T("Export addon settings"), "turbowarp-addon-settings.json", T("Settings (*.json)"));
    if (path.isEmpty())
      return;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(addonSettings()).toJson()) < 0 || !f.commit())
      warn(T("Could not export the file"), f.errorString());
  });
  button(T("Reset"), [&] {
    resetAddons();
    changed = true;
    fill();
  });
  row->addStretch();
  button(T("Done"), [&] { m.accept(); })->setObjectName("primary");
  m.exec();
  if (changed)
    applyTheme();
}

static const Korean texts{
    {"All", "전체"},
    {"Turned on", "켜진 것"},
    {"Blocks and scripts", "블록과 스크립트"},
    {"Costume editor", "모양 편집"},
    {"Sprites and files", "스프라이트와 파일"},
    {"Options", "설정"},
};
