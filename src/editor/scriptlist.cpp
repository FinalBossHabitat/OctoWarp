#include "editor/editor.h"

// ---------------------------------------------------------------- list of scripts

static const Korean texts{
    {"Search scripts", "스크립트 찾기"},
    {"There are no scripts in this sprite.", "이 스프라이트에는 스크립트가 없습니다."},
};

static QIcon dot(QColor c) {
  static QHash<QRgb, QIcon> made;
  auto &i = made[c.rgba()];
  if (i.isNull()) {
    QPixmap art(32, 32);
    art.fill(Qt::transparent);
    QPainter p(&art);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawEllipse(6, 6, 20, 20);
    p.end();
    i = QIcon(art);
  }
  return i;
}
QWidget *Editor::buildScriptList() {
  auto side = new QFrame;
  side->setObjectName("panel");
  side->setFixedWidth(220);
  auto l = new QVBoxLayout(side);
  l->setContentsMargins(8, 8, 8, 8);
  l->setSpacing(6);
  scriptFilter = new QLineEdit;
  scriptFilter->setPlaceholderText(T("Search scripts"));
  scriptFilter->setAccessibleName(T("Search scripts"));
  scriptFilter->setClearButtonEnabled(true);
  l->addWidget(scriptFilter);
  scriptTree = new QTreeWidget;
  scriptTree->setHeaderHidden(true);
  scriptTree->setUniformRowHeights(true);
  scriptTree->setIndentation(12);
  scriptTree->setFocusPolicy(Qt::NoFocus);
  scriptTree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  scriptTree->setAccessibleName(T("Script list"));
  scriptTree->setStyleSheet("QTreeWidget{background:transparent;border:0;outline:0;} QTreeWidget::item{height:26px;}"
                            "QTreeWidget::item:hover,QTreeWidget::item:selected{background:" + theme().accent.name() + ";color:white;}");
  l->addWidget(scriptTree, 1);
  connect(scriptFilter, &QLineEdit::textChanged, this, [this] { refreshScriptList(); });
  connect(workspace, &Workspace::scriptsChanged, this, &Editor::refreshScriptList);
  connect(workspace, &Workspace::listWanted, this, [this] { showScriptList(!scriptSide->isVisible()); });
  connect(scriptTree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *i) {
    if (auto id = i->data(0, Qt::UserRole).toString(); !id.isEmpty())
      workspace->reveal(id);
    else {
      i->setExpanded(!i->isExpanded());
      int group = i->data(0, Qt::UserRole + 1).toInt();
      if (i->isExpanded())
        closedGroups.remove(group);
      else
        closedGroups.insert(group);
    }
  });
  scriptTree->setRootIsDecorated(false);
  scriptTree->setExpandsOnDoubleClick(false);
  return side;
}
void Editor::showScriptList(bool on) {
  listOpen = on;
  scriptSide->setVisible(on);
  scriptButton->setChecked(on);
  if (!headless)
    settings.setValue("scriptList", on);
  refreshScriptList();
}
void Editor::refreshScriptList() {
  if (!scriptSide || scriptSide->isHidden())
    return;
  auto wanted = scriptFilter->text().trimmed();
  int at = scriptTree->verticalScrollBar()->value();
  scriptTree->clear();
  QTreeWidgetItem *head = nullptr;
  int group = -1, n = 0;
  auto finish = [&] {
    if (head)
      head->setText(0, QString("%1 (%2)").arg(T(scriptGroup(group))).arg(n));
  };
  for (auto &s : workspace->outline()) {
    if (!s.name.contains(wanted, Qt::CaseInsensitive))
      continue;
    if (s.group != group) {
      finish();
      group = s.group;
      n = 0;
      head = new QTreeWidgetItem(scriptTree);
      auto f = head->font(0);
      f.setBold(true);
      head->setFont(0, f);
      head->setData(0, Qt::UserRole + 1, group);
      head->setExpanded(!wanted.isEmpty() || !closedGroups.contains(group));
    }
    ++n;
    auto i = new QTreeWidgetItem(head, {s.name});
    i->setToolTip(0, s.name);
    i->setData(0, Qt::UserRole, s.root);
    i->setIcon(0, dot(categoryOf(s.op).primary));
  }
  finish();
  if (!head) {
    auto none = new QTreeWidgetItem(scriptTree, {wanted.isEmpty() ? T("There are no scripts in this sprite.") : T("No matches in this sprite")});
    none->setFlags(Qt::NoItemFlags);
  }
  scriptTree->verticalScrollBar()->setValue(at);
}
