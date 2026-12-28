#include "editor/editor.h"
#include "base/addons.h"

// ---------------------------------------------------------------- my blocks

void Editor::blockDialog(const QString &proccode) {
  struct Piece {
    int kind; // 0 label, 1 text or number, 2 boolean
    QString id, text, old;
  };
  QVector<Piece> pieces;
  QString proto;
  ProcInfo info;
  auto all = target()["blocks"].toObject();
  if (proccode.isEmpty())
    pieces << Piece{0, {}, T("block name"), {}};
  else {
    for (auto it = all.begin(); it != all.end(); ++it) {
      auto b = it->toObject();
      if (b["opcode"] == "procedures_prototype" && b["mutation"].toObject()["proccode"] == proccode) {
        proto = it.key();
        info = ProcInfo::from(b["mutation"].toObject());
      }
    }
    if (proto.isEmpty())
      return;
    static const QRegularExpression slot("%[snb]");
    int last = 0, n = 0;
    auto label = [&](const QString &s) {
      if (!s.trimmed().isEmpty())
        pieces << Piece{0, {}, s.trimmed(), {}};
    };
    for (auto it = slot.globalMatch(proccode); it.hasNext(); ++n) {
      auto m = it.next();
      label(proccode.mid(last, m.capturedStart() - last));
      last = int(m.capturedEnd());
      pieces << Piece{m.captured() == "%b" ? 2 : 1, info.ids.value(n), info.names.value(n), info.names.value(n)};
    }
    label(proccode.mid(last));
  }
  Modal m(this, proccode.isEmpty() ? T("Make a Block") : T("Edit Block"), {620, 0});
  auto shell = new QWidget;
  shell->setAttribute(Qt::WA_StyledBackground);
  shell->setObjectName("shape");
  shell->setStyleSheet("QWidget#shape{background:#ff6680;border-radius:8px;} QWidget#shape QLineEdit{background:#ff4d6a;color:white;border:1px solid #ff3355;}");
  auto row = new QHBoxLayout(shell);
  m.body->addWidget(shell);
  int at = int(pieces.size()) - 1; // the piece being edited
  std::function<void()> rebuild = [&] {
    while (auto i = row->takeAt(0)) {
      if (i->widget())
        i->widget()->deleteLater();
      delete i;
    }
    for (int k = 0; k < pieces.size(); ++k) {
      auto cell = new QWidget;
      auto v = new QVBoxLayout(cell);
      v->setContentsMargins(0, 0, 0, 0);
      v->setSpacing(2);
      auto bin = new QToolButton;
      bin->setIcon(icon("trash", Qt::white));
      bin->setToolTip(T("Remove"));
      bin->setAccessibleName(T("Remove"));
      bin->setEnabled(pieces.size() > 1);
      QObject::connect(bin, &QToolButton::clicked, &m, [&, k] {
        pieces.removeAt(k);
        rebuild();
      }, Qt::QueuedConnection);
      auto top = new QHBoxLayout;
      top->setSpacing(0);
      auto shift = [&](const char *glyph, const QString &tip, int to) {
        auto b = new QToolButton;
        b->setText(glyph);
        b->setStyleSheet("color:white;font-weight:bold;");
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        b->setEnabled(to >= 0 && to < pieces.size());
        QObject::connect(b, &QToolButton::clicked, &m, [&, k, to] {
          pieces.move(k, to);
          at = to;
          rebuild();
        }, Qt::QueuedConnection);
        top->addWidget(b);
      };
      bool arrows = addonOn("reorder-custom-inputs");
      top->addStretch();
      if (arrows)
        shift("◀", T("Move left"), k - 1);
      top->addWidget(bin);
      if (arrows)
        shift("▶", T("Move right"), k + 1);
      top->addStretch();
      auto e = new QLineEdit(pieces[k].text);
      e->setAccessibleName(pieces[k].kind ? T("Input name") : T("Label text"));
      if (pieces[k].kind)
        e->setStyleSheet(pieces[k].kind == 2 ? "border-radius:3px;background:white;color:#575e75;" : "background:white;color:#575e75;");
      QObject::connect(e, &QLineEdit::textChanged, &m, [&, k](const QString &s) { pieces[k].text = s; });
      QObject::connect(e, &QLineEdit::cursorPositionChanged, &m, [&, k] { at = k; });
      v->addLayout(top);
      v->addWidget(e);
      row->addWidget(cell);
      if (k == qBound(0, at, int(pieces.size()) - 1)) {
        e->setFocus();
        e->selectAll();
      }
    }
  };
  rebuild();
  auto adds = new QHBoxLayout;
  m.body->addLayout(adds);
  for (auto [kind, label, hint] : {std::tuple{1, "Add an input\nnumber or text", "number or text"},
                                   {2, "Add an input\nboolean", "boolean"}, {0, "Add a label", "label text"}}) {
    auto b = new QPushButton(T(label));
    b->setAutoDefault(false);
    b->setMinimumHeight(64);
    QObject::connect(b, &QPushButton::clicked, &m, [&, kind = kind, hint = T(hint)] {
      at = addonFlag("reorder-custom-inputs", "InsertInputsAfter") ? qBound(0, at + 1, int(pieces.size())) : int(pieces.size());
      pieces.insert(at, Piece{kind, kind ? newId() : QString(), hint, {}});
      rebuild();
    });
    adds->addWidget(b);
  }
  auto warp = new QCheckBox(T("Run without screen refresh"));
  warp->setChecked(info.warp);
  m.body->addWidget(warp);
  m.buttons();
  if (m.exec() != QDialog::Accepted)
    return;
  ProcInfo next;
  next.warp = warp->isChecked();
  QStringList code;
  QHash<QString, QString> renamed;
  for (auto &p : pieces) {
    if (!p.kind) {
      if (!p.text.trimmed().isEmpty())
        code << p.text.trimmed().replace('%', "\\%");
      continue;
    }
    code << (p.kind == 2 ? "%b" : "%s");
    next.ids << p.id;
    next.names << p.text;
    next.defaults << (p.kind == 2 ? "false" : "");
    if (!p.old.isEmpty() && p.old != p.text)
      renamed[p.old] = p.text;
  }
  next.code = code.join(' ');
  if (next.code.isEmpty())
    return;
  if (next.code != proccode)
    for (auto v : all)
      if (v.toObject()["opcode"] == "procedures_prototype" && v.toObject()["mutation"].toObject()["proccode"] == next.code) {
        warn(T("Name already in use"), T("This sprite already has a block with that name."));
        return;
      }
  edit(proccode.isEmpty() ? T("Make block") : T("Edit block"), current, [&] {
    auto b = target()["blocks"].toObject();
    auto prototype = [&](const QString &id, const QString &parent) {
      Obj inputs;
      for (int k = 0; k < next.ids.size(); ++k) {
        auto arg = newId();
        bool flag = next.defaults[k] == "false";
        b[arg] = Obj{{"opcode", flag ? "argument_reporter_boolean" : "argument_reporter_string_number"},
                     {"next", QJsonValue::Null}, {"parent", id}, {"inputs", Obj{}},
                     {"fields", Obj{{"VALUE", Arr{next.names[k], QJsonValue::Null}}}},
                     {"shadow", true}, {"topLevel", false}};
        inputs[next.ids[k]] = Arr{1, arg};
      }
      b[id] = Obj{{"opcode", "procedures_prototype"}, {"next", QJsonValue::Null}, {"parent", parent}, {"inputs", inputs},
                  {"fields", Obj{}}, {"shadow", true}, {"topLevel", false}, {"mutation", next.mutation(true)}};
    };
    if (proto.isEmpty()) {
      auto def = newId(), id = newId();
      double y = 40;
      for (auto it = b.constBegin(); it != b.constEnd(); ++it)
        if (it->toObject()["topLevel"].toBool())
          if (auto s = ScriptView::build(b, it.key()))
            y = qMax(y, s->pos.y() + s->bounds.bottom() + 60);
      b[def] = Obj{{"opcode", "procedures_definition"}, {"next", QJsonValue::Null}, {"parent", QJsonValue::Null},
                   {"inputs", Obj{{"custom_block", Arr{1, id}}}}, {"fields", Obj{}}, {"shadow", false},
                   {"topLevel", true}, {"x", 40}, {"y", y}};
      prototype(id, def);
      proto = id;
    } else {
      auto old = b[proto].toObject();
      for (auto v : old["inputs"].toObject())
        b.remove(v.toArray().at(1).toString());
      auto parent = old["parent"].toString();
      prototype(proto, parent);
      QStringList body;
      blocks::collect(b, parent, body, true);
      for (auto &id : body) {
        auto o = b[id].toObject();
        if (!o["opcode"].toString().startsWith("argument_reporter") || o["shadow"].toBool())
          continue;
        auto f = o["fields"].toObject();
        auto name = f["VALUE"].toArray().at(0).toString();
        if (renamed.contains(name)) {
          f["VALUE"] = Arr{renamed[name], QJsonValue::Null};
          o["fields"] = f;
          b[id] = o;
        }
      }
      QStringList calls;
      for (auto it = b.begin(); it != b.end(); ++it)
        if (it->toObject()["opcode"] == "procedures_call" && it->toObject()["mutation"].toObject()["proccode"] == proccode)
          calls << it.key();
      for (auto &id : calls) {
        auto in = b[id].toObject()["inputs"].toObject();
        for (auto &key : in.keys())
          if (!next.ids.contains(key)) {
            auto child = in[key].toArray().at(1).toString();
            if (!child.isEmpty())
              blocks::remove(b, child, false);
          }
        auto o = b[id].toObject();
        in = o["inputs"].toObject();
        for (auto &key : in.keys())
          if (!next.ids.contains(key))
            in.remove(key);
        for (int k = 0; k < next.ids.size(); ++k)
          if (!in.contains(next.ids[k]) && next.defaults[k] != "false")
            in[next.ids[k]] = Arr{1, Arr{10, ""}};
        o["inputs"] = in;
        o["mutation"] = next.mutation(false);
        b[id] = o;
      }
    }
    target()["blocks"] = b;
  });
  if (proccode.isEmpty())
    workspace->reveal(target()["blocks"].toObject()[proto].toObject()["parent"].toString());
}
void Editor::deleteDefinition(const QString &id) {
  auto all = target()["blocks"].toObject();
  auto proto = all[id].toObject()["inputs"].toObject()["custom_block"].toArray().at(1).toString();
  auto code = all[proto].toObject()["mutation"].toObject()["proccode"];
  QStringList own;
  blocks::collect(all, id, own, true);
  for (auto it = all.begin(); it != all.end(); ++it)
    if (it->toObject()["opcode"] == "procedures_call" && it->toObject()["mutation"].toObject()["proccode"] == code &&
        !own.contains(it.key())) {
      warn(T("Block in use"), T("To delete a block definition, first remove all uses of the block."));
      return;
    }
  edit(T("Delete block"), current, [&] {
    blocks::remove(all, id, true);
    target()["blocks"] = all;
  });
}
