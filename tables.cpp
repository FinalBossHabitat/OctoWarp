#include "editor.h"
#include "lang.h"

// Tables: rows and columns of values, next to Scratch's variables and lists.

void Table::resize(int r, int c) {
  r = qBound(0, r, limit);
  c = qBound(0, c, qMin(limit, r ? limit / r : limit));
  if (r == rows && c == cols)
    return;
  std::vector<Value> next(size_t(r) * size_t(c), Value(QString()));
  for (int i = 0; i < qMin(r, rows); ++i)
    for (int k = 0; k < qMin(c, cols); ++k)
      next[size_t(i) * size_t(c) + size_t(k)] = std::move(at(i, k));
  cells = std::move(next);
  rows = r;
  cols = c;
}
Arr Table::json() const {
  Arr out;
  for (int r = 0; r < rows; ++r) {
    Arr row;
    for (int c = 0; c < cols; ++c)
      row.append(cells[size_t(r) * size_t(cols) + size_t(c)].json());
    out.append(row);
  }
  return out;
}
void Table::fromJson(const Arr &list, int columns) {
  for (auto v : list)
    columns = qMax(columns, int(v.toArray().size()));
  rows = cols = 0;
  cells.clear();
  resize(int(list.size()), columns);
  for (int r = 0; r < rows; ++r) {
    const auto row = list.at(r).toArray();
    for (int c = 0; c < cols && c < row.size(); ++c) {
      auto v = row.at(c);
      at(r, c) = v.isArray()    ? Value(QString::fromUtf8(QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact)))
                 : v.isObject() ? Value(QString::fromUtf8(QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact)))
                                : Value::fromJson(v);
    }
  }
}
QString Table::csv() const {
  QString out;
  for (int r = 0; r < rows; ++r) {
    if (r)
      out += '\n';
    for (int c = 0; c < cols; ++c) {
      if (c)
        out += ',';
      auto s = cells[size_t(r) * size_t(cols) + size_t(c)].str();
      if (s.contains(',') || s.contains('"') || s.contains('\n') || s.contains('\r') || s.contains('\t'))
        s = '"' + s.replace("\"", "\"\"") + '"';
      out += s;
    }
  }
  return out;
}
bool Table::load(const QString &text) {
  if (text.trimmed().startsWith('[')) {
    QJsonParseError error;
    auto doc = QJsonDocument::fromJson(text.toUtf8(), &error);
    if (!error.error && doc.isArray()) {
      auto list = doc.array();
      // One plain array is one row.
      if (!list.isEmpty() && std::none_of(list.begin(), list.end(), [](auto v) { return v.isArray(); }))
        list = Arr{list};
      fromJson(list, 0);
      return true;
    }
  }
  QVector<QStringList> found;
  QStringList row;
  QString cell;
  bool quoted = false, any = false;
  const QChar comma = text.section('\n', 0, 0).contains('\t') ? '\t' : ',';
  auto endRow = [&] {
    row << cell;
    cell.clear();
    found << row;
    row.clear();
    any = false;
  };
  for (qsizetype i = 0; i < text.size(); ++i) {
    auto c = text[i];
    if (quoted) {
      if (c != '"')
        cell += c;
      else if (i + 1 < text.size() && text[i + 1] == '"')
        cell += text[++i];
      else
        quoted = false;
    } else if (c == '"' && cell.isEmpty())
      quoted = any = true;
    else if (c == comma) {
      row << cell;
      cell.clear();
      any = true;
    } else if (c == '\n')
      endRow();
    else if (c != '\r') {
      cell += c;
      any = true;
    }
  }
  if (any)
    endRow();
  qsizetype width = 0;
  for (auto &r : found)
    width = qMax(width, r.size());
  if (found.size() * width > limit)
    return false;
  rows = cols = 0;
  cells.clear();
  resize(int(found.size()), int(width));
  for (int r = 0; r < rows; ++r)
    for (int c = 0; c < found[r].size(); ++c)
      at(r, c) = Value::literal(found[r][c]);
  return true;
}

// ---------------------------------------------------------------- blocks

namespace {
// Zero based, or -1. "last" and "random" work as they do for lists.
int place(const Value &v, int size) {
  if (v.isStr()) {
    auto s = v.str();
    if (s == "last")
      return size - 1;
    if (s == "random" || s == "any")
      return size ? QRandomGenerator::global()->bounded(size) : -1;
  }
  double i = std::trunc(v.num());
  return i >= 1 && i <= size ? int(i) - 1 : -1;
}
Table *tableAt(Ctx &c, const Value &id) { return c.vm.findTable(c.t, id.str()); }
Value *cellAt(Ctx &c, const Value *a) {
  auto x = tableAt(c, a[0]);
  int r = x ? place(a[1], x->rows) : -1, k = x ? place(a[2], x->cols) : -1;
  return r < 0 || k < 0 ? nullptr : &x->at(r, k);
}
bool roomFor(const Table &x, int rows, int cols) { return qint64(x.rows + rows) * (x.cols + cols) <= Table::limit; }
void insertRow(Table &x, int at) {
  if (!roomFor(x, 1, 0) || x.rows >= Table::limit)
    return;
  x.cells.insert(x.cells.begin() + qint64(at) * x.cols, size_t(x.cols), Value(QString()));
  ++x.rows;
}
void insertColumn(Table &x, int at) {
  if (!roomFor(x, 0, 1) || x.cols >= Table::limit)
    return;
  std::vector<Value> next;
  next.reserve(size_t(x.rows) * size_t(x.cols + 1));
  for (int r = 0; r < x.rows; ++r)
    for (int c = 0; c <= x.cols; ++c)
      next.push_back(c == at ? Value(QString()) : std::move(x.at(r, c - (c > at))));
  x.cells = std::move(next);
  ++x.cols;
}
void removeRow(Table &x, int at) {
  auto from = x.cells.begin() + qint64(at) * x.cols;
  x.cells.erase(from, from + x.cols);
  --x.rows;
}
void removeColumn(Table &x, int at) {
  std::vector<Value> next;
  next.reserve(size_t(x.rows) * size_t(x.cols - 1));
  for (int r = 0; r < x.rows; ++r)
    for (int c = 0; c < x.cols; ++c)
      if (c != at)
        next.push_back(std::move(x.at(r, c)));
  x.cells = std::move(next);
  --x.cols;
}
void sortRows(Table &x, int by, bool down) {
  std::vector<int> order(size_t(x.rows));
  std::iota(order.begin(), order.end(), 0);
  // A sort key per row keeps the comparison consistent for mixed cells:
  // numbers first, then text.
  struct Key {
    bool text;
    double n;
    QString s;
  };
  std::vector<Key> keys;
  for (int r = 0; r < x.rows; ++r) {
    auto &v = x.at(r, by);
    double n = v.jsNum();
    bool text = std::isnan(n) || v.isBlank();
    keys.push_back({text, text ? 0 : n, text ? v.str().toLower() : QString()});
  }
  auto less = [&](int i, int k) {
    auto &a = keys[size_t(i)], &b = keys[size_t(k)];
    return a.text != b.text ? b.text : a.text ? a.s < b.s : a.n < b.n;
  };
  std::stable_sort(order.begin(), order.end(), [&](int i, int k) { return down ? less(k, i) : less(i, k); });
  std::vector<Value> next;
  next.reserve(x.cells.size());
  for (int r : order)
    for (int c = 0; c < x.cols; ++c)
      next.push_back(std::move(x.at(r, c)));
  x.cells = std::move(next);
}
List *listAt(Ctx &c, const Value &slot) {
  int i = int(slot.num());
  auto &all = i < 0 ? c.vm.stageTarget().lists : c.t.lists;
  size_t k = size_t(i < 0 ? -1 - i : i);
  return k < all.size() ? all[k].get() : nullptr;
}
} // namespace

#define DO [](Ctx & c, Value * a) -> Value
void addTablePrimitives(QHash<QString, PrimDef> &t) {
  t["table_contents"] = {DO { auto x = tableAt(c, a[0]); return x ? x->csv() : QString(); }, {"TABLE"}};
  t["table_set"] = {DO { if (auto v = cellAt(c, a)) *v = a[3]; return {}; }, {"TABLE", "ROW", "COLUMN", "VALUE"}};
  t["table_change"] = {DO { if (auto v = cellAt(c, a)) *v = Value(v->num() + a[3].num()); return {}; }, {"TABLE", "ROW", "COLUMN", "VALUE"}};
  t["table_get"] = {DO { auto v = cellAt(c, a); return v ? *v : Value(QString()); }, {"TABLE", "ROW", "COLUMN"}};
  t["table_addrow"] = {DO { if (auto x = tableAt(c, a[0])) insertRow(*x, x->rows); return {}; }, {"TABLE"}};
  t["table_addcolumn"] = {DO { if (auto x = tableAt(c, a[0])) insertColumn(*x, x->cols); return {}; }, {"TABLE"}};
  t["table_insertrow"] = {DO {
      auto x = tableAt(c, a[0]);
      if (int i = x ? place(a[1], x->rows + 1) : -1; i >= 0)
        insertRow(*x, i);
      return {};
    }, {"TABLE", "ROW"}};
  t["table_insertcolumn"] = {DO {
      auto x = tableAt(c, a[0]);
      if (int i = x ? place(a[1], x->cols + 1) : -1; i >= 0)
        insertColumn(*x, i);
      return {};
    }, {"TABLE", "COLUMN"}};
  t["table_deleterow"] = {DO {
      auto x = tableAt(c, a[0]);
      if (int i = x ? place(a[1], x->rows) : -1; i >= 0)
        removeRow(*x, i);
      return {};
    }, {"TABLE", "ROW"}};
  t["table_deletecolumn"] = {DO {
      auto x = tableAt(c, a[0]);
      if (int i = x ? place(a[1], x->cols) : -1; i >= 0)
        removeColumn(*x, i);
      return {};
    }, {"TABLE", "COLUMN"}};
  t["table_resize"] = {DO {
      if (auto x = tableAt(c, a[0]))
        x->resize(int(qBound(0., a[1].num(), double(Table::limit))), int(qBound(0., a[2].num(), double(Table::limit))));
      return {};
    }, {"TABLE", "ROWS", "COLUMNS"}};
  t["table_fill"] = {DO { if (auto x = tableAt(c, a[0])) std::fill(x->cells.begin(), x->cells.end(), a[1]); return {}; }, {"TABLE", "VALUE"}};
  t["table_sort"] = {DO {
      auto x = tableAt(c, a[0]);
      if (int i = x ? place(a[1], x->cols) : -1; i >= 0)
        sortRows(*x, i, a[2].str() == "descending");
      return {};
    }, {"TABLE", "COLUMN", "ORDER"}};
  t["table_rows"] = {DO { auto x = tableAt(c, a[0]); return x ? x->rows : 0; }, {"TABLE"}};
  t["table_columns"] = {DO { auto x = tableAt(c, a[0]); return x ? x->cols : 0; }, {"TABLE"}};
  t["table_find"] = {DO {
      auto x = tableAt(c, a[0]);
      if (int i = x ? place(a[2], x->cols) : -1; i >= 0)
        for (int r = 0; r < x->rows; ++r)
          if (Value::compare(x->at(r, i), a[1]) == 0)
            return r + 1;
      return 0;
    }, {"TABLE", "VALUE", "COLUMN"}};
  t["table_contains"] = {DO {
      auto x = tableAt(c, a[0]);
      return x && std::any_of(x->cells.begin(), x->cells.end(), [&](auto &v) { return Value::compare(v, a[1]) == 0; });
    }, {"TABLE", "VALUE"}};
  t["table_rowtolist"] = {DO {
      auto x = tableAt(c, a[0]);
      auto l = listAt(c, a[2]);
      if (int r = x ? place(a[1], x->rows) : -1; r >= 0 && l) {
        l->items.assign(x->cells.begin() + qint64(r) * x->cols, x->cells.begin() + qint64(r + 1) * x->cols);
        ++l->revision;
      }
      return {};
    }, {"TABLE", "ROW", "LIST"}};
  t["table_listtorow"] = {DO {
      auto x = tableAt(c, a[0]);
      auto l = listAt(c, a[2]);
      if (int r = x ? place(a[1], x->rows) : -1; r >= 0 && l)
        for (int k = 0; k < x->cols; ++k)
          x->at(r, k) = k < int(l->items.size()) ? l->items[size_t(k)] : Value(QString());
      return {};
    }, {"TABLE", "ROW", "LIST"}};
  t["table_text"] = {DO {
      auto x = tableAt(c, a[0]);
      return !x ? QString() : a[1].str() == "JSON" ? QString::fromUtf8(QJsonDocument(x->json()).toJson(QJsonDocument::Compact)) : x->csv();
    }, {"TABLE", "FORMAT"}};
  t["table_load"] = {DO { if (auto x = tableAt(c, a[0])) x->load(a[1].str()); return {}; }, {"TABLE", "TEXT"}};
  t["table_arrange"] = {DO {
      auto x = tableAt(c, a[0]);
      if (!x)
        return {};
      bool mix = a[1].str() == "shuffle";
      for (int r = mix ? x->rows - 1 : x->rows / 2 - 1; r >= 0; --r)
        if (int o = mix ? QRandomGenerator::global()->bounded(r + 1) : x->rows - 1 - r; o != r)
          for (int k = 0; k < x->cols; ++k)
            std::swap(x->at(r, k), x->at(o, k));
      return {};
    }, {"TABLE", "HOW"}};
  t["table_swaprows"] = {DO {
      auto x = tableAt(c, a[0]);
      int r = x ? place(a[1], x->rows) : -1, o = x ? place(a[2], x->rows) : -1;
      if (r >= 0 && o >= 0 && r != o)
        for (int k = 0; k < x->cols; ++k)
          std::swap(x->at(r, k), x->at(o, k));
      return {};
    }, {"TABLE", "ROW", "OTHER"}};
  t["table_replace"] = {DO {
      if (auto x = tableAt(c, a[0]))
        for (auto &v : x->cells)
          if (Value::compare(v, a[1]) == 0)
            v = a[2];
      return {};
    }, {"TABLE", "VALUE", "NEW"}};
  t["table_clear"] = {DO { if (auto x = tableAt(c, a[0])) x->resize(0, x->cols); return {}; }, {"TABLE"}};
  t["table_copy"] = {DO {
      auto x = tableAt(c, a[0]), from = tableAt(c, a[1]);
      if (x && from && x != from) {
        x->rows = from->rows;
        x->cols = from->cols;
        x->cells = from->cells;
      }
      return {};
    }, {"TABLE", "FROM"}};
  t["table_count"] = {DO {
      auto x = tableAt(c, a[0]);
      return x ? int(std::count_if(x->cells.begin(), x->cells.end(), [&](auto &v) { return Value::compare(v, a[1]) == 0; })) : 0;
    }, {"TABLE", "VALUE"}};
  // The first row can hold the names of the columns.
  t["table_header"] = {DO {
      auto x = tableAt(c, a[0]);
      for (int k = 0; x && x->rows && k < x->cols; ++k)
        if (Value::compare(x->at(0, k), a[1]) == 0)
          return k + 1;
      return 0;
    }, {"TABLE", "NAME"}};
  t["table_lookup"] = {DO {
      auto x = tableAt(c, a[0]);
      if (int r = x ? place(a[1], x->rows) : -1; r >= 0)
        for (int k = 0; k < x->cols; ++k)
          if (Value::compare(x->at(0, k), a[2]) == 0)
            return x->at(r, k);
      return QString();
    }, {"TABLE", "ROW", "NAME"}};
  t["table_math"] = {DO {
      auto x = tableAt(c, a[0]);
      int k = x ? place(a[1], x->cols) : -1, n = 0;
      double sum = 0, low = 0, high = 0;
      for (int r = 0; k >= 0 && r < x->rows; ++r) {
        auto &v = x->at(r, k);
        double d = v.jsNum();
        if (std::isnan(d) || v.isBlank())
          continue; // names and empty cells
        low = n ? qMin(low, d) : d;
        high = n ? qMax(high, d) : d;
        sum += d;
        ++n;
      }
      auto how = a[2].str();
      return how == "sum" ? sum : how == "smallest" ? low : how == "largest" ? high : n ? sum / n : 0;
    }, {"TABLE", "COLUMN", "HOW"}};
  t["table_empty"] = {DO {
      auto x = tableAt(c, a[0]);
      return !x || std::all_of(x->cells.begin(), x->cells.end(), [](auto &v) { return v.str().isEmpty(); });
    }, {"TABLE"}};
  t["table_columntolist"] = {DO {
      auto x = tableAt(c, a[0]);
      auto l = listAt(c, a[2]);
      if (int k = x ? place(a[1], x->cols) : -1; k >= 0 && l) {
        l->items.clear();
        for (int r = 0; r < x->rows; ++r)
          l->items.push_back(x->at(r, k));
        ++l->revision;
      }
      return {};
    }, {"TABLE", "COLUMN", "LIST"}};
  t["table_listtocolumn"] = {DO {
      auto x = tableAt(c, a[0]);
      auto l = listAt(c, a[2]);
      if (int k = x ? place(a[1], x->cols) : -1; k >= 0 && l)
        for (int r = 0; r < x->rows; ++r)
          x->at(r, k) = r < int(l->items.size()) ? l->items[size_t(r)] : Value(QString());
      return {};
    }, {"TABLE", "COLUMN", "LIST"}};
  t["table_show"] = {DO { c.vm.showMonitor(a[0].str(), true); return {}; }, {"#id"}};
  t["table_hide"] = {DO { c.vm.showMonitor(a[0].str(), false); return {}; }, {"#id"}};
}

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
  button(T("Add row"), [&] { insertRow(x, grid->currentRow() < 0 ? x.rows : grid->currentRow() + 1); });
  button(T("Add column"), [&] {
    if (!x.rows && x.cols < Table::limit)
      ++x.cols;
    else
      insertColumn(x, grid->currentColumn() < 0 ? x.cols : grid->currentColumn() + 1);
  });
  button(T("Delete row"), [&] {
    if (x.rows)
      removeRow(x, grid->currentRow() < 0 ? x.rows - 1 : grid->currentRow());
  });
  button(T("Delete column"), [&] {
    if (x.cols)
      removeColumn(x, grid->currentColumn() < 0 ? x.cols - 1 : grid->currentColumn());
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
