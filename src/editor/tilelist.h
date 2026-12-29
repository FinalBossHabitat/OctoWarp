#pragma once
#include "ui/ui.h"
#include <functional>

// A flow of selectable tiles: sprites, costumes, sounds, backpack, libraries.
class TileList : public QWidget {
  Q_OBJECT
public:
  struct Tile {
    QString name, detail;
    QPixmap art;
    bool number = false;
    std::function<void(Tile &)> fill = {}; // makes the rest once the tile is seen
  };
  explicit TileList(QSize tile, QWidget *parent = nullptr);
  void setTiles(const QVector<Tile> &t, int selected = -1);
  int tileAt(QPoint p) const;
  QString folderAt(QPoint p) const;
  bool folders = false; // names such as "group//item" form folders
  QStringList folderNames() const;
  void setFilter(const QString &words); // shows only the tiles with this in their name
  // A field for that, which comes when there are many tiles. Its place is up to the caller.
  QLineEdit *addSearch();
  void setSearchName(const QString &name);
  QLineEdit *search = nullptr;
  QVector<Tile> tiles;
  int selected = -1;
  bool canRemove = true, canMove = true, glow = false;
  int marked = -1;
  bool hasHeightForWidth() const override { return true; }
  int heightForWidth(int w) const override;
  QSize sizeHint() const override { return {tile.width(), heightForWidth(width())}; }

signals:
  void picked(int index);
  void activated(int index);
  void removeWanted(int index);
  void moved(int from, int to);
  void droppedOutside(int index, QPoint global);
  void menuWanted(int index, QPoint global);
  void folderWanted(int index, QString folder);

protected:
  void paintEvent(QPaintEvent *) override;
  void resizeEvent(QResizeEvent *) override;
  void mousePressEvent(QMouseEvent *e) override;
  void mouseMoveEvent(QMouseEvent *e) override;
  void mouseReleaseEvent(QMouseEvent *e) override;
  void mouseDoubleClickEvent(QMouseEvent *e) override;
  void contextMenuEvent(QContextMenuEvent *e) override;
  void leaveEvent(QEvent *) override;
  void keyPressEvent(QKeyEvent *e) override;

private:
  int columns(int w) const;
  struct Cell {
    int tile = -1;
    QString folder;
    int count = 0;
  };
  void arrange();
  void showSearch();
  QRect cellRect(int cell) const;
  QRect rectOf(int i) const;
  QVector<Cell> cells;
  QVector<int> where; // cell of each tile, -1 inside a closed folder
  QSet<QString> open;
  QString filter;
  QString pressedFolder;
  QRect bin(int i) const;
  QSize tile;
  int hover = -1, pressed = -1;
  QPoint pressAt, dragAt;
  bool dragging = false;
};

// Shows a widget in a scroll area without the background of its palette.
void fillArea(QScrollArea *area, QWidget *w);
