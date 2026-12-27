#include "editor.h"
#include "addons.h"
#include <QBuffer>
#include <cmath>

// ---------------------------------------------------------------- menus

Workspace::Options Editor::menuOptions(const QString &source, const Obj &block) {
  Workspace::Options out;
  auto label = [](const QString &s) { return qMakePair(T(s), s); };
  auto names = [&](const Obj &t, const char *key) {
    for (auto v : t[QLatin1String(key)].toArray()) {
      auto n = v.toObject()["name"].toString();
      out << qMakePair(n, n);
    }
  };
  auto others = [&] {
    for (int i = 1; i < project.targets.size(); ++i)
      if (project.uids[i] != current) {
        auto n = project.targets[i]["name"].toString();
        out << qMakePair(n, n);
      }
  };
  if (source == "$goto") {
    out = {{T("random position"), "_random_"}, {T("mouse-pointer"), "_mouse_"}};
    others();
  } else if (source == "$towards") {
    out = {{T("mouse-pointer"), "_mouse_"}, {T("random direction"), "_random_"}};
    others();
  } else if (source == "$distance") {
    out = {{T("mouse-pointer"), "_mouse_"}};
    others();
  } else if (source == "$touching") {
    out = {{T("mouse-pointer"), "_mouse_"}, {T("edge"), "_edge_"}};
    others();
  } else if (source == "$clones") {
    if (!onStage())
      out = {{T("myself"), "_myself_"}};
    others();
  } else if (source == "$costumes")
    names(target(), "costumes");
  else if (source == "$backdropnames" || source == "$backdrops") {
    names(project.targets[0], "costumes");
    if (source == "$backdrops")
      for (auto n : {"next backdrop", "previous backdrop", "random backdrop"})
        out << label(n);
  } else if (source == "$sounds")
    names(target(), "sounds");
  else if (source == "$objects") {
    out = {{T("Stage"), "_stage_"}};
    for (int i = 1; i < project.targets.size(); ++i) {
      auto n = project.targets[i]["name"].toString();
      out << qMakePair(n, n);
    }
  } else if (source == "$properties") {
    auto shadow = block["inputs"].toObject()["OBJECT"].toArray().at(1).toString();
    auto name = target()["blocks"].toObject()[shadow].toObject()["fields"].toObject()["OBJECT"].toArray().at(0).toString("_stage_");
    bool stage = name == "_stage_" || name.isEmpty();
    for (auto n : stage ? QStringList{"backdrop #", "backdrop name", "volume"}
                        : QStringList{"x position", "y position", "direction", "costume #", "costume name", "size", "volume"})
      out << label(n);
    for (auto &t : project.targets)
      if (stage ? t["isStage"].toBool() : t["name"] == name)
        for (auto v : t["variables"].toObject()) {
          auto n = v.toArray().at(0).toString();
          out << qMakePair(n, n);
        }
  } else if (source == "$keys") {
    QStringList keys{"space", "up arrow", "down arrow", "right arrow", "left arrow", "any"};
    for (char c = 'a'; c <= 'z'; ++c)
      keys << QString(QLatin1Char(c));
    for (char c = '0'; c <= '9'; ++c)
      keys << QString(QLatin1Char(c));
    keys << "enter" << "backspace" << "delete" << "shift" << "control" << "escape" << "tab";
    for (auto &k : keys)
      out << label(k);
  } else if (source == "$sprites") {
    for (int i = 1; i < project.targets.size(); ++i) {
      auto n = project.targets[i]["name"].toString();
      out << qMakePair(project.uids[i] == current ? T("myself") : n, n);
    }
  } else if (source == "$localvars") {
    // These menus store the variable's id.
    if (!onStage()) {
      auto all = target()["variables"].toObject();
      for (auto it = all.begin(); it != all.end(); ++it)
        out << qMakePair(it->toArray().at(0).toString(), it.key());
    }
    std::sort(out.begin(), out.end());
  } else if (int kind = dataKindOf(source); kind >= 0) {
    for (auto t : onStage() ? QVector<Obj>{target()} : QVector<Obj>{target(), project.targets[0]}) {
      auto all = t.value(QLatin1String(dataKinds[kind].key)).toObject();
      for (auto it = all.begin(); it != all.end(); ++it)
        out << qMakePair(it->toArray().at(0).toString(), it.key());
    }
    std::sort(out.begin(), out.end());
  } else if (source == "$broadcasts") {
    auto all = project.targets[0]["broadcasts"].toObject();
    for (auto it = all.begin(); it != all.end(); ++it)
      out << qMakePair(it->toString(), it.key());
    std::sort(out.begin(), out.end());
  }
  return out;
}
// Visits every block; the callback returns true when it changed one.
void eachBlock(Obj &t, const std::function<bool(Obj &)> &fn) {
  auto all = t["blocks"].toObject();
  bool any = false;
  for (auto it = all.begin(); it != all.end(); ++it) {
    auto b = it->toObject();
    if (fn(b)) {
      *it = b;
      any = true;
    }
  }
  if (any)
    t["blocks"] = all;
}
void Editor::handleRequest(const QString &action, const QString &arg) {
  if (action == "new-variable" || action == "new-list" || action == "new-table")
    newData(action == "new-list" ? ListData : action == "new-table" ? TableData : VariableData);
  else if (action == "new-block")
    blockDialog({});
  else if (action == "edit-block")
    blockDialog(arg);
  else if (action == "swap-variable")
    swapScope(arg);
  else if (action == "rename-variable")
    renameData(arg);
  else if (action == "delete-variable")
    deleteData(arg);
  else if (action == "add-broadcast")
    edit(T("New message"), project.uids[0], [&] {
      auto b = project.targets[0]["broadcasts"].toObject();
      b[arg.section('\n', 0, 0)] = arg.section('\n', 1);
      project.targets[0]["broadcasts"] = b;
    });
  else if (action == "rename-broadcast")
    renameBroadcast(arg);
  else if (action == "goto-definition") {
    auto all = target()["blocks"].toObject();
    for (auto it = all.begin(); it != all.end(); ++it) {
      auto b = it->toObject();
      if (b["opcode"] == "procedures_prototype" && b["mutation"].toObject()["proccode"] == arg)
        workspace->reveal(b["parent"].toString());
    }
  } else if (action == "delete-definition")
    deleteDefinition(arg);
  else if (action == "backpack") {
    if (!backpackOpen)
      packBody->setVisible(backpackOpen = true);
    addToBackpack({{"type", "script"}, {"name", "code"}, {"blocks", QJsonDocument::fromJson(arg.toUtf8()).object()}});
  } else if (action == "run-palette")
    runPalette(QJsonDocument::fromJson(arg.toUtf8()).object());
}
void Editor::runPalette(const Obj &part) {
  auto t = vm.targetFor(current);
  if (!t)
    return;
  vm.flush(project);
  // Compiled scripts keep their own copy of the blocks, so the extra ones can
  // be taken out again straight away.
  auto copy = project;
  auto &o = copy.targets[copy.indexOf(current)];
  auto all = o["blocks"].toObject();
  for (auto it = part.begin(); it != part.end(); ++it)
    all[it.key()] = *it;
  o["blocks"] = all;
  QHash<int, QSet<QString>> keys{{current, {"blocks"}}};
  vm.sync(copy, keys);
  vm.toggleScript(t, blocks::rootOf(part));
  vm.sync(project, keys);
}
void Editor::newData(int kind) {
  bool table = kind == TableData;
  Modal m(this, kind == ListData ? T("New List") : table ? T("New Table") : T("New Variable"), {360, 0});
  m.body->addWidget(new QLabel(kind == ListData ? T("New list name:") : table ? T("New table name:") : T("New variable name:")));
  auto name = new QLineEdit;
  name->setAccessibleName(T("Name"));
  m.body->addWidget(name);
  auto rows = new QSpinBox, cols = new QSpinBox;
  if (table) {
    auto row = new QHBoxLayout;
    for (auto [box, label] : {std::pair{rows, T("Rows")}, {cols, T("Columns")}}) {
      box->setRange(1, 1000);
      box->setValue(3);
      box->setButtonSymbols(QAbstractSpinBox::NoButtons);
      box->setAccessibleName(label);
      row->addWidget(new QLabel(label));
      row->addWidget(box, 1);
    }
    cols->setMaximum(200);
    m.body->addLayout(row);
  } else {
    delete rows;
    delete cols;
  }
  auto all = new QRadioButton(T("For all sprites")), one = new QRadioButton(T("For this sprite only"));
  all->setChecked(true);
  auto row = new QHBoxLayout;
  row->addWidget(all);
  row->addWidget(one);
  if (!onStage())
    m.body->addLayout(row);
  else {
    row->setParent(&m);
    all->setParent(&m);
    one->setParent(&m);
    all->hide();
    one->hide();
  }
  m.buttons();
  name->setFocus();
  if (m.exec() != QDialog::Accepted)
    return;
  auto n = name->text().trimmed();
  if (n.isEmpty())
    return;
  bool global = onStage() || all->isChecked();
  QLatin1String key(dataKinds[kind].key);
  for (int i = 0; i < project.targets.size(); ++i)
    if (global || i == 0 || project.uids[i] == current)
      for (auto v : project.targets[i].value(key).toObject())
        if (v.toArray().at(0) == n) {
          warn(T("Name already in use"), T("\"%1\" already exists.").arg(n));
          return;
        }
  QJsonValue value = 0;
  if (kind == ListData)
    value = Arr{};
  Arr entry{n, value};
  if (table) {
    Table x;
    x.resize(rows->value(), cols->value());
    entry = Arr{n, x.json(), x.cols};
  }
  auto id = newId();
  int uid = global ? project.uids[0] : current;
  edit(kind == ListData ? T("New list") : table ? T("New table") : T("New variable"), uid, [&] {
    auto &t = project.targets[project.indexOf(uid)];
    auto o = t.value(key).toObject();
    o[id] = entry;
    t[key] = o;
  });
  if (!addonOn("hide-new-variables"))
    vm.showMonitor(id, true);
  workspace->update();
}
void Editor::renameData(const QString &id) {
  for (int i = 0; i < project.targets.size(); ++i)
    for (int kind = 0; kind < 3; ++kind) {
      QLatin1String key(dataKinds[kind].key), field(dataKinds[kind].field);
      auto o = project.targets[i].value(key).toObject();
      if (!o.contains(id))
        continue;
      auto old = o[id].toArray().at(0).toString();
      bool ok = false;
      auto n = askText(this, kind == ListData ? T("Rename List") : kind == TableData ? T("Rename Table") : T("Rename Variable"),
                       QString(T("Rename \"%1\" to:")).arg(old), old, &ok).trimmed();
      if (!ok || n.isEmpty() || n == old)
        return;
      // The name must be free wherever this one can be seen.
      for (int k = 0; k < project.targets.size(); ++k)
        if (k == i || !i || !k)
          for (auto v : project.targets[k].value(key).toObject())
            if (v.toArray().at(0) == n) {
              warn(T("Name already in use"), QString(T("\"%1\" already exists.")).arg(n));
              return;
            }
      edit(kind == ListData ? T("Rename list") : kind == TableData ? T("Rename table") : T("Rename variable"), 0, [&] {
        o = project.targets[i].value(key).toObject();
        auto a = o[id].toArray();
        a[0] = n;
        o[id] = a;
        project.targets[i][key] = o;
        for (auto &t : project.targets)
          eachBlock(t, [&](Obj &b) {
            auto f = b["fields"].toObject();
            auto v = f.value(field).toArray();
            if (v.at(1) != id)
              return false;
            v[0] = n;
            f[field] = v;
            b["fields"] = f;
            return true;
          });
      });
      for (auto &m : vm.monitors)
        if (m.id() == id)
          m.json["params"] = Obj{{field, n}};
      return;
    }
}
void Editor::deleteData(const QString &id) {
  auto uses = [&](const Obj &b) {
    // Menus of the clone blocks keep an id where others keep a name.
    for (auto v : b["fields"].toObject())
      if (auto a = v.toArray(); a.at(1) == id || a.at(0) == id)
        return true;
    return false;
  };
  int n = 0;
  for (auto &t : project.targets)
    for (auto v : t["blocks"].toObject())
      n += uses(v.toObject());
  if (n > 1 && QMessageBox::question(this, T("Delete"), QString(T("Delete it and its %1 uses?")).arg(n)) != QMessageBox::Yes)
    return;
  edit(T("Delete variable"), 0, [&] {
    for (auto &t : project.targets) {
      for (auto &kind : dataKinds) {
        QLatin1String key(kind.key);
        auto o = t.value(key).toObject();
        if (o.contains(id)) {
          o.remove(id);
          t[key] = o;
        }
      }
      auto all = t["blocks"].toObject();
      QStringList gone;
      for (auto it = all.begin(); it != all.end(); ++it)
        if (uses(it->toObject()))
          gone << it.key();
      for (auto &b : gone)
        if (all.contains(b))
          blocks::remove(all, b, false);
      if (!gone.isEmpty())
        t["blocks"] = all;
    }
  });
  erase_if(vm.monitors, [&](const Monitor &m) { return m.id() == id; });
  vm.redraw = true;
}
// Blocks that came from another sprite or project may name variables, lists,
// tables and messages this sprite does not have. Uses the ones with the same
// name and makes the rest, as Scratch does.
void Editor::adoptData(Obj &t, const Obj &before) {
  auto all = t["blocks"].toObject();
  auto &global = project.targets[0];
  bool changed = false;
  auto resolve = [&](int kind, Arr &ref) {
    auto name = ref.at(0).toString(), id = ref.at(1).toString();
    QLatin1String key(dataKinds[kind].key);
    auto own = t.value(key).toObject();
    const auto shared = global.value(key).toObject();
    if (name.isEmpty() || own.contains(id) || shared.contains(id))
      return false;
    for (auto &o : {own, shared})
      for (auto it = o.begin(); it != o.end(); ++it)
        if (it->toArray().at(0) == name) {
          ref = Arr{name, it.key()};
          return true;
        }
    if (id.isEmpty())
      id = newId();
    QJsonValue empty = 0;
    if (kind != VariableData)
      empty = Arr{};
    own[id] = Arr{name, empty};
    t[key] = own;
    ref = Arr{name, id};
    return true;
  };
  auto message = [&](Arr &ref, int at) {
    auto name = ref.at(at).toString(), id = ref.at(at + 1).toString();
    auto list = global["broadcasts"].toObject();
    if (name.isEmpty() || list.contains(id))
      return false;
    for (auto it = list.begin(); it != list.end(); ++it)
      if (it->toString().compare(name, Qt::CaseInsensitive) == 0) {
        ref[at] = it->toString();
        ref[at + 1] = it.key();
        return true;
      }
    if (id.isEmpty())
      id = newId();
    list[id] = name;
    global["broadcasts"] = list;
    while (ref.size() < at + 2)
      ref.append(QJsonValue());
    ref[at + 1] = id;
    return true;
  };
  for (auto it = all.begin(); it != all.end(); ++it) {
    if (before.contains(it.key()))
      continue;
    auto b = it->toObject();
    auto fields = b["fields"].toObject(), inputs = b["inputs"].toObject();
    bool touched = false;
    for (auto f = fields.begin(); f != fields.end(); ++f) {
      auto ref = f->toArray();
      bool hit = false;
      for (int kind = 0; kind < 3; ++kind)
        if (f.key() == QLatin1String(dataKinds[kind].field) && ref.size() > 1)
          hit = resolve(kind, ref);
      if (f.key() == "BROADCAST_OPTION")
        hit = message(ref, 0);
      if (hit)
        *f = ref;
      touched |= hit;
    }
    for (auto in = inputs.begin(); in != inputs.end(); ++in) {
      auto a = in->toArray();
      bool hit = false;
      for (int k = 1; k < a.size(); ++k)
        if (auto lit = a.at(k).toArray(); lit.at(0).toInt() == 11 && message(lit, 1)) {
          a[k] = lit;
          hit = true;
        }
      if (hit)
        *in = a;
      touched |= hit;
    }
    if (touched) {
      b["fields"] = fields;
      b["inputs"] = inputs;
      *it = b;
      changed = true;
    }
  }
  if (changed)
    t["blocks"] = all;
}
void Editor::renameBroadcast(const QString &id) {
  auto all = project.targets[0]["broadcasts"].toObject();
  auto old = all[id].toString();
  bool ok = false;
  auto n = askText(this, T("Rename Message"), QString(T("Rename \"%1\" to:")).arg(old), old, &ok).trimmed();
  if (!ok || n.isEmpty() || n == old)
    return;
  edit(T("Rename message"), 0, [&] {
    all[id] = n;
    project.targets[0]["broadcasts"] = all;
    for (auto &t : project.targets)
      eachBlock(t, [&](Obj &b) {
        bool any = false;
        auto f = b["fields"].toObject();
        auto v = f["BROADCAST_OPTION"].toArray();
        if (v.at(1) == id) {
          v[0] = n;
          f["BROADCAST_OPTION"] = v;
          b["fields"] = f;
          any = true;
        }
        auto in = b["inputs"].toObject();
        auto a = in["BROADCAST_INPUT"].toArray();
        for (int k = 1; k < a.size(); ++k) {
          auto lit = a[k].toArray();
          if (lit.at(0).toInt() == 11 && lit.at(2) == id) {
            lit[1] = n;
            a[k] = lit;
            in["BROADCAST_INPUT"] = a;
            b["inputs"] = in;
            any = true;
          }
        }
        return any;
      });
  });
}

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

// ---------------------------------------------------------------- find

void Editor::find(const QString &text) {
  if (!results) {
    results = new QListWidget(centralWidget());
    results->setStyleSheet("QListWidget{background:" + theme().panel.name() + ";border:1px solid " +
                           theme().border.name(QColor::HexArgb) + ";} QListWidget::item{padding:6px;} QListWidget::item:hover,QListWidget::item:selected{background:" +
                           theme().accent.name() + ";color:white;}");
    results->setFocusPolicy(Qt::NoFocus);
    connect(results, &QListWidget::itemClicked, this, [this](QListWidgetItem *i) {
      setTab(0);
      workspace->reveal(i->data(Qt::UserRole).toString());
      results->hide();
    });
  }
  results->clear();
  auto wanted = text.trimmed();
  if (wanted.isEmpty()) {
    results->hide();
    return;
  }
  auto all = target()["blocks"].toObject();
  for (auto it = all.begin(); it != all.end(); ++it) {
    auto b = it->toObject();
    if (b["shadow"].toBool())
      continue;
    auto op = b["opcode"].toString();
    QStringList words;
    if (op == "procedures_definition") {
      auto p = all[b["inputs"].toObject()["custom_block"].toArray().at(1).toString()].toObject();
      words << T("define") << p["mutation"].toObject()["proccode"].toString();
    } else if (op == "procedures_call")
      words << b["mutation"].toObject()["proccode"].toString();
    else if (auto s = findSpec(op))
      for (auto &p : s->parts) {
        if (p.kind == Part::Label)
          words << p.text;
        else if (p.kind == Part::Field)
          words << menuLabel(p.options, b["fields"].toObject()[p.name].toArray().at(0).toString());
        else if (p.kind == Part::Input) {
          auto a = b["inputs"].toObject()[p.name].toArray();
          if (a.at(1).isArray())
            words << a.at(1).toArray().at(1).toVariant().toString();
          else if (auto k = all[a.at(1).toString()].toObject(); k["shadow"].toBool() && !k["fields"].toObject().isEmpty())
            words << k["fields"].toObject().begin()->toArray().at(0).toString();
        }
      }
    auto line = words.join(' ').simplified();
    if (!line.contains(wanted, Qt::CaseInsensitive))
      continue;
    auto item = new QListWidgetItem(line, results);
    item->setData(Qt::UserRole, it.key());
    if (results->count() >= 60)
      break;
  }
  if (!results->count())
    results->addItem(T("No matches in this sprite"));
  results->setCurrentRow(0);
  results->move(findBox->mapTo(centralWidget(), QPoint(0, findBox->height() + 2)));
  results->resize(320, qMin(300, 14 + 28 * results->count()));
  results->show();
  results->raise();
}

// ---------------------------------------------------------------- targets

void Editor::addSprite(Obj t) {
  t["name"] = project.uniqueName(t["name"].toString());
  int top = 0;
  for (auto &o : project.targets)
    top = qMax(top, o["layerOrder"].toInt());
  t["layerOrder"] = top + 1;
  edit(T("Add sprite"), 0, [&] {
    project.append(t);
  });
  selectTarget(project.uids.last());
}
void Editor::removeTarget(int i) {
  if (i < 1 || i >= project.targets.size())
    return;
  edit(T("Delete sprite"), 0, [&] {
    project.targets.remove(i);
    project.uids.remove(i);
    if (project.indexOf(current) < 0)
      current = project.uids[qMin(i, int(project.uids.size()) - 1)];
  });
}
void Editor::duplicateTarget(int i) {
  auto t = project.targets.value(i);
  t["x"] = t["x"].toDouble() + QRandomGenerator::global()->bounded(20, 60);
  t["y"] = t["y"].toDouble() - QRandomGenerator::global()->bounded(20, 60);
  addSprite(t);
}
void Editor::addCostume(Obj c, int uid) {
  uid = uid ? uid : current;
  edit(T("Add costume"), uid, [&] {
    auto &t = project.targets[project.indexOf(uid)];
    auto a = t["costumes"].toArray();
    QStringList names;
    for (auto v : a)
      names << v.toObject()["name"].toString();
    c["name"] = uniqueIn(names, c["name"].toString());
    a << c;
    t["costumes"] = a;
    t["currentCostume"] = int(a.size()) - 1;
  });
}
void Editor::addSound(Obj s, int uid) {
  uid = uid ? uid : current;
  edit(T("Add sound"), uid, [&] {
    auto &t = project.targets[project.indexOf(uid)];
    auto a = t["sounds"].toArray();
    QStringList names;
    for (auto v : a)
      names << v.toObject()["name"].toString();
    s["name"] = uniqueIn(names, s["name"].toString());
    a << s;
    t["sounds"] = a;
    soundIndex[uid] = int(a.size()) - 1;
  });
}
void Editor::removeAsset(int i) {
  const char *key = tab == 1 ? "costumes" : "sounds";
  auto a = target()[QLatin1String(key)].toArray();
  if (i < 0 || i >= a.size() || (tab == 1 && a.size() < 2))
    return;
  edit(tab == 1 ? T("Delete costume") : T("Delete sound"), current, [&] {
    a.removeAt(i);
    target()[QLatin1String(key)] = a;
    int &at = tab == 1 ? costumeIndex[current] : soundIndex[current];
    if (tab == 1)
      at = target()["currentCostume"].toInt();
    at = qBound(0, i < at ? at - 1 : at, qMax(0, int(a.size()) - 1));
    if (tab == 1)
      target()["currentCostume"] = at;
  });
}
void Editor::duplicateAsset(int i) {
  auto o = target()[tab == 1 ? "costumes" : "sounds"].toArray().at(i).toObject();
  tab == 1 ? addCostume(o) : addSound(o);
}
void Editor::exportAsset(int i) {
  auto o = target()[tab == 1 ? "costumes" : "sounds"].toArray().at(i).toObject();
  auto ext = o["dataFormat"].toString();
  auto path = QFileDialog::getSaveFileName(this, T("Export"), o["name"].toString() + "." + ext, "*." + ext);
  if (path.isEmpty())
    return;
  try {
    auto data = project.assets->get(assetKey(o));
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit())
      throw f.errorString();
  } catch (QString error) {
    warn(T("Could not export the file"), error);
  }
}

// ---------------------------------------------------------------- files

int Editor::choose(const QString &title, const QVector<TileList::Tile> &tiles) {
  Modal m(this, title, {720, 560});
  auto search = new QLineEdit;
  search->setPlaceholderText(T("Search"));
  search->setAccessibleName(T("Search"));
  m.body->addWidget(search);
  auto scroll = new QScrollArea;
  scroll->setWidgetResizable(true);
  auto list = new TileList({120, 116});
  list->canRemove = list->canMove = false;
  scroll->setWidget(list);
  list->setAutoFillBackground(false);
  scroll->viewport()->setAutoFillBackground(false);
  m.body->addWidget(scroll, 1);
  QVector<int> shown;
  auto filter = [&] {
    QVector<TileList::Tile> some;
    shown.clear();
    for (int i = 0; i < tiles.size(); ++i)
      if (tiles[i].name.contains(search->text().trimmed(), Qt::CaseInsensitive)) {
        some << tiles[i];
        shown << i;
      }
    list->setTiles(some);
  };
  filter();
  connect(search, &QLineEdit::textChanged, &m, filter);
  int result = -1;
  connect(list, &TileList::picked, &m, [&](int i) {
    result = shown[i];
    m.accept();
  });
  m.exec();
  return result;
}
static QPixmap svgTile(const QByteArray &svg, QSize size) {
  QPixmap pm(size * 2);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  SvgArt::load(svg).render(p, pm.rect());
  p.end();
  pm.setDevicePixelRatio(2);
  return pm;
}
// Photos know which way is up; the picture itself is often stored lying down.
static QImage readPicture(const QByteArray &data, bool *turned = nullptr) {
  QBuffer in;
  in.setData(data);
  in.open(QIODevice::ReadOnly);
  QImageReader r(&in);
  r.setAllocationLimit(1024);
  r.setAutoTransform(true);
  if (turned)
    *turned = r.transformation() != QImageIOHandler::TransformationNone;
  return r.read();
}
static const char *pictureFiles = "Images (*.svg *.png *.jpg *.jpeg *.webp *.bmp *.gif)";
void Editor::uploadSprite() {
  for (auto &p : QFileDialog::getOpenFileNames(this, T("Upload Sprite"), {}, T("Sprites and images (*.sprite3 *.svg *.png *.jpg *.jpeg *.bmp *.gif)"))) {
    if (p.endsWith(".sprite3", Qt::CaseInsensitive)) {
      importFile(p);
      continue;
    }
    int n = int(project.targets.size());
    auto t = makeTarget(false, QFileInfo(p).completeBaseName());
    addSprite(t);
    if (!importFile(p) && project.targets.size() > n)
      undo();
  }
}
void Editor::uploadCostume(bool backdrop) {
  auto paths = QFileDialog::getOpenFileNames(this, backdrop ? T("Upload Backdrop") : T("Upload Costume"), {}, T(pictureFiles));
  if (backdrop && !paths.isEmpty())
    selectTarget(project.uids[0]);
  for (auto &p : paths)
    importFile(p);
}
void Editor::uploadSound() {
  for (auto &p : QFileDialog::getOpenFileNames(this, T("Upload Sound"), {}, T("Sounds (*.wav *.mp3 *.ogg *.flac)")))
    importFile(p);
}
bool Editor::importFile(const QString &path) {
  QFile f(path);
  auto base = QFileInfo(path).completeBaseName();
  auto ext = QFileInfo(path).suffix().toLower();
  try {
    if (!f.open(QIODevice::ReadOnly))
      throw f.errorString();
    if (f.size() > 256 * 1024 * 1024)
      throw QString(T("The file is too large."));
    auto data = f.readAll();
    if (ext == "sprite3")
      addSprite(project.importSprite(data));
    else if (ext == "svg") {
      if (!QSvgRenderer(readySvg(data)).isValid())
        throw QString(T("This is not a valid SVG image."));
      addCostume(makeCostume(*project.assets, base, data, "svg"));
    } else if (QStringList{"png", "jpg", "jpeg", "bmp", "gif", "webp"}.contains(ext)) {
      auto img = readPicture(data);
      if (img.isNull())
        throw QString(T("This image could not be read."));
      // Bitmaps are stored at two pixels per unit and fit the stage.
      QSize most(vm.opt.width * 2, vm.opt.height * 2);
      if (img.width() > most.width() || img.height() > most.height())
        img = img.scaled(most, Qt::KeepAspectRatio, Qt::SmoothTransformation);
      QByteArray png;
      QBuffer out(&png);
      out.open(QIODevice::WriteOnly);
      img.save(&out, "PNG");
      addCostume(makeCostume(*project.assets, base, png, "png", -1, -1, 2));
    } else if (QStringList{"wav", "mp3", "ogg", "flac"}.contains(ext)) {
      auto clip = decodeAudio(data);
      if (!clip)
        throw QString(T("This sound could not be read."));
      // Scratch reads WAV and MP3 only.
      bool keep = ext == "wav" || ext == "mp3";
      addSound(keep ? makeSound(*project.assets, base, data, ext, clip->rate, int(clip->frames())) : soundOf(base, *clip));
    } else
      throw QString(T("This kind of file is not supported."));
    return true;
  } catch (QString error) {
    warn(T("Could not add %1").arg(QFileInfo(path).fileName()), error);
    return false;
  }
}
void Editor::paintNew(bool backdrop) {
  if (backdrop)
    selectTarget(project.uids[0]);
  addCostume(makeCostume(*project.assets, onStage() ? "backdrop1" : "costume1",
                         "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"2\" height=\"2\" viewBox=\"-1 -1 2 2\"/>", "svg", 0, 0));
  setTab(1);
}
Obj Editor::soundOf(const QString &name, const Clip &clip) {
  if (addonOn("mp3-sounds"))
    if (auto data = encodeMp3(clip); !data.isEmpty())
      if (auto back = decodeAudio(data); back && std::llabs(back->frames() - clip.frames()) < 4096)
        return makeSound(*project.assets, name, data, "mp3", back->rate, int(back->frames()));
  return makeSound(*project.assets, name, encodeWav(clip), "wav", clip.rate, int(clip.frames()));
}
void Editor::uploadHd(bool backdrop) {
  auto paths = QFileDialog::getOpenFileNames(this, T("HD Upload"), {}, T("Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif)"));
  if (backdrop && !paths.isEmpty())
    selectTarget(project.uids[0]);
  for (auto &p : paths)
    addPicture(p);
}
// Keeps every pixel of the file by placing it in a vector costume.
void Editor::addPicture(const QString &path) {
  try {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
      throw f.errorString();
    if (f.size() > 64 * 1024 * 1024)
      throw QString(T("The file is too large."));
    auto data = f.readAll();
    bool turned = false;
    auto img = readPicture(data, &turned);
    if (img.isNull())
      throw QString(T("This image could not be read."));
    auto type = QMimeDatabase().mimeTypeForData(data).name();
    if (turned || !QStringList{"image/png", "image/jpeg", "image/gif", "image/webp", "image/bmp"}.contains(type)) {
      bool photo = type == "image/jpeg";
      data.clear();
      QBuffer out(&data);
      out.open(QIODevice::WriteOnly);
      img.save(&out, photo ? "JPEG" : "PNG", photo ? 95 : -1);
      type = photo ? "image/jpeg" : "image/png";
    }
    QSizeF size = img.size(), stage(vm.opt.width, vm.opt.height);
    auto fitting = addonValue("better-img-uploads", "fitting").toString();
    if (fitting != "original")
      size.scale(stage, fitting == "fill" ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio);
    auto svg = QString("<svg version=\"1.1\" xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" viewBox=\"0 0 %1 %2\" "
                       "width=\"%1\" height=\"%2\"><g><image width=\"%1\" height=\"%2\" xlink:href=\"data:%3;base64,")
                   .arg(size.width()).arg(size.height()).arg(type).toUtf8() +
               data.toBase64() + "\"/></g></svg>";
    addCostume(makeCostume(*project.assets, QFileInfo(path).completeBaseName(), svg, "svg", size.width() / 2, size.height() / 2));
  } catch (QString error) {
    warn(T("Could not add %1").arg(QFileInfo(path).fileName()), error);
  }
}

// ---------------------------------------------------------------- fonts

// Fonts are stored in the project the way TurboWarp does it, so every costume
// and everyone who opens the project can use them.
bool Editor::addFont(const QString &path) {
  try {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
      throw f.errorString();
    if (f.size() > 64 * 1024 * 1024)
      throw QString(T("The file is too large."));
    auto data = f.readAll();
    int id = QFontDatabase::addApplicationFontFromData(data);
    auto family = QFontDatabase::applicationFontFamilies(id).value(0);
    if (family.isEmpty())
      throw QString(T("This font could not be read."));
    vm.fonts << id;
    auto list = project.root["customFonts"].toArray();
    static const QRegularExpression odd("[^\\w \\-]", QRegularExpression::UseUnicodePropertiesOption);
    auto name = QString(family).remove(odd).trimmed();
    if (name.isEmpty())
      name = "Font";
    auto ext = QFileInfo(path).suffix().toLower();
    auto key = project.assets->put(data, ext) + "." + ext;
    QStringList names{"Sans Serif", "Serif", "Handwriting", "Marker", "Curly", "Pixel", "Scratch"};
    for (auto v : list) {
      auto o = v.toObject();
      if (o["md5ext"] == key) {
        paint->useFont(o["family"].toString());
        return true;
      }
      names << o["family"].toString();
    }
    auto wanted = name;
    for (int n = 2; names.contains(name, Qt::CaseInsensitive); ++n)
      name = wanted + " " + QString::number(n);
    if (name != family)
      QFont::insertSubstitutions(name, {family});
    list << Obj{{"system", false}, {"family", name}, {"fallback", "Sans Serif"}, {"md5ext", key}};
    project.root["customFonts"] = list;
    markModified();
    paint->useFont(name);
    return true;
  } catch (QString error) {
    warn(T("Could not add %1").arg(QFileInfo(path).fileName()), error);
    return false;
  }
}
void Editor::uploadFonts() {
  for (auto &p : QFileDialog::getOpenFileNames(this, T("Upload font..."), {}, T("Fonts (*.ttf *.otf *.woff *.woff2)")))
    addFont(p);
}
void Editor::manageFonts() {
  Modal m(this, T("Fonts in this project"), {460, 0});
  auto note = new QLabel(T("These fonts are saved inside the project file and can be used in every costume."));
  note->setWordWrap(true);
  note->setObjectName("hint");
  m.body->addWidget(note);
  auto list = new QListWidget;
  list->setMinimumHeight(220);
  list->setStyleSheet("QListWidget::item{padding:6px;}");
  m.body->addWidget(list);
  auto fill = [&] {
    list->clear();
    for (auto v : project.root["customFonts"].toArray()) {
      auto name = v.toObject()["family"].toString();
      auto i = new QListWidgetItem(name + "    가나다 Abc 123", list);
      VecItem probe;
      probe.family = name;
      auto f = probe.font();
      f.setPixelSize(18);
      i->setFont(f);
    }
  };
  fill();
  auto row = new QHBoxLayout;
  auto add = new QPushButton(T("Upload font...")), drop = new QPushButton(T("Remove"));
  connect(add, &QPushButton::clicked, &m, [&] {
    uploadFonts();
    fill();
  });
  connect(drop, &QPushButton::clicked, &m, [&] {
    int i = list->currentRow();
    auto all = project.root["customFonts"].toArray();
    if (i < 0 || i >= all.size())
      return;
    all.removeAt(i);
    project.root["customFonts"] = all;
    markModified();
    paint->listFonts();
    fill();
  });
  row->addWidget(add);
  row->addWidget(drop);
  row->addStretch();
  m.body->addLayout(row);
  m.buttons()->button(QDialogButtonBox::Cancel)->hide();
  m.exec();
}

// ---------------------------------------------------------------- backpack

QString Editor::dataDir(const QString &name) const {
  auto dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/OctoWarp/" + name;
  QDir().mkpath(dir);
  return dir;
}
void Editor::loadBackpack() {
  QFile f(dataDir("") + "backpack.json");
  if (!headless && f.open(QIODevice::ReadOnly))
    backpack = QJsonDocument::fromJson(f.readAll()).array();
}
void Editor::refreshBackpack() {
  QVector<TileList::Tile> tiles;
  for (auto v : backpack) {
    auto o = v.toObject();
    auto type = o["type"].toString();
    QPixmap art = icon(type == "script" ? "code" : type == "sound" ? "sound" : type == "sprite" ? "sprite" : "brush", theme().accent).pixmap(44, 44);
    if (type == "script") {
      auto part = o["blocks"].toObject();
      if (auto s = ScriptView::build(part, blocks::rootOf(part)); s && !s->bounds.isEmpty()) {
        QImage img((s->bounds.size() * 1.0).toSize() + QSize(8, 8), QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        p.translate(QPointF(4, 4) - s->pos - s->bounds.topLeft());
        s->paint(p);
        p.end();
        art = QPixmap::fromImage(img);
      }
    } else if (type == "costume" && o["asset"].toObject()["dataFormat"] == "svg")
      art = svgTile(QByteArray::fromBase64(o["data"].toString().toLatin1()), {64, 50});
    else if (type == "costume")
      art.loadFromData(QByteArray::fromBase64(o["data"].toString().toLatin1()));
    tiles << TileList::Tile{o["name"].toString(), type, art};
  }
  pack->setTiles(tiles, tiles.isEmpty() ? -1 : qBound(-1, pack->selected, int(tiles.size()) - 1));
}
void Editor::saveBackpack() {
  refreshBackpack();
  if (headless)
    return;
  QSaveFile f(dataDir("") + "backpack.json");
  if (f.open(QIODevice::WriteOnly)) {
    f.write(QJsonDocument(backpack).toJson(QJsonDocument::Compact));
    f.commit();
  }
}
void Editor::addToBackpack(Obj item) {
  if (item.isEmpty())
    return;
  backpack.prepend(item);
  saveBackpack();
}
Obj Editor::packAsset(const Obj &a, const QString &type) {
  try {
    return {{"type", type}, {"name", a["name"]}, {"asset", a},
            {"data", QString::fromLatin1(project.assets->get(assetKey(a)).toBase64())}};
  } catch (QString error) {
    warn(T("Could not add to the backpack"), error);
    return {};
  }
}
void Editor::useBackpack(int i, QPoint global) {
  auto o = backpack.at(i).toObject();
  auto type = o["type"].toString();
  auto data = QByteArray::fromBase64(o["data"].toString().toLatin1());
  try {
    if (type == "script") {
      setTab(0);
      workspace->insert(o["blocks"].toObject(), global.isNull() ? workspace->mapToGlobal(workspace->canvasRect().center()) : global);
    } else if (type == "sprite")
      addSprite(project.importSprite(data));
    else {
      auto a = o["asset"].toObject();
      project.assets->put(data, a["dataFormat"].toString());
      type == "costume" ? addCostume(a) : addSound(a);
    }
  } catch (QString error) {
    warn(T("Could not use this item"), error);
  }
}

// ---------------------------------------------------------------- restore points

void Editor::writeRestorePoint() {
  if (!modified || headless)
    return;
  auto dir = dataDir("restore");
  auto name = title->text();
  name.replace(QRegularExpression("[^\\w -]"), "_");
  try {
    vm.flush(project);
    declareExtensions();
    project.save(dir + "/" + QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm-ss") + " " + name.left(60) + ".sb3");
  } catch (QString error) {
    qWarning().noquote() << "Restore point:" << error;
  }
  auto old = QDir(dir).entryInfoList({"*.sb3"}, QDir::Files, QDir::Name | QDir::Reversed);
  for (int i = 10; i < old.size(); ++i)
    QFile::remove(old[i].absoluteFilePath());
}
void Editor::restorePoints() {
  Modal m(this, T("Restore Points"), {520, 420});
  auto hint = new QLabel(T("A copy of unsaved work is kept on this computer every five minutes. The newest ten are kept."));
  hint->setWordWrap(true);
  m.body->addWidget(hint);
  auto list = new QListWidget;
  m.body->addWidget(list, 1);
  auto fill = [&] {
    list->clear();
    for (auto &f : QDir(dataDir("restore")).entryInfoList({"*.sb3"}, QDir::Files, QDir::Name | QDir::Reversed)) {
      auto i = new QListWidgetItem(f.completeBaseName().mid(20) + "    " + f.lastModified().toString("d MMM, HH:mm") + "    " +
                                       QLocale().formattedDataSize(f.size()), list);
      i->setData(Qt::UserRole, f.absoluteFilePath());
    }
    if (!list->count())
      (new QListWidgetItem(T("No restore points yet"), list))->setFlags(Qt::NoItemFlags);
  };
  fill();
  auto row = new QHBoxLayout;
  m.body->addLayout(row);
  auto make = new QPushButton(T("Create now")), open = new QPushButton(T("Load"));
  open->setObjectName("primary");
  row->addWidget(make);
  row->addStretch();
  row->addWidget(open);
  connect(make, &QPushButton::clicked, &m, [&] {
    bool was = std::exchange(modified, true);
    writeRestorePoint();
    modified = was;
    fill();
  });
  auto load = [&] {
    auto i = list->currentItem();
    auto path = i ? i->data(Qt::UserRole).toString() : QString();
    if (path.isEmpty() || !discard())
      return;
    m.accept();
    openFile(path);
    project.path.clear(); // saving must not write into the restore folder
    title->setText(QFileInfo(path).completeBaseName().mid(20));
    markModified();
  };
  connect(open, &QPushButton::clicked, &m, load);
  connect(list, &QListWidget::itemDoubleClicked, &m, load);
  m.exec();
}

// ---------------------------------------------------------------- extensions

// TurboWarp finds an extension by its address, so a project has to name the
// address of every one its blocks belong to.
void Editor::declareExtensions() {
  static const QHash<QString, QString> pages{
      {"lmsTempVars2", "Lily/TempVariables2.js"}, {"stretch", "stretch.js"}, {"truefantommath", "true-fantom/math.js"},
      {"lmsclonesplus", "Lily/ClonesPlus.js"}, {"text", "lab/text.js"}, {"xeltallivclipblend", "Xeltalliv/clippingblending.js"},
      {"skyhigh173JSON", "Skyhigh173/json.js"}, {"localstorage", "local-storage.js"}, {"files", "files.js"}, {"fetch", "fetch.js"}};
  static const QSet<QString> builtIn{"pen", "music", "text2speech", "makeymakey", "tw"};
  QSet<QString> used;
  for (auto &t : project.targets)
    for (auto v : t["blocks"].toObject()) {
      auto op = v.toObject()["opcode"].toString();
      if (int at = int(op.indexOf('_')); at > 0)
        used << op.left(at);
    }
  auto list = project.root["extensions"].toArray();
  auto urls = project.root["extensionURLs"].toObject();
  auto oldList = list;
  auto oldUrls = urls;
  for (auto &id : std::as_const(used)) {
    if (!builtIn.contains(id) && !pages.contains(id))
      continue;
    if (!list.contains(id))
      list << id;
    if (pages.contains(id) && !urls.contains(id))
      urls[id] = "https://extensions.turbowarp.org/" + pages[id];
  }
  if (list != oldList)
    project.root["extensions"] = list;
  if (urls != oldUrls)
    project.root["extensionURLs"] = urls;
}
void Editor::enableExtension(const QString &id) {
  auto a = project.root["extensions"].toArray();
  if (!a.contains(id)) {
    a << id;
    project.root["extensions"] = a;
    markModified();
  }
  setTab(0);
  refreshWorkspace();
  workspace->scrollToCategory(id);
}
void Editor::extensionLibrary() {
  QVector<TileList::Tile> tiles;
  QStringList ids;
  auto add = [&](const QString &id, const QString &name, const QString &glyph, QColor c) {
    QPixmap pm(200, 150);
    pm.fill(c);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    drawIcon(p, glyph, QRectF(65, 40, 70, 70), Qt::white);
    p.end();
    ids << id;
    tiles << TileList::Tile{name, {}, pm};
  };
  add("music", T("Music"), "sound", "#0fbd8c");
  add("pen", T("Pen"), "pencil", "#0fbd8c");
  add("text2speech", T("Text to Speech"), "record", "#0fbd8c");
  add("makeymakey", T("Makey Makey"), "extension", "#e0453a");
  add("tw", T("TurboWarp Blocks"), "turbo", "#ff4c4c");
  for (auto id : {"text", "xeltallivclipblend", "spritevfx", "SPtintOnly", "skyhigh173JSON", "localstorage", "files", "fetch", "textloader", "AssetsManager"})
    if (auto c = findCategory(id))
      add(id, T(c->name), "extension", c->primary);
  add("", T("Custom Extension"), "file", "#5b6ee1");
  int i = choose(T("Choose an Extension"), tiles);
  if (i < 0)
    return;
  ids[i].isEmpty() ? loadExtensionFile() : enableExtension(ids[i]);
}
void Editor::loadExtensionFile() {
  auto path = QFileDialog::getOpenFileName(this, T("Load a custom extension"), {}, T("JavaScript (*.js)"));
  if (path.isEmpty())
    return;
  QFile f(path);
  try {
    if (!f.open(QIODevice::ReadOnly))
      throw f.errorString();
    auto source = f.readAll();
    auto id = extensions.load(QString::fromUtf8(source));
    auto urls = project.root["extensionURLs"].toObject();
    urls[id] = "data:application/javascript," + QString::fromLatin1(QUrl::toPercentEncoding(QString::fromUtf8(source)));
    project.root["extensionURLs"] = urls;
    enableExtension(id);
  } catch (QString error) {
    warn(T("Could not load the extension"), error);
  }
}
// The addresses that blocks of the project name.
static QMap<QString, QStringList> sitesIn(const Project &project) {
  static const QRegularExpression link("https?://[^\\s\"'<>\\\\\\])},]+", QRegularExpression::CaseInsensitiveOption);
  static const QSet<QString> loaders{"rng", "textloader", "fetch", "https", "http", "skins", "looksplus", "assets", "AssetsManager", "assetsmanager", "TextLoader"};
  QMap<QString, QStringList> out;
  bool loads = false;
  std::function<void(const QJsonValue &)> scan = [&](const QJsonValue &v) {
    if (v.isString()) {
      auto s = v.toString();
      if (s.size() < 100000 && s.contains("://"))
        for (auto it = link.globalMatch(s); it.hasNext();) {
          auto address = it.next().captured();
          if (QUrl url(address); !url.host().isEmpty())
            if (auto &list = out[Web::siteOf(url)]; !list.contains(address) && list.size() < 6)
              list << address;
        }
    } else if (v.isArray())
      for (auto x : v.toArray())
        scan(x);
  };
  for (auto &t : project.targets) {
    for (auto v : t["blocks"].toObject()) {
      auto b = v.toObject();
      auto kind = b["opcode"].toString().section('_', 0, 0);
      loads |= loaders.contains(kind) || kind.contains("fetch", Qt::CaseInsensitive) || kind.contains("skin", Qt::CaseInsensitive) || kind.contains("asset", Qt::CaseInsensitive);
      for (auto in : b["inputs"].toObject())
        scan(in);
    }
    for (auto v : t["variables"].toObject())
      scan(v);
  }
  return loads ? out : QMap<QString, QStringList>();
}
// Everything a project needs permission for is asked at once, as it opens.
void Editor::loadProjectExtensions() {
  struct Custom {
    QString id, url;
    bool remote;
    QCheckBox *box = nullptr;
  };
  QVector<Custom> customs;
  auto urls = project.root["extensionURLs"].toObject();
  for (auto it = urls.begin(); it != urls.end(); ++it)
    if (!isNative(it.key()))
      customs << Custom{it.key(), it->toString(), !it->toString().startsWith("data:")};
  bool unsandboxed = false;
  if (!headless) {
    auto sites = sitesIn(project);
    if (customs.isEmpty() && sites.isEmpty())
      return;
    Modal m(this, T("Project permissions"), {520, 0});
    auto text = [&](const QString &s, const char *kind) {
      auto l = new QLabel(s);
      l->setTextFormat(Qt::PlainText);
      l->setWordWrap(true);
      l->setObjectName(kind);
      m.body->addWidget(l);
    };
    auto check = [&](const QString &s, bool on, const QString &tip) {
      auto c = new QCheckBox(QString(s).replace('&', "&&"));
      c->setChecked(on);
      c->setToolTip(tip);
      m.body->addWidget(c);
      return c;
    };
    text(T("This project asks for the following. Only allow it if you trust the project."), "");
    QVector<QPair<QString, QCheckBox *>> links;
    if (!sites.isEmpty()) {
      text(T("Load files from these sites"), "section");
      for (auto it = sites.begin(); it != sites.end(); ++it)
        links << qMakePair(it.key(), check(it.key(), true, it->join('\n')));
      text(T("A site sees your internet address and the file addresses the project asks for."), "hint");
    }
    QCheckBox *free = nullptr;
    if (!customs.isEmpty()) {
      text(T("Run custom extensions"), "section");
      for (auto &c : customs)
        c.box = check(c.remote ? T("%1 (from %2)").arg(c.id, QUrl(c.url).host()) : T("%1 (inside the project)").arg(c.id), true, c.remote ? c.url : QString());
      free = check(T("Run without sandbox"), false, {});
      text(T("Extensions that need full access to TurboWarp only partly work here. They cannot see your files either way."), "hint");
    }
    auto row = new QHBoxLayout;
    row->addStretch();
    auto no = new QPushButton(T("Don't allow")), yes = new QPushButton(T("Allow selected"));
    yes->setObjectName("primary");
    connect(no, &QPushButton::clicked, &m, &QDialog::reject);
    connect(yes, &QPushButton::clicked, &m, &QDialog::accept);
    row->addWidget(no);
    row->addWidget(yes);
    m.body->addLayout(row);
    bool allowed = m.exec() == QDialog::Accepted;
    unsandboxed = allowed && free && free->isChecked();
    bool web = false;
    for (auto &[site, box] : links)
      web |= allowed && box->isChecked();
    for (auto &c : customs)
      web |= allowed && c.remote && c.box->isChecked();
    if (web && !vm.web.on) {
      settings.setValue("webDownloads", true);
      vm.web.answerOn(true);
    }
    for (auto &[site, box] : links)
      vm.web.answer(site, allowed && box->isChecked());
    customs.removeIf([&](const Custom &c) { return !allowed || !c.box->isChecked(); });
    for (auto &c : customs)
      if (c.remote)
        vm.web.answer(Web::siteOf(QUrl(c.url)), true);
  }
  extensions.setUnsandboxed(unsandboxed);
  for (auto &c : customs) {
    try {
      QString source;
      if (c.remote) {
        if (headless)
          throw QString("OctoWarp does not download extensions in this mode.");
        QGuiApplication::setOverrideCursor(Qt::WaitCursor);
        auto job = vm.web.get(c.url, 2);
        QElapsedTimer waited;
        waited.start();
        while (!job->done && waited.elapsed() < 30000)
          QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents | QEventLoop::WaitForMoreEvents, 50);
        QGuiApplication::restoreOverrideCursor();
        if (!job->ok())
          throw QString(T("The file could not be downloaded."));
        source = QString::fromUtf8(job->data);
      } else {
        auto body = c.url.section(',', 1).toLatin1();
        source = QString::fromUtf8(c.url.section(',', 0, 0).endsWith(";base64") ? QByteArray::fromBase64(QByteArray::fromPercentEncoding(body))
                                                                                : QByteArray::fromPercentEncoding(body));
      }
      extensions.load(source);
    } catch (QString error) {
      warn(T("Could not load %1").arg(c.id), T("The project opens without it. Its blocks are kept, but they do nothing.") + "\n\n" + error);
    }
  }
}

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
  row->addWidget(new QLabel(T("Frames per second")));
  auto fps = spin(1, 250, int(o.fps > 0 ? o.fps : 60), T("Frames per second"));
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
  clock.start(int(std::round(1000 / o.fps)));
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
    {"Allow selected", "선택한 항목 허용"},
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
