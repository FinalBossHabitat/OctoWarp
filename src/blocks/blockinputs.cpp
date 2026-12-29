#include "blocks/workspace.h"
#include "base/addons.h"
#include <cmath>

// ---------------------------------------------------------------- inputs

void Workspace::closeEditor() {
  if (auto f = std::exchange(finishEdit, nullptr))
    f();
  if (editor) {
    auto w = editor.data();
    editor = nullptr;
    w->hide();
    w->deleteLater();
  }
}
void Workspace::editItem(const QString &block, const ViewItem &item, QRectF screen,
                         double scale) {
  if (item.kind == ViewItem::Literal && item.literal == 9) {
    picker->disconnect(this);
    connect(picker, &ColorPicker::picked, this, [this, block, name = item.name](QColor c) {
      setLiteral(block, name, c.name());
    });
    picker->open(item.swatch, mapToGlobal(screen.bottomLeft().toPoint() + QPoint(0, 6)));
  } else if (item.kind == ViewItem::Literal || item.source == "$note")
    editText(block, item, screen, scale);
  else if (item.source == "$keys")
    pickKey(block, item, screen);
  else
    pickMenu(block, item, screen);
}
void Workspace::editText(const QString &block, const ViewItem &item, QRectF screen,
                         double scale) {
  auto e = new QLineEdit(item.text, this);
  editor = e;
  bool numeric = item.literal >= 4 && item.literal <= 8;
  if (numeric || item.source == "$note")
    e->setValidator(new QRegularExpressionValidator(
        QRegularExpression(item.literal == 6 ? "[0-9eExXa-fA-F+.Infity-]*" : "[0-9eExXa-fA-F+.Infity-]*"), e));
  e->setFont(blockFont(16 * scale, 500));
  e->setAlignment(Qt::AlignCenter);
  auto c = categoryOf(blocks.value(block).toObject()["opcode"].toString());
  e->setStyleSheet(QString("QLineEdit{background:white;color:#575e75;border:1px solid %1;"
                           "border-radius:%2px;padding:0;min-height:0;font-size:%3px;font-weight:500;}")
                       .arg(c.tertiary.name()).arg(int(screen.height() / 2)).arg(int(16 * scale + .5)));
  auto fit = [e, screen, scale] {
    double w = qMax(screen.width(), QFontMetricsF(e->font()).horizontalAdvance(e->text()) + 26 * scale);
    e->setGeometry(QRectF(screen.topLeft(), QSizeF(w, screen.height())).toAlignedRect());
  };
  fit();
  connect(e, &QLineEdit::textChanged, this, fit);
  bool isNote = item.source == "$note";
  if (numeric || isNote || (item.kind == ViewItem::Literal && item.literal == 10))
    stepNumbers(e, isNote || item.literal == 5 || item.literal == 6, isNote || item.literal == 6 || item.literal == 7);
  bool field = item.source == "$note";
  finishEdit = [this, e, block, item, field] {
    if (e->text() == item.text)
      return;
    if (field)
      setField(block, item, e->text(), {});
    else
      setLiteral(block, item.name, e->text());
  };
  connect(e, &QLineEdit::editingFinished, this, [this, e] {
    if (editor == e)
      closeEditor();
  });
  e->show();
  e->setFocus();
  e->selectAll();
  if (item.literal == 8 || field) {
    // Quick picks sit under the field: a dial for angles, keys for notes.
    auto pop = new QWidget(this);
    pop->setObjectName("panel");
    pop->setAttribute(Qt::WA_StyledBackground);
    pop->setStyleSheet("QWidget#panel{background:" + c.primary.name() + ";border-radius:6px;}");
    auto l = new QHBoxLayout(pop);
    l->setContentsMargins(6, 6, 6, 6);
    if (field) {
      l->setSpacing(1);
      static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B", "C"};
      int octave = qBound(0, item.text.toInt() / 12, 10) * 12;
      for (int k = 0; k <= 12; ++k) {
        auto b = new QPushButton(names[k]);
        bool sharp = strlen(names[k]) > 1;
        b->setFixedSize(22, 60);
        b->setFocusPolicy(Qt::NoFocus);
        b->setStyleSheet(QString("QPushButton{background:%1;color:%2;border-radius:3px;padding:0;font-size:10px;}")
                             .arg(sharp ? "#333" : "white", sharp ? "white" : "#575e75"));
        connect(b, &QPushButton::clicked, e, [e, n = octave + k] { e->setText(QString::number(n)); });
        l->addWidget(b);
      }
    } else {
      auto dial = new QDial;
      dial->setRange(-179, 180);
      dial->setWrapping(true);
      dial->setNotchesVisible(true);
      dial->setSingleStep(15);
      dial->setFixedSize(110, 110);
      dial->setFocusPolicy(Qt::NoFocus);
      dial->setValue(int(item.text.toDouble()));
      connect(dial, &QDial::valueChanged, e, [e](int v) { e->setText(QString::number(qRound(v / 15.) * 15)); });
      l->addWidget(dial);
    }
    pop->adjustSize();
    int x = qBound(0, int(screen.center().x()) - pop->width() / 2, width() - pop->width());
    int y = int(screen.bottom()) + 8;
    if (y + pop->height() > height())
      y = int(screen.top()) - 8 - pop->height();
    pop->move(x, y);
    pop->show();
    connect(e, &QObject::destroyed, pop, &QWidget::deleteLater);
  }
}
void Workspace::setLiteral(const QString &block, const QString &name, const QString &value,
                           const QString &id, bool) {
  auto b = blocks.value(block).toObject();
  auto in = b["inputs"].toObject();
  auto a = in.value(name).toArray();
  int slot = a.at(1).isArray() ? 1 : 2;
  auto lit = a.at(slot).toArray();
  if (lit.isEmpty()) {
    auto s = findSpec(b["opcode"].toString());
    auto p = s ? s->part(name) : nullptr;
    lit = Arr{p && p->literal ? p->literal : 10, ""};
    a = Arr{1, lit};
    slot = 1;
  }
  lit[1] = value;
  if (lit.at(0).toInt() == 11) {
    while (lit.size() < 3)
      lit.append("");
    lit[2] = id;
  }
  a[slot] = lit;
  in[name] = a;
  b["inputs"] = in;
  blocks[block] = b;
  commit(T("Edit input"));
}
void Workspace::setField(const QString &block, const ViewItem &item, const QString &value,
                         const QString &id) {
  auto key = item.shadow.isEmpty() ? block : item.shadow;
  auto b = blocks.value(key).toObject();
  auto f = b["fields"].toObject();
  auto name = item.name;
  if (!item.shadow.isEmpty())
    if (auto m = findMenu(b["opcode"].toString()))
      name = m->field;
  f[name] = Arr{value, id.isEmpty() ? QJsonValue() : QJsonValue(id)};
  b["fields"] = f;
  if (b["opcode"] == "control_stop") {
    bool more = value == "other scripts in sprite";
    auto m = b["mutation"].toObject();
    m["tagName"] = "mutation";
    m["children"] = Arr{};
    m["hasnext"] = more ? "true" : "false";
    b["mutation"] = m;
    auto next = b["next"].toString();
    if (!more && !next.isEmpty()) {
      b["next"] = QJsonValue::Null;
      blocks[key] = b;
      auto s = scriptOf(block);
      blocks::placeTop(blocks, next, s ? s->pos + s->find(next)->pos + QPointF(40, 40) : QPointF());
    }
  }
  blocks[key] = b;
  commit(T("Edit field"));
}
// Waits for the key that the block is to use.
class KeyCatcher : public QFrame {
public:
  KeyCatcher(QWidget *parent, const QString &now, const Category &c, std::function<void(QString)> fn)
      : QFrame(parent, Qt::Popup), done(std::move(fn)) {
    setAttribute(Qt::WA_DeleteOnClose);
    setObjectName("keys");
    setStyleSheet(QString("QFrame#keys{background:%1;border:1px solid %2;border-radius:6px;}QLabel{color:white;}"
                          "QPushButton{color:white;border:1px solid rgba(255,255,255,0.5);border-radius:4px;padding:5px 12px;}"
                          "QPushButton:hover{background:%3;}")
                      .arg(c.primary.name(), c.tertiary.name(), c.secondary.name()));
    auto l = new QVBoxLayout(this);
    l->setContentsMargins(16, 12, 16, 12);
    l->setSpacing(8);
    auto big = new QLabel(T("Press a key"));
    big->setStyleSheet("font-size:15px;font-weight:bold;");
    big->setAlignment(Qt::AlignCenter);
    l->addWidget(big);
    auto small = new QLabel(T("Now: %1").arg(menuLabel("$keys", now)));
    small->setAlignment(Qt::AlignCenter);
    l->addWidget(small);
    auto any = new QPushButton(T("Any key"));
    any->setFocusPolicy(Qt::NoFocus);
    connect(any, &QPushButton::clicked, this, [this] { choose("any"); });
    l->addWidget(any);
    setFocusPolicy(Qt::StrongFocus);
  }

protected:
  void keyPressEvent(QKeyEvent *e) override {
    if (auto n = keyName(e); !n.isEmpty() && !e->isAutoRepeat())
      choose(n);
  }
  bool focusNextPrevChild(bool) override { return false; } // Tab is a key as well
  bool event(QEvent *e) override {
    if (e->type() == QEvent::ShortcutOverride) {
      e->accept();
      return true;
    }
    return QFrame::event(e);
  }

private:
  void choose(const QString &name) {
    if (auto fn = std::exchange(done, nullptr)) {
      close();
      fn(name);
    }
  }
  std::function<void(QString)> done;
};
void Workspace::pickKey(const QString &block, const ViewItem &item, QRectF screen) {
  auto c = categoryOf(blocks.value(block).toObject()["opcode"].toString());
  auto now = item.text;
  for (auto &o : options("$keys", {}))
    if (o.first == item.text)
      now = o.second;
  auto k = new KeyCatcher(this, now, c, [this, block, item](const QString &name) { setField(block, item, name, {}); });
  k->adjustSize();
  k->move(mapToGlobal(screen.bottomLeft().toPoint() + QPoint(0, 5)));
  k->show();
  k->setFocus();
}
void Workspace::pickMenu(const QString &block, const ViewItem &item, QRectF screen) {
  auto b = blocks.value(block).toObject();
  int kind = dataKindOf(item.source);
  bool data = kind >= 0 || item.source == "$broadcasts";
  auto list = item.source.startsWith('$') ? options(item.source, b) : splitOptions(item.source);
  QMenu menu(this);
  auto c = categoryOf(b["opcode"].toString());
  menu.setStyleSheet(QString("QMenu{background:%1;color:white;border:1px solid %2;border-radius:4px;"
                             "menu-scrollable:1;}QMenu::item{padding:7px 24px 7px 24px;font-weight:500;"
                             "font-size:13px;}QMenu::item:selected{background:%3;}"
                             "QMenu::separator{background:%2;}")
                         .arg(c.primary.name(), c.tertiary.name(), c.secondary.name()));
  for (auto &o : list) {
    auto a = menu.addAction(QString(data ? o.first : o.first).replace('&', "&&"));
    a->setCheckable(true);
    a->setChecked(o.first == item.text);
    a->setData(QVariantList{data ? o.first : o.second, data ? o.second : QString()});
  }
  auto extra = [&](const QString &label, const QString &action) {
    menu.addAction(label)->setData(action);
  };
  if (addonOn("editor-searchable-dropdowns") && list.size() > 7) {
    auto box = new QWidgetAction(&menu);
    auto field = new QLineEdit;
    field->setPlaceholderText(T("Search"));
    field->setAccessibleName(T("Search"));
    field->setStyleSheet("QLineEdit{background:white;color:#575e75;border-radius:4px;margin:4px 8px;min-height:24px;padding:0 6px;}");
    box->setDefaultWidget(field);
    auto all = menu.actions();
    menu.insertAction(all.first(), box);
    connect(field, &QLineEdit::textChanged, &menu, [all, &menu](const QString &t) {
      QAction *best = nullptr;
      for (auto a : all) {
        a->setVisible(a->text().contains(t.trimmed(), Qt::CaseInsensitive));
        if (!best && a->isVisible())
          best = a;
      }
      menu.setActiveAction(best);
    });
    connect(field, &QLineEdit::returnPressed, &menu, [&menu] {
      if (auto a = menu.activeAction()) {
        a->trigger();
        menu.close();
      }
    });
    connect(&menu, &QMenu::aboutToShow, field, [field] { field->setFocus(); }, Qt::QueuedConnection);
  }
  if (item.source == "$localvars") {
    menu.addSeparator();
    extra(T("Make a Variable"), "new-variable");
  }
  QString currentId;
  if (data) {
    for (auto &o : list)
      if (o.first == item.text)
        currentId = o.second;
    menu.addSeparator();
    if (item.source == "$broadcasts") {
      extra(T("New message"), "new-broadcast");
      if (addonOn("rename-broadcasts"))
        extra(T("Rename message"), "rename-broadcast");
    } else {
      extra(kind == ListData ? T("Rename list") : kind == TableData ? T("Rename table") : T("Rename variable"), "rename-variable");
      extra((kind == ListData ? T("Delete the list \"%1\"") : kind == TableData ? T("Delete the table \"%1\"") : T("Delete the variable \"%1\"")).arg(item.text), "delete-variable");
    }
  }
  // Enter in the search field triggers an action without exec() returning it.
  QAction *chosen = nullptr;
  connect(&menu, &QMenu::triggered, &menu, [&](QAction *t) { chosen = t; });
  auto a = menu.exec(mapToGlobal(screen.bottomLeft().toPoint() + QPoint(0, 5)));
  if (!a)
    a = chosen;
  if (!a || !a->data().isValid())
    return;
  if (a->data().typeId() == QMetaType::QString) {
    auto action = a->data().toString();
    if (action == "new-broadcast") {
      bool ok = false;
      auto name = askText(window(), T("New Message"), T("New message name:"), {}, &ok).trimmed();
      if (!ok || name.isEmpty())
        return;
      auto id = newId();
      for (auto &o : broadcasts)
        if (o.first.compare(name, Qt::CaseInsensitive) == 0) {
          name = o.first;
          id = o.second;
        }
      emit request("add-broadcast", id + "\n" + name);
      if (item.kind == ViewItem::Menu)
        setLiteral(block, item.name, name, id);
      else
        setField(block, item, name, id);
    } else
      emit request(action, currentId);
    return;
  }
  auto v = a->data().toList();
  auto value = v[0].toString(), id = v[1].toString();
  if (item.source == "$broadcasts" && item.kind == ViewItem::Menu)
    setLiteral(block, item.name, value, id);
  else
    setField(block, item, value, id);
}
