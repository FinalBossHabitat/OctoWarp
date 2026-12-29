#pragma once
#include "ui/ui.h"
#include "runtime/vm.h"

class GpuStage;

// The file dialogs for tables, see tableeditor.cpp.
bool importTable(QWidget *parent, Table &table);
bool exportTable(QWidget *parent, const Table &table);

// Draws the running project, its monitors and the question box.
class StageView : public QWidget {
  Q_OBJECT
public:
  StageView(VM &vm, QWidget *parent = nullptr);
  void refresh();
  void redraw();
  void setEditing(bool on) { editing = on; }
  bool canDrag = true; // sprites follow the mouse in the editor
  double lerp = 1;
  QColor pickColor(QPoint global);
  QImage picture(QSize size); // all that is seen, for videos
  bool pointer = false; // shown while a gamepad moves it
  void useGpu(bool on, bool smoothEdges = false); // falls back to the processor
  QString card() const; // the graphics card in use, or nothing

signals:
  void targetMoved(int uid);
  void targetClicked(int uid);
  void monitorEdited();

protected:
  void paintEvent(QPaintEvent *) override;
  void resizeEvent(QResizeEvent *) override;
  void mousePressEvent(QMouseEvent *e) override;
  void mouseMoveEvent(QMouseEvent *e) override;
  void mouseReleaseEvent(QMouseEvent *e) override;
  void mouseDoubleClickEvent(QMouseEvent *e) override;
  void wheelEvent(QWheelEvent *e) override;
  void contextMenuEvent(QContextMenuEvent *e) override;

private:
  struct Box {
    QRectF outer, value, slider, plus, grip;
    QString label, text;
    QColor color;
    bool ok = true;
  };
  static constexpr double rowHeight = 22;
  struct Grid {
    QRectF cells;
    double width; // of a column
  };
  Grid grid(const Monitor &m);
  double scale() const;
  QPointF origin() const;
  QPointF toStage(QPointF p) const; // top-left based stage pixels
  Box measure(const Monitor &m);
  void drawMonitor(QPainter &p, Monitor &m);
  void drawBubble(QPainter &p, Target &t);
  Monitor *monitorAt(QPointF p);
  void slide(Monitor &m, double x);
  void editRow(Monitor &m, int row);
  void editCell(const QString &id, int row, int column);
  void drawTable(QPainter &p, Monitor &m, const Box &b);
  static bool sizable(const Monitor &m) { return m.mode() == "list" || m.mode() == "table"; }

  void paintAbove(QPainter &p, bool corners); // bubbles and monitors
  void drawAbove(QPainter &p);                // the same in stage pixels
  bool filming = false;

  VM &vm;
  GpuStage *gpu = nullptr;
  bool editing = true;
  QWidget *ask;
  QLabel *askLabel;
  QLineEdit *askEdit;
  bool asked = false;
  Target *dragging = nullptr;
  bool moved = false;
  QPointF pressAt, grab;
  QString dragMonitor;
  bool sliding = false, sizing = false;
  QPointer<QLineEdit> rowEdit;
};
