#pragma once
#include "lang.h"
#include <QtWidgets>

struct Theme {
  bool dark = true;
  QColor accent, menuBar, back, panel, panelAlt, border, text, input, workspace,
      toolbox, toolboxSelected, toolboxText, grid, scrollbar;
};
const Theme &theme();
void setTheme(bool dark, QColor accent);
QString styleSheet();
QFont blockFont(double px, int weight = QFont::Medium);
// Icons are drawn from small path descriptions so they follow the theme.
QIcon icon(const QString &name, QColor color = {}, int size = 24);
void drawIcon(QPainter &p, const QString &name, const QRectF &r, QColor color);

// Tool buttons without their labels, for rows that would not fit otherwise.
void compactTools(QWidget *of, bool on);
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

// Colour, saturation and brightness sliders with an eyedropper.
class ColorPicker : public QFrame {
  Q_OBJECT
public:
  explicit ColorPicker(QWidget *parent = nullptr);
  void open(QColor c, const QPoint &global, bool allowNone = false);
  std::function<QColor(QPoint)> sampler; // global position to colour

signals:
  void picked(QColor c);

protected:
  void paintEvent(QPaintEvent *) override;
  void mousePressEvent(QMouseEvent *e) override;
  void mouseMoveEvent(QMouseEvent *e) override;
  void mouseReleaseEvent(QMouseEvent *) override;
  void keyPressEvent(QKeyEvent *e) override;

private:
  void apply(QPoint p);
  QColor color() const { return QColor::fromHsvF(h, s, v); }
  float h = 0, s = 1, v = 1;
  int active = -1;
  bool none = false, sampling = false;
  QLineEdit *hex = nullptr;
  void showHex();
};

class Modal : public QDialog {
public:
  Modal(QWidget *parent, const QString &title, QSize size = {500, 0});
  QVBoxLayout *body;
  QDialogButtonBox *buttons(const QString &ok = "OK");
};
QString askText(QWidget *parent, const QString &title, const QString &label,
                const QString &value = {}, bool *ok = nullptr);
