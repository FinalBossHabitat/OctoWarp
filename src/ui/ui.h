#pragma once
#include <array>
#include "base/lang.h"
#include <QtWidgets>

struct Theme {
  bool dark = true;
  QColor accent, menuBar, back, panel, panelAlt, border, text, input, workspace,
      toolbox, toolboxSelected, toolboxText, grid, scrollbar;
};
const Theme &theme();
void setTheme(bool dark, QColor accent);
QString styleSheet();
double fittingScale(QSize screen); // makes the window look alike on every screen
QString programPath(); // the file that starts OctoWarp
// How far a turn of the wheel or a move on a touchpad scrolls, in pixels.
QPointF wheelPixels(const QWheelEvent *e);
void setWheelSpeed(double times);
double wheelSpeed();
QFont blockFont(double px, int weight = QFont::Medium);
// Icons are drawn from small path descriptions so they follow the theme.
QPixmap gradientSample(int kind, QColor a, QColor b, QSize size);
QPixmap colorSample(QColor c, QSize size, bool none = false); // for buttons
QIcon icon(const QString &name, QColor color = {}, int size = 24);
void drawIcon(QPainter &p, const QString &name, const QRectF &r, QColor color);

// Tool buttons without their labels, for rows that would not fit otherwise.
void compactTools(QWidget *of, bool on);
// Marks something that people can hide, and hides it if they did.
void makePiece(QWidget *w, const QString &piece);
// Pieces of a row can change places. Others have a number as their key.
void putInRow(QWidget *w, const QString &row, const QString &key);
// Sorts what is in a finished layout.
void orderLayout(QLayout *l, const QString &row);
// Marks something that can be dragged to other places inside of an area.
void makeMovable(QWidget *w, const QString &piece, QWidget *area);
// Places widgets next to each other and continues in another row when full.
class FlowLayout : public QLayout {
public:
  explicit FlowLayout(QWidget *parent = nullptr, int gap = 4);
  ~FlowLayout() override;
  void addItem(QLayoutItem *i) override { items << i; }
  int count() const override { return int(items.size()); }
  QLayoutItem *itemAt(int i) const override { return items.value(i); }
  QLayoutItem *takeAt(int i) override { return i >= 0 && i < items.size() ? items.takeAt(i) : nullptr; }
  Qt::Orientations expandingDirections() const override { return {}; }
  bool hasHeightForWidth() const override { return true; }
  int heightForWidth(int w) const override { return place(QRect(0, 0, w, 0), false); }
  QSize sizeHint() const override;
  QSize minimumSize() const override;
  void setGeometry(const QRect &r) override;

private:
  int place(const QRect &r, bool move) const;
  QList<QLayoutItem *> items;
  int gap;
};
QPushButton *flatButton(const QString &iconName, const QString &tip, int size = 32,
                        QColor color = {});

// The arrow keys change the number in a field, by as much as the addon says.
void stepNumbers(QLineEdit *field, bool positive = false, bool whole = false, std::function<void()> stepped = {});

// The round red "add" button with a menu that slides out on hover.
class AddButton : public QToolButton {
  Q_OBJECT
public:
  AddButton(const QString &iconName, QWidget *parent);
  void setGlyph(const QString &iconName) { name = iconName; update(); }
  void addChoice(const QString &iconName, const QString &label,
                 std::function<void()> fn);
  void place();
  ~AddButton() override;

protected:
  void enterEvent(QEnterEvent *e) override;
  void leaveEvent(QEvent *e) override;
  void paintEvent(QPaintEvent *e) override;
  bool eventFilter(QObject *o, QEvent *e) override;

private:
  void openTray();
  void buildTray();
  QString name;
  QPointer<QWidget> tray;
  QTimer closer;
  struct Choice {
    QString icon, label;
    std::function<void()> fn;
  };
  QVector<Choice> choices;
};

// Sliders for a colour in one of three systems, with opacity, a hex field, an
// eyedropper and the colours used last.
class ColorPicker : public QFrame {
  Q_OBJECT
public:
  explicit ColorPicker(QWidget *parent = nullptr);
  void open(QColor c, const QPoint &global, bool allowNone = false, bool allowAlpha = false);
  // Two colors and how they blend: 0 solid, 1 across, 2 down, 3 from the center.
  void openPair(int kind, QColor a, QColor b, const QPoint &global);
  std::function<QColor(QPoint)> sampler; // global position to colour

signals:
  void picked(QColor c);
  void pairPicked(int kind, QColor a, QColor b);

protected:
  void paintEvent(QPaintEvent *) override;
  void mousePressEvent(QMouseEvent *e) override;
  void mouseMoveEvent(QMouseEvent *e) override;
  void mouseReleaseEvent(QMouseEvent *) override;
  void keyPressEvent(QKeyEvent *e) override;
  void hideEvent(QHideEvent *) override;

private:
  enum System { Hsb, Rgb, Okhsl };
  void apply(QPoint p, bool oneWay = false);
  QColor mixed(const std::array<double, 3> &v) const; // without opacity
  QColor color() const;
  void take(QColor c);
  void changed();
  void show_(); // values into the fields
  int rows() const { return alpha ? 4 : 3; }
  // A square for two of the values, instead of a slider for each.
  bool flat() const { return square && system != Rgb; }
  int rowTop(int i) const { return head() + 46 + i * 46 + (flat() && i > 2 ? 54 : 0); }
  QRect squareAt() const { return {14, rowTop(1) + 4, 178, 136}; }
  int head() const { return !pairs ? 0 : kind ? 92 : 48; }
  int below() const { return head() + 46 + rows() * 46 + (flat() ? 54 : 0); }
  QRect sideAt(int i) const { return {i ? 165 : 55, 52, 50, 30}; }
  void start(QColor c, const QPoint &global, bool allowNone, bool allowAlpha);
  void arrange();
  void tell();
  void setSide(int i);
  QRect recentAt(int i) const { return {14 + i * 25, below() + 48, 20, 20}; }
  std::array<double, 3> value{0, 1, 1};
  double opacity = 1;
  int system = Hsb, active = -1;
  bool square = false;
  std::array<double, 3> pressed{}; // the values when the mouse went down
  bool none = false, sampling = false, alpha = false, used = false;
  QColor before;
  bool pairs = false;
  int kind = 0, side = 0;
  std::array<QColor, 2> two;
  std::array<QToolButton *, 4> kinds{};
  QToolButton *swap = nullptr;
  QPoint anchor;
  QLineEdit *hex = nullptr;
  std::array<QSpinBox *, 4> fields{};
  std::array<QToolButton *, 3> systems{};
  QToolButton *dropper = nullptr, *clear = nullptr;
  QStringList recent;
};

class Modal : public QDialog {
public:
  Modal(QWidget *parent, const QString &title, QSize size = {500, 0});
  QVBoxLayout *body;
  QDialogButtonBox *buttons(const QString &ok = "OK");

protected:
  void showEvent(QShowEvent *e) override;
};
QString askText(QWidget *parent, const QString &title, const QString &label,
                const QString &value = {}, bool *ok = nullptr);
