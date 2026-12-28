#include "editor/editor.h"
#include "base/addons.h"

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
