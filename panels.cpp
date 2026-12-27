#include "addons.h"
#include "editor.h"
#include <cmath>

// Optional parts of the editor: folders, the variable manager and the addon
// settings themselves.

void eachBlock(Obj &t, const std::function<bool(Obj &)> &fn);

// ---------------------------------------------------------------- renaming

// Menus and fields refer to sprites, costumes and sounds by name.
static void renameUses(Obj &t, const QStringList &sources, const QString &from, const QString &to) {
  eachBlock(t, [&](Obj &b) {
    auto op = b["opcode"].toString();
    QStringList fields;
    if (auto m = findMenu(op); m && sources.contains(m->options))
      fields << m->field;
    if (auto s = findSpec(op))
      for (auto &p : s->parts)
        if (p.kind == Part::Field && sources.contains(p.options))
          fields << p.name;
    bool any = false;
    auto f = b["fields"].toObject();
    for (auto &k : fields)
      if (auto a = f[k].toArray(); a.at(0) == from) {
        a[0] = to;
        f[k] = a;
        any = true;
      }
    if (any)
      b["fields"] = f;
    return any;
  });
}
void Editor::renameSprite(int i, const QString &wanted) {
  if (i < 1 || i >= project.targets.size() || wanted.trimmed().isEmpty() || project.targets[i]["name"] == wanted)
    return;
  edit(T("Rename sprite"), 0, [&] {
    auto old = project.targets[i]["name"].toString();
    project.targets[i]["name"] = QString();
    auto name = project.uniqueName(wanted);
    project.targets[i]["name"] = name;
    for (auto &t : project.targets)
      renameUses(t, {"$goto", "$towards", "$touching", "$clones", "$distance", "$objects"}, old, name);
    for (auto &m : vm.monitors)
      if (m.json["spriteName"] == old)
        m.json["spriteName"] = name;
  });
}
void Editor::renameAsset(const char *key, int i, const QString &wanted) {
  auto all = target()[QLatin1String(key)].toArray();
  auto o = all.at(i).toObject();
  auto old = o["name"].toString();
  if (o.isEmpty() || wanted.trimmed().isEmpty() || wanted == old)
    return;
  bool art = key == QLatin1String("costumes");
  edit(art ? T("Rename costume") : T("Rename sound"), 0, [&] {
    QStringList taken;
    for (int k = 0; k < all.size(); ++k)
      if (k != i)
        taken << all[k].toObject()["name"].toString();
    o["name"] = uniqueIn(taken, wanted);
    all[i] = o;
    target()[QLatin1String(key)] = all;
    auto name = o["name"].toString();
    if (art && onStage())
      for (auto &t : project.targets)
        renameUses(t, {"$backdrops", "$backdropnames"}, old, name);
    else
      renameUses(target(), {art ? "$costumes" : "$sounds"}, old, name);
  });
}
void Editor::folderMenu(QMenu &menu, TileList *list, const QString &name, const std::function<void(QString)> &rename) {
  if (!addonOn("folders"))
    return;
  auto sub = menu.addMenu(T("folder"));
  auto now = name.section("//", 0, -2), base = name.section("//", -1);
  sub->addAction(T("New folder..."), this, [this, base, rename] {
    bool ok = false;
    auto f = askText(this, T("New Folder"), T("Folder name:"), {}, &ok).trimmed();
    if (ok && !f.isEmpty())
      rename(f + "//" + base);
  });
  for (auto &f : list->folderNames())
    if (f != now)
      sub->addAction(f, this, [f, base, rename] { rename(f + "//" + base); });
  if (!now.isEmpty())
    sub->addAction(T("Remove from folder"), this, [base, rename] { rename(base); });
}

// ---------------------------------------------------------------- variables

void Editor::swapScope(const QString &id) {
  if (onStage())
    return;
  for (auto &kind : dataKinds) {
    const char *key = kind.key;
    auto &stageT = project.targets[0];
    bool global = stageT[QLatin1String(key)].toObject().contains(id);
    if (!global && !target()[QLatin1String(key)].toObject().contains(id))
      continue;
    auto name = (global ? stageT : target())[QLatin1String(key)].toObject()[id].toArray().at(0).toString();
    // The name must be free in every place that can see the new variable.
    for (int i = 0; i < project.targets.size(); ++i) {
      auto &t = project.targets[i];
      if (global && i && project.uids[i] != current) {
        bool used = false;
        for (auto v : t["blocks"].toObject())
          used |= v.toObject()["fields"].toObject()[QLatin1String(kind.field)].toArray().at(1) == id;
        if (used) {
          warn(T("Used by another sprite"), T("\"%1\" is used in %2.").arg(name, t["name"].toString()));
          return;
        }
      }
      if (global && project.uids[i] != current)
        continue;
      auto all = t[QLatin1String(key)].toObject();
      for (auto it = all.begin(); it != all.end(); ++it)
        if (it.key() != id && it->toArray().at(0) == name) {
          warn(T("Name already in use"), T("\"%1\" already exists.").arg(name));
          return;
        }
    }
    edit(T("Change scope"), 0, [&] {
      auto &from = global ? project.targets[0] : target(), &to = global ? target() : project.targets[0];
      auto a = from[QLatin1String(key)].toObject(), b = to[QLatin1String(key)].toObject();
      b[id] = a.take(id);
      from[QLatin1String(key)] = a;
      to[QLatin1String(key)] = b;
    });
    for (auto &m : vm.monitors)
      if (m.id() == id)
        m.json["spriteName"] = global ? target()["name"] : QJsonValue();
    vm.redraw = true;
    return;
  }
}
QWidget *Editor::buildVariables() {
  auto page = new QFrame;
  page->setObjectName("panel");
  auto l = new QVBoxLayout(page);
  l->setContentsMargins(12, 12, 12, 12);
  variableFilter = new QLineEdit;
  variableFilter->setPlaceholderText(T("Search variables, lists and tables"));
  variableFilter->setAccessibleName(T("Search variables, lists and tables"));
  l->addWidget(variableFilter);
  variables = new QTreeWidget;
  variables->setColumnCount(2);
  variables->setHeaderLabels({T("Name"), T("Value")});
  variables->setRootIsDecorated(false);
  variables->setUniformRowHeights(true);
  variables->setEditTriggers(QAbstractItemView::NoEditTriggers);
  variables->setStyleSheet("QTreeWidget{background:transparent;border:0;outline:0;font-size:13px;} QTreeWidget::item{height:30px;}"
                           "QTreeWidget::item:selected{background:" + theme().accent.name() + ";color:white;}"
                           "QHeaderView::section{background:" + theme().panelAlt.name() + ";color:" + theme().text.name() +
                           ";border:0;padding:6px;font-weight:bold;} QTreeWidget QLineEdit{border-radius:3px;min-height:24px;padding:0 4px;}");
  variables->header()->setSectionResizeMode(0, QHeaderView::Interactive);
  variables->header()->resizeSection(0, 260);
  l->addWidget(variables, 1);
  connect(variableFilter, &QLineEdit::textChanged, this, [this] { refreshVariables(true); });
  connect(variables, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *i, int column) {
    auto id = i->data(0, Qt::UserRole).toString();
    if (id.isEmpty())
      return;
    if (!column)
      handleRequest("rename-variable", id);
    else if (int kind = i->data(0, Qt::UserRole + 1).toInt(); kind == TableData)
      editTableValue(id);
    else if (kind == ListData)
      editListValue(id);
    else
      variables->editItem(i, 1);
  });
  connect(variables, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *i, int column) {
    auto t = vm.targetFor(i->data(0, Qt::UserRole + 2).toInt());
    if (column != 1 || !t)
      return;
    for (auto &v : t->vars)
      if (v && v->id == i->data(0, Qt::UserRole)) {
        v->value = Value(i->text(1));
        vm.redraw = true;
        markModified();
      }
  });
  variables->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(variables, &QTreeWidget::customContextMenuRequested, this, [this](QPoint p) {
    auto i = variables->itemAt(p);
    auto id = i ? i->data(0, Qt::UserRole).toString() : QString();
    if (id.isEmpty())
      return;
    QMenu m(this);
    m.addAction(T("Rename"), this, [this, id] { handleRequest("rename-variable", id); });
    m.addAction(T("delete"), this, [this, id] { handleRequest("delete-variable", id); });
    m.exec(variables->viewport()->mapToGlobal(p));
  });
  return page;
}
void Editor::refreshVariables(bool rebuild) {
  if (!variables || tab != 3 || project.targets.isEmpty())
    return;
  QSignalBlocker quiet(variables);
  auto show = [](QTreeWidgetItem *i, const QString &text) {
    if (i->text(1) != text)
      i->setText(1, text);
  };
  auto preview = [](const List &list) {
    QStringList few;
    for (size_t k = 0; k < list.items.size() && k < 8; ++k)
      few << list.items[k].str().left(40);
    return "[" + QString::number(list.items.size()) + "]  " + few.join(", ");
  };
  auto section = [&](TargetP t, const QString &name) {
    if (!t)
      return;
    auto wanted = variableFilter->text();
    auto head = new QTreeWidgetItem(variables, {name});
    head->setFlags(Qt::ItemIsEnabled);
    head->setFirstColumnSpanned(true);
    auto bold = head->font(0);
    bold.setBold(true);
    head->setFont(0, bold);
    int from = variables->topLevelItemCount();
    auto add = [&](const QString &id, const QString &n, int kind) {
      if (!n.contains(wanted, Qt::CaseInsensitive))
        return;
      auto i = new QTreeWidgetItem(variables, {"    " + n});
      i->setData(0, Qt::UserRole, id);
      i->setData(0, Qt::UserRole + 1, kind);
      i->setData(0, Qt::UserRole + 2, t->sprite->uid);
      if (kind == VariableData)
        i->setFlags(i->flags() | Qt::ItemIsEditable);
      i->setForeground(0, findCategory(dataKinds[kind].category)->primary);
    };
    std::vector<std::pair<QString, QString>> names;
    for (int kind = 0; kind < 3; ++kind) {
      names.clear();
      auto all = project.targets[project.indexOf(t->sprite->uid)].value(QLatin1String(dataKinds[kind].key)).toObject();
      for (auto it = all.begin(); it != all.end(); ++it)
        names.push_back({it->toArray().at(0).toString(), it.key()});
      std::sort(names.begin(), names.end(), [](auto &a, auto &b) { return a.first.compare(b.first, Qt::CaseInsensitive) < 0; });
      for (auto &[n, id] : names)
        add(id, n, kind);
    }
    if (variables->topLevelItemCount() == from)
      delete head;
  };
  if (rebuild) {
    int at = variables->verticalScrollBar()->value();
    variables->clear();
    if (!onStage())
      section(vm.targetFor(current), T("For this sprite only"));
    section(vm.targetFor(project.uids[0]), T("For all sprites"));
    variables->verticalScrollBar()->setValue(at);
  }
  // Values are only read for the rows on screen.
  for (auto i = variables->itemAt(0, 0); i; i = variables->itemBelow(i)) {
    if (variables->visualItemRect(i).top() > variables->viewport()->height())
      break;
    auto id = i->data(0, Qt::UserRole).toString();
    auto t = id.isEmpty() ? nullptr : vm.targetFor(i->data(0, Qt::UserRole + 2).toInt());
    if (!t || variables->isPersistentEditorOpen(i, 1) || (i->isSelected() && variables->viewport()->findChild<QLineEdit *>()))
      continue;
    int kind = i->data(0, Qt::UserRole + 1).toInt();
    if (kind == TableData) {
      for (auto &x : t->tables)
        if (x->id == id)
          show(i, T("%1 rows, %2 columns").arg(x->rows).arg(x->cols));
    } else if (kind == ListData) {
      for (auto &l : t->lists)
        if (l && l->id == id)
          show(i, preview(*l));
    } else
      for (auto &v : t->vars)
        if (v && v->id == id)
          show(i, v->value.str().left(500));
  }
}
void Editor::editListValue(const QString &id) {
  for (int uid : {current, project.uids[0]})
    if (auto t = vm.targetFor(uid))
      for (auto &l : t->lists)
        if (l && l->id == id) {
          Modal m(this, l->name, {460, 480});
          auto hint = new QLabel(T("One item per line"));
          hint->setObjectName("hint");
          m.body->addWidget(hint);
          auto box = new QPlainTextEdit;
          QStringList lines;
          for (auto &v : l->items)
            lines << v.str();
          box->setPlainText(lines.join('\n'));
          m.body->addWidget(box, 1);
          m.buttons();
          if (m.exec() != QDialog::Accepted || box->toPlainText() == lines.join('\n'))
            return;
          l->items.clear();
          if (!box->toPlainText().isEmpty())
            for (auto &s : box->toPlainText().split('\n'))
              l->items.push_back(Value(s));
          ++l->revision;
          vm.redraw = true;
          markModified();
          refreshVariables(false);
          return;
        }
}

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
                             stage = {"pause", "mute-project", "vol-slider", "clones", "disable-stage-drag-select", "hide-new-variables"},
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
