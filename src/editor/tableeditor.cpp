#include "editor/editor.h"

// ---------------------------------------------------------------- editing

bool exportTable(QWidget *parent, const Table &x) {
  auto file = QFileDialog::getSaveFileName(parent, T("Export table"), x.name + ".csv", T("Tables (*.csv *.json)"));
  if (file.isEmpty())
    return false;
  QSaveFile f(file);
  if (!f.open(QIODevice::WriteOnly))
    return false;
  f.write(file.endsWith(".json", Qt::CaseInsensitive) ? QJsonDocument(x.json()).toJson(QJsonDocument::Compact) : x.csv().toUtf8());
  return f.commit();
}
bool importTable(QWidget *parent, Table &x) {
  auto file = QFileDialog::getOpenFileName(parent, T("Import table"), {}, T("Tables (*.csv *.tsv *.txt *.json);;All files (*)"));
  QFile f(file);
  if (file.isEmpty() || !f.open(QIODevice::ReadOnly))
    return false;
  auto text = QString::fromUtf8(f.readAll());
  if (text.startsWith(QChar(0xfeff)))
    text.remove(0, 1);
  if (x.load(text))
    return true;
  QMessageBox::warning(parent, T("Import table"), T("A table can hold 200,000 cells. This file has more."));
  return false;
}
void Editor::editTableValue(const QString &id) {
  Table *live = nullptr;
  for (int uid : {current, project.uids[0]})
    if (auto t = vm.targetFor(uid); t && !live)
      for (auto &x : t->tables)
        if (x->id == id)
          live = x.get();
  if (!live)
    return;
  Table x = *live;
  Modal m(this, x.name, {720, 520});
  auto grid = new QTableWidget;
  grid->setObjectName("grid");
  auto size = new QLabel;
  size->setObjectName("hint");
  auto fill = [&] {
    QSignalBlocker quiet(grid);
    grid->setUpdatesEnabled(false);
    grid->clear();
    // Long tables are shown up to here; blocks and files reach the rest.
    int rows = qMin(x.rows, 2000), cols = qMin(x.cols, 200);
    grid->setRowCount(rows);
    grid->setColumnCount(cols);
    QStringList names;
    for (int c = 0; c < cols; ++c)
      names << QString::number(c + 1);
    grid->setHorizontalHeaderLabels(names);
    for (int r = 0; r < rows; ++r)
      for (int c = 0; c < cols; ++c)
        if (auto s = x.at(r, c).str(); !s.isEmpty())
          grid->setItem(r, c, new QTableWidgetItem(s));
    grid->setUpdatesEnabled(true);
    size->setText(T("%1 rows, %2 columns").arg(x.rows).arg(x.cols) + (rows < x.rows || cols < x.cols ? "  ·  " + T("only the first part is shown") : QString()));
  };
  connect(grid, &QTableWidget::cellChanged, &m, [&](int r, int c) {
    auto i = grid->item(r, c);
    if (r < x.rows && c < x.cols)
      x.at(r, c) = Value::literal(i ? i->text() : QString());
  });
  auto bar = new QHBoxLayout;
  auto button = [&](const QString &label, const std::function<void()> &fn) {
    auto b = new QPushButton(label);
    b->setAutoDefault(false);
    connect(b, &QPushButton::clicked, &m, [&, fn] {
      fn();
      fill();
    });
    bar->addWidget(b);
  };
  // New rows and columns go after the selected cell.
  button(T("Add row"), [&] { x.insertRow(grid->currentRow() < 0 ? x.rows : grid->currentRow() + 1); });
  button(T("Add column"), [&] {
    if (!x.rows && x.cols < Table::limit)
      ++x.cols;
    else
      x.insertColumn(grid->currentColumn() < 0 ? x.cols : grid->currentColumn() + 1);
  });
  button(T("Delete row"), [&] {
    if (x.rows)
      x.removeRow(grid->currentRow() < 0 ? x.rows - 1 : grid->currentRow());
  });
  button(T("Delete column"), [&] {
    if (x.cols)
      x.removeColumn(grid->currentColumn() < 0 ? x.cols - 1 : grid->currentColumn());
  });
  bar->addStretch();
  button(T("Import"), [&] { importTable(&m, x); });
  button(T("Export"), [&] { exportTable(&m, x); });
  m.body->addLayout(bar);
  m.body->addWidget(grid, 1);
  m.body->addWidget(size);
  m.buttons();
  fill();
  if (m.exec() != QDialog::Accepted)
    return;
  // The project may have moved on while the dialog was open.
  if (auto now = vm.findTable(vm.targetFor(current) ? *vm.targetFor(current) : vm.stageTarget(), id)) {
    now->rows = x.rows;
    now->cols = x.cols;
    now->cells = x.cells;
    vm.redraw = true;
    markModified();
    refreshVariables(false);
    stage->refresh();
  }
}

static const Korean texts{
    {"Tables", "테이블"},
    {"Make a Table", "테이블 만들기"},
    {"New Table", "새로운 테이블"},
    {"New table", "새 테이블"},
    {"New table name:", "새 테이블 이름:"},
    {"Rows", "행"},
    {"Columns", "열"},
    {"Rename table", "테이블 이름 바꾸기"},
    {"Rename Table", "테이블 이름 바꾸기"},
    {"Delete table", "테이블 삭제하기"},
    {"Delete the table \"%1\"", "\"%1\" 테이블 삭제하기"},
    {"Export table", "테이블 내보내기"},
    {"Import table", "테이블 가져오기"},
    {"Tables (*.csv *.json)", "테이블 (*.csv *.json)"},
    {"Tables (*.csv *.tsv *.txt *.json);;All files (*)", "테이블 (*.csv *.tsv *.txt *.json);;모든 파일 (*)"},
    {"A table can hold 200,000 cells. This file has more.", "테이블에는 칸을 200,000개까지 넣을 수 있습니다. 이 파일은 더 큽니다."},
    {"%1 rows, %2 columns", "%1행 %2열"},
    {"only the first part is shown", "앞부분만 표시됩니다"},
    {"Add row", "행 추가"},
    {"Add column", "열 추가"},
    {"Delete row", "행 삭제"},
    {"Delete column", "열 삭제"},
    {"rows", "행"},
    {"columns", "열"},
    {"reverse", "거꾸로 하기"},
    {"shuffle", "섞기"},
    {"sum", "합계"},
    {"average", "평균"},
    {"smallest", "최솟값"},
    {"largest", "최댓값"},
    {"ascending", "오름차순"},
    {"descending", "내림차순"},
    {"Search variables, lists and tables", "변수, 리스트, 테이블 찾기"},
};
