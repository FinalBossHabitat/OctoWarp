#include "editor/editor.h"
#include "base/addons.h"
#include <cmath>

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
