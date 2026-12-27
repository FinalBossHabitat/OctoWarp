#include "ui.h"
#include "okhsl.h"
#include "addons.h"
#include <QSvgRenderer>

static Theme current;
const Theme &theme() { return current; }
void setTheme(bool dark, QColor accent) {
  auto &t = current;
  t.dark = dark;
  t.accent = accent;
  if (dark) {
    t.menuBar = "#333333";
    t.back = "#111111";
    t.panel = "#1e1e1e";
    t.panelAlt = "#111111";
    t.border = QColor(255, 255, 255, 38);
    t.text = "#eeeeee";
    t.input = "#1e1e1e";
    t.workspace = "#1e1e1e";
    t.toolbox = "#111111";
    t.toolboxSelected = "#1e1e1e";
    t.toolboxText = "#cccccc";
    t.grid = "#484848";
    t.scrollbar = "#666666";
  } else {
    t.menuBar = accent;
    t.back = "#e5f0ff";
    t.panel = "#ffffff";
    t.panelAlt = "#ffffff";
    t.border = QColor(0, 0, 0, 38);
    t.text = "#575e75";
    t.input = "#ffffff";
    t.workspace = "#f9f9f9";
    t.toolbox = "#ffffff";
    t.toolboxSelected = "#e9eef2";
    t.toolboxText = "#575e75";
    t.grid = "#dddddd";
    t.scrollbar = "#cecdce";
  }
}
QFont blockFont(double px, int weight) {
  static const QString family = [] {
    for (auto f : {"Noto Sans", "Segoe UI", "Helvetica Neue", "Helvetica", "Arial"})
      if (QFontDatabase::hasFamily(f))
        return QString(f);
    return QApplication::font().family();
  }();
  QFont f(family);
  f.setPixelSize(qMax(1, int(px + .5)));
  f.setWeight(QFont::Weight(weight));
  f.setHintingPreference(QFont::PreferNoHinting);
  return f;
}
double fittingScale(QSize screen) {
  if (screen.isEmpty())
    return 1.2;
  double s = qMin(screen.width() / 1600., screen.height() / 900.);
  return qBound(1., std::round(s * 20) / 20, 3.);
}
QString programPath() {
  // The program inside an AppImage is gone once the AppImage ends.
  auto image = qEnvironmentVariable("APPIMAGE");
  return !image.isEmpty() && QCoreApplication::applicationDirPath().startsWith(qEnvironmentVariable("APPDIR", "/dev/null")) ? image : QCoreApplication::applicationFilePath();
}
static double speed = 1;
double wheelSpeed() { return speed; }
void setWheelSpeed(double times) {
  speed = times;
  // Lists and windows follow this setting of Qt.
  QApplication::setWheelScrollLines(qMax(1, int(std::round(9 * times))));
}
QPointF wheelPixels(const QWheelEvent *e) {
  return (e->pixelDelta().isNull() ? QPointF(e->angleDelta()) * 2.2 : QPointF(e->pixelDelta()) * 2.6) * speed;
}
QString styleSheet() {
  auto &t = current;
  auto css = [](QColor c) {
    return QString("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue())
        .arg(c.alphaF());
  };
  QString s = R"(
* { font-size:12px; }
QWidget { color:@text; }
QMainWindow, QWidget#body, QDialog { background:@back; }
QWidget#menubar { background:@menubar; }
QWidget#menubar QPushButton { background:transparent; color:white; border:0; font-weight:bold; padding:0 10px; border-radius:0; }
QWidget#menubar QPushButton:hover, QWidget#menubar QPushButton:pressed, QWidget#menubar QPushButton:open { background:@menuhover; }
QWidget#menubar QPushButton::menu-indicator { width:0; }
QWidget#menubar QLineEdit { background:@titleback; color:white; border:1px dashed rgba(255,255,255,0.35); border-radius:4px; padding:0 8px; font-weight:bold; font-size:13px; }
QWidget#menubar QLineEdit:focus { border:1px solid white; }
QMenu { background:@menubar; color:white; border:1px solid @border; padding:4px 0; border-radius:0; }
QMenu::item { padding:8px 26px 8px 12px; font-weight:bold; }
QMenu::item:selected { background:@menuhover; }
QMenu::item:disabled { color:rgba(255,255,255,0.45); }
QMenu::separator { height:1px; background:rgba(255,255,255,0.2); margin:3px 0; }
QMenu::icon { padding-left:8px; }
QFrame#panel { background:@panel; border:1px solid @border; border-radius:8px; }
QFrame#panelAlt { background:@alt; border:1px solid @border; border-radius:8px; }
QLabel { background:transparent; }
QLabel#head { font-weight:bold; font-size:11px; }
QLineEdit, QSpinBox, QComboBox { background:@input; color:@text; border:1px solid @border; border-radius:16px; padding:0 12px; min-height:30px; font-weight:bold; selection-background-color:@accent; }
QLineEdit:focus, QSpinBox:focus, QComboBox:focus { border:1px solid @accent; }
QLineEdit#find { border-radius:4px; font-weight:normal; min-height:22px; padding:0 6px; }
QComboBox::drop-down { border:0; width:26px; }
QComboBox::down-arrow { image:url(:/down.svg); width:12px; height:12px; margin-right:8px; }
QComboBox QAbstractItemView { background:@panel; color:@text; border:1px solid @border; selection-background-color:@accent; }
QPlainTextEdit, QTextEdit { background:@input; color:@text; border:1px solid @border; border-radius:6px; selection-background-color:@accent; }
QPushButton { background:transparent; border:1px solid @border; border-radius:4px; padding:6px 12px; font-weight:bold; }
QPushButton:hover { background:@soft; }
QPushButton:checked { background:@soft; }
QPushButton:disabled { color:@faint; }
QPushButton#flat { border:0; padding:0; }
QPushButton#primary, QPushButton:default { background:@accent; color:white; border:1px solid @accent; }
QPushButton#primary:hover { background:@accentdark; }
QToolButton { background:transparent; border:0; border-radius:4px; font-size:11px; padding:2px; }
QToolButton:hover { background:@soft; }
QToolButton:checked { background:@accent; color:white; }
QToolButton:disabled { color:@faint; }
QToolButton#toolMenu { font-size:12px; font-weight:bold; padding:6px 8px; }
QToolButton::menu-indicator { image:none; }
QListWidget { background:transparent; border:0; outline:0; }
QTreeWidget#layers { background:@input; color:@text; border:1px solid @border; border-radius:6px; outline:0; }
QTreeWidget#layers::item { height:28px; border:0; }
QTreeWidget#layers::item:hover { background:@soft; }
QTreeWidget#layers::item:selected { background:@accent; color:white; }
QTreeWidget#layers QLineEdit { border-radius:4px; min-height:0; padding:0 4px; }
QTableWidget { background:@input; color:@text; border:1px solid @border; border-radius:4px; gridline-color:@border; outline:0; selection-background-color:@soft; selection-color:@text; }
QTableWidget QLineEdit { border-radius:0; min-height:0; padding:0 3px; }
QHeaderView { background:transparent; }
QHeaderView::section, QTableCornerButton::section { background:@panel; color:@text; border:0; border-right:1px solid @border; border-bottom:1px solid @border; padding:4px 8px; }
QTabBar { background:transparent; }
QScrollArea { background:transparent; border:0; }
QPushButton#flat:checked { background:@soft; }
QScrollBar { background:transparent; border:0; margin:0; }
QScrollBar:vertical { width:10px; } QScrollBar:horizontal { height:10px; }
QScrollBar::handle { background:@scroll; border-radius:4px; margin:1px; min-height:24px; min-width:24px; }
QScrollBar::add-line, QScrollBar::sub-line { width:0; height:0; }
QScrollBar::add-page, QScrollBar::sub-page { background:none; }
QSlider::groove:horizontal { height:4px; background:@border; border-radius:2px; }
QSlider::sub-page:horizontal { background:@accent; border-radius:2px; }
QSlider::handle:horizontal { width:12px; margin:-4px 0; background:white; border:1px solid @border; border-radius:6px; }
QCheckBox { spacing:9px; font-size:14px; padding:6px 2px; }
QCheckBox::indicator { width:16px; height:16px; border:1px solid @border; border-radius:4px; background:@input; }
QCheckBox::indicator:checked { background:@accent; border:1px solid @accent; image:url(:/check.svg); }
QToolTip { color:@text; background:@panel; border:1px solid @border; padding:3px; }
QLabel#modalTitle { background:@modalhead; color:white; font-size:16px; font-weight:500; padding:14px; }
QLabel#section { font-size:16px; font-weight:bold; padding-top:8px; }
QLabel#hint { color:@faint; }
)";
  QColor soft = t.accent, faint = t.text, dark = t.accent.darker(112);
  soft.setAlpha(40);
  faint.setAlpha(120);
  auto put = [&](const char *k, QString v) { s.replace(QLatin1String(k), v); };
  put("@menubar", css(t.menuBar));
  put("@menuhover", t.dark ? "rgba(255,255,255,0.15)" : "rgba(0,0,0,0.15)");
  put("@modalhead", css(t.dark ? t.menuBar : t.accent));
  put("@titleback", t.dark ? "#1e1e1e" : "rgba(255,255,255,0.15)");
  put("@accentdark", css(dark));
  put("@accent", css(t.accent));
  put("@back", css(t.back));
  put("@panel", css(t.panel));
  put("@alt", css(t.panelAlt));
  put("@border", css(t.border));
  put("@text", css(t.text));
  put("@input", css(t.input));
  put("@soft", css(soft));
  put("@faint", css(faint));
  put("@scroll", css(t.scrollbar));
  return s;
}

void drawIcon(QPainter &p, const QString &name, const QRectF &r, QColor color) {
  // F fills with the colour, S strokes with it; otherwise raw SVG.
  static const QHash<QString, QString> art = {
      {"flag", "<path fill='#4cbf56' stroke='#45993d' stroke-width='1.2' stroke-linejoin='round' stroke-linecap='round' d='M4 22V3.5c3-2 6-2 9 0s5 1.700 7.500 0V14.500c-3 2-5.500 1.800-8 0S7 13 4 14.500'/>"},
      {"stop", "<path fill='#ec5959' stroke='#b84848' stroke-width='1' d='M8 2h8l6 6v8l-6 6H8l-6-6V8z'/>"},
      {"pause", "<path fill='#ffae00' d='M4 2h5.500v20H4zM14.500 2H20v20h-5.500z'/>"},
      {"resume", "<path fill='#ffae00' d='M5 2l16 10L5 22z'/>"},
      {"turbo", "<path fill='#ffab19' stroke='#cf8b17' d='M13 1L4 14h6l-1 9 10-14h-7z'/>"},
      {"gear", "<path F fill-rule='evenodd' d='M10 1h4l.700 3 2 .900L19.400 3.200l2.300 3.200-1.900 2.200.400 2.300 2.800 1v3l-2.900.900-1 2 1.500 2.600-2.700 2.400-2.500-1.600-2.100.600L12.500 23h-3l-.900-3-2-1-2.700 1.300-2.200-2.900 1.700-2.300-.500-2.200L0 11.500l.500-3 2.900-.500 1.100-1.900L3.300 3.300 6 1.200l2.300 1.700zM12 8a4 4 0 100 8 4 4 0 000-8z'/>"},
      {"file", "<path F fill-rule='evenodd' d='M5 2h11l4 4v11l-5 5H5a2 2 0 01-2-2V4a2 2 0 012-2zM6.500 6v1.800h8V6zm0 4.500v1.800h10v-1.800zm0 4.500v1.800h5V15z'/>"},
      {"pencil", "<path F d='M2 22l1.500-6.500L16 3l5 5L8.500 20.500zM17.500 1.500a1.500 1.500 0 012 0l3 3a1.500 1.500 0 010 2L21.500 7.500l-5-5z'/>"},
      {"puzzle", "<path F d='M3 8h5a3.300 3.300 0 116 0h5v5a3.300 3.300 0 110 6v3h-5.500a3 3 0 10-5 0H3z'/>"},
      {"advanced", "<path S d='M2 3h20v4H2zM5 7v8M19 7v8M9 7v4M15 7v4M7 11h10v5l-3 5h-4l-3-5z'/>"},
      {"help", "<circle cx='12' cy='12' r='11' F/><path fill='none' stroke='#333' stroke-width='2.600' stroke-linecap='round' d='M8.500 9a3.500 3.500 0 117 0c0 2.500-3.500 2.500-3.500 5'/><circle cx='12' cy='18' r='1.600' fill='#333'/>"},
      {"code", "<path F d='M2 5a1.500 1.500 0 011.500-1.500h3L8 5h4l1.500-1.500h7A1.500 1.500 0 0122 5v4a1.500 1.500 0 01-1.500 1.500h-7L12 12H8L6.500 10.500h-3A1.500 1.500 0 012 9zM2 14a1.500 1.500 0 011.500-1.500h2L7 14h4l1.500-1.500h4A1.500 1.500 0 0118 14v4a1.500 1.500 0 01-1.500 1.500h-4L11 21H7l-1.500-1.500h-2A1.500 1.500 0 012 18z'/>"},
      {"extension", "<path F d='M1 9a1.300 1.300 0 011.300-1.300h2.500L6 9h4l1.200-1.300h5.500A1.300 1.300 0 0118 9v3a1.300 1.300 0 01-1.300 1.300h-5.500L10 14.600H6l-1.200-1.300H2.300A1.300 1.300 0 011 12zM1 17a1.300 1.300 0 011.300-1.300h2.500L6 17h4l1.200-1.300h2.500A1.300 1.300 0 0115 17v3a1.300 1.300 0 01-1.300 1.300h-2.500L10 22.600H6l-1.200-1.300H2.300A1.300 1.300 0 011 20zM19 1h2v2.500h2.500v2H21V8h-2V5.500h-2.500v-2H19z'/>"},
      {"brush", "<path F d='M21.500 2.500c1.200 1.200-6.500 10.500-9.500 13l-3.300-3.300C11.500 9 20.300 1.300 21.500 2.500zM7.500 13.200l3.300 3.300c0 5.500-6 6-9.300 4 2-.700 1.800-2 2.200-3.800.400-1.900 1.900-3.300 3.800-3.500z'/>"},
      {"sound", "<path F d='M2 8.500h4.500L13 3v18l-6.500-5.500H2z'/><path S d='M16 8.500a5 5 0 010 7M18.700 5.500a9 9 0 010 13'/>"},
      {"mute", "<path F d='M2 8.500h4.500L13 3v18l-6.500-5.500H2z'/><path S d='M16.500 9.500l5 5M21.500 9.500l-5 5'/>"},
      {"small", "<path S d='M2 4h20v16H2zM16 4v16M16 9h6'/>"},
      {"large", "<path S d='M2 4h20v16H2z'/><path F d='M12 4h10v9H12zM12 14h10v6H12z' opacity='.75'/>"},
      {"full", "<path S stroke-width='2.400' d='M3 8V3h5M16 3h5v5M21 16v5h-5M8 21H3v-5M4 4l6 6M20 4l-6 6M20 20l-6-6M4 20l6-6'/>"},
      {"unfull", "<path S stroke-width='2.400' d='M9 3v6H3M15 3v6h6M15 21v-6h6M9 21v-6H3'/>"},
      {"eye", "<path F fill-rule='evenodd' d='M12 5c6 0 10 5 11 7-1 2-5 7-11 7S2 14 1 12c1-2 5-7 11-7zm0 2.500a4.500 4.500 0 100 9 4.500 4.500 0 000-9zm0 2a2.500 2.500 0 110 5 2.500 2.500 0 010-5z'/>"},
      {"eyeoff", "<path S d='M2 12c2-3.500 5.500-6 10-6s8 2.500 10 6c-2 3.500-5.500 6-10 6S4 15.500 2 12zM4 20L20 4'/><circle S cx='12' cy='12' r='3'/>"},
      {"x", "<path S d='M2 12h20M6 8l-4 4 4 4M18 8l4 4-4 4'/>"},
      {"y", "<path S d='M12 2v20M8 6l4-4 4 4M8 18l4 4 4-4'/>"},
      {"trash", "<path F fill-rule='evenodd' d='M9 2h6l1 2h5v3H3V4h5zM4.500 8.500h15L18.300 22H5.700zM8.700 12l2 3-2 3h1.800l1.500-2 1.500 2h1.800l-2-3 2-3h-1.800L12 14l-1.500-2z'/>"},
      {"sprite", "<path F fill-rule='evenodd' d='M4 5l4 3h8l4-3v13l-4 4H8l-4-4zM8.500 12v3h1.800v-3zm5.200 0v3h1.800v-3zM10 17.500l2 1.500 2-1.500z'/><path F d='M20.500 0h2v2.500H25v2h-2.500V7h-2V4.500H18v-2h2.500z' transform='translate(-1 0)'/>"},
      {"backdrop", "<path F fill-rule='evenodd' d='M2 5h14v3h3v3h3v11H2zm3 13h14l-4.500-6-3.500 4-2-2zM7 8a1.800 1.800 0 100 3.600A1.800 1.800 0 007 8z'/><path F d='M19 1h2v2.500h2.500v2H21V8h-2V5.500h-2.500v-2H19z'/>"},
      {"addsound", "<path F d='M1 10h4l5.500-5v16L5 16H1z'/><path S d='M13.500 10a5 5 0 010 6M16.500 11v4'/><path F d='M19 1h2v2.500h2.500v2H21V8h-2V5.500h-2.500v-2H19z'/>"},
      {"upload", "<path S stroke-width='2.400' d='M12 16V4M7 9l5-5 5 5M3 15v6h18v-6'/>"},
      {"hdupload", "<path S stroke-width='2.400' d='M12 11V2M8 5.500L12 2l4 3.500'/><path F d='M2 13h3v3.500h2.500V13h3v10h-3v-3.500H5V23H2zM13 13h4a5 5 0 010 10h-4zM16 15.800v4.400h1a2.200 2.200 0 000-4.400z'/>"},
      {"search", "<circle S cx='10' cy='10' r='6.500' stroke-width='2.400'/><path S stroke-width='2.800' d='M15 15l6 6'/>"},
      {"record", "<path F d='M12 2a3.500 3.500 0 013.500 3.500v6a3.500 3.500 0 01-7 0v-6A3.500 3.500 0 0112 2z'/><path S d='M5 11a7 7 0 0014 0M12 18v4M8 22h8'/>"},
      {"undo", "<path F d='M9 4v4.500c7 0 11 3 12.500 10-3-4-6.500-5.300-12.500-5.300V18l-7-7z'/>"},
      {"redo", "<path F d='M15 4v4.500c-7 0-11 3-12.500 10 3-4 6.500-5.300 12.500-5.300V18l7-7z'/>"},
      {"select", "<path F d='M6 2l13 12-6 .800 3.500 6.500-3 1.500-3.300-6.600L6 20z'/>"},
      {"reshape", "<path F d='M9 6l11 10-5 .700 2.700 5.300-2.500 1.200-2.700-5.400L9 21z'/><path S d='M3 12c0-5 3-8 8-9'/><circle F cx='3.500' cy='12.500' r='2'/><circle F cx='12' cy='3' r='2'/>"},
      {"eraser", "<path F fill-rule='evenodd' d='M14 3l7.500 7.500a1.500 1.500 0 010 2L13 21H8l-5.500-5.500a1.500 1.500 0 010-2L12 3a1.500 1.500 0 012 0zM8.500 10L4.500 14.500 9 19h3l2.500-2.700z'/>"},
      {"fill", "<path F d='M10 2l10 10-8.500 8.500a1.800 1.800 0 01-2.500 0L2.500 14a1.800 1.800 0 010-2.500L8.500 5.500 7 4l1.500-1.500zM20.500 15c1.500 2.200 2 3.200 2 4.300a2 2 0 01-4 0c0-1.100.500-2.100 2-4.300z'/>"},
      {"text", "<path F d='M4 3h16v5h-2.500l-.500-2h-3.500v12.500l2 .500v2h-7v-2l2-.500V6H7l-.500 2H4z'/>"},
      {"line", "<path S stroke-width='2.600' d='M3 21L21 3'/>"},
      {"circle", "<circle S stroke-width='2.400' cx='12' cy='12' r='8.500'/>"},
      {"rect", "<path S stroke-width='2.400' d='M4 4h16v16H4z'/>"},
      {"group", "<path F d='M7 7h7v7H7zM10 10h7v7h-7z' opacity='.7'/><path S d='M2 5V2h3M19 2h3v3M22 19v3h-3M5 22H2v-3'/>"},
      {"ungroup", "<path F d='M3 3h8v8H3zM13 13h8v8h-8z' opacity='.7'/><path S d='M15 3h6v6M9 21H3v-6'/>"},
      {"forward", "<path S stroke-width='2.400' d='M12 20V5M7 10l5-5 5 5'/>"},
      {"backward", "<path S stroke-width='2.400' d='M12 4v15M7 14l5 5 5-5'/>"},
      {"front", "<path S stroke-width='2.400' d='M12 21V8M7 13l5-5 5 5M4 3h16'/>"},
      {"back", "<path S stroke-width='2.400' d='M12 3v13M7 11l5 5 5-5M4 21h16'/>"},
      {"copy", "<path F fill-rule='evenodd' d='M3 2h9l4 4v12H3zM11 9H8.500v2.500H6V14h2.500v2.500H11V14h2.500v-2.500H11z'/><path F d='M18 7l2 2v13H8v-2h10z' opacity='.6'/>"},
      {"paste", "<path F d='M4 4h4l1-2h5l1 2h4v5h-7v12H4z'/><path F d='M13 10.500h8V22h-8z' opacity='.7'/>"},
      {"fliph", "<path F d='M2 5l8 7-8 7zM22 5l-8 7 8 7z'/><path S d='M12 2v20'/>"},
      {"flipv", "<path F d='M5 2l7 8 7-8zM5 22l7-8 7 8z'/><path S d='M2 12h20'/>"},
      {"zoomin", "<circle S cx='10.500' cy='10.500' r='7.500'/><path S d='M16 16l5 5M7 10.500h7M10.500 7v7'/>"},
      {"zoomout", "<circle S cx='10.500' cy='10.500' r='7.500'/><path S d='M16 16l5 5M7 10.500h7'/>"},
      {"equal", "<path S stroke-width='2.400' d='M6 9h12M6 15h12'/>"},
      {"cut", "<circle S cx='6' cy='18' r='3'/><circle S cx='18' cy='18' r='3'/><path S d='M8 15.500L17 3M16 15.500L7 3'/>"},
      {"outlinepen", "<path F d='M17 1.500l5.500 5.500L13 16.500l-7 1.500 1.500-7z'/><path S stroke-width='2.200' d='M2 21c3-3 5 2 8.500 0s5-1.500 8.500 0'/>"},
      {"polygon", "<path S stroke-width='2.400' d='M12 2.500l9.500 7-3.600 11.500H6.100L2.500 9.500z'/>"},
      {"swap", "<path S d='M4 8h15M14.500 3.500L19 8l-4.500 4.500M20 16H5M9.500 11.500L5 16l4.500 4.500'/>"},
      {"merge", "<path F d='M3 3h12v6h6v12H9v-6H3z'/>"},
      {"mask", "<path S d='M3 3h12v12H3zM9 9h12v12H9z' stroke-width='1.500'/><path F d='M9 9h6v6H9z'/>"},
      {"subtract", "<path F d='M3 3h12v6H9v6H3z'/><path S d='M9 9h12v12H9z' stroke-width='1.500'/>"},
      {"exclude", "<path F fill-rule='evenodd' d='M3 3h12v12H3zM9 9h12v12H9z'/>"},
      {"center", "<path S stroke-width='2' d='M12 1v7M12 16v7M1 12h7M16 12h7'/><circle F cx='12' cy='12' r='2.500'/>"},
      {"curved", "<path S stroke-width='2.200' d='M3 20C3 8 21 8 21 20'/><circle F cx='12' cy='11' r='3'/>"},
      {"pointed", "<path S stroke-width='2.200' d='M3 20L12 7l9 13'/><circle F cx='12' cy='7' r='3'/>"},
      {"joinmiter", "<path S stroke-width='5' stroke-linejoin='miter' stroke-linecap='butt' d='M7 22V7h15'/>"},
      {"joinround", "<path S stroke-width='5' stroke-linejoin='round' stroke-linecap='butt' d='M7 22V7h15'/>"},
      {"joinbevel", "<path S stroke-width='5' stroke-linejoin='bevel' stroke-linecap='butt' d='M7 22V7h15'/>"},
      {"capround", "<path S stroke-width='8' stroke-linecap='round' d='M7 12h15'/>"},
      {"capflat", "<path F d='M4 8h18v8H4z'/>"},
      {"alignleft", "<path S stroke-width='2.200' d='M3 5h18M3 10h11M3 15h18M3 20h11'/>"},
      {"aligncenter", "<path S stroke-width='2.200' d='M3 5h18M6.500 10h11M3 15h18M6.500 20h11'/>"},
      {"alignright", "<path S stroke-width='2.200' d='M3 5h18M10 10h11M3 15h18M10 20h11'/>"},
      {"bold", "<path F fill-rule='evenodd' d='M5 2h8a5.500 5.500 0 013.500 9.500A5.800 5.800 0 0114 22H5zM9 5.500v4.700h3.500a2.300 2.300 0 000-4.700zM9 13.500v5h4a2.500 2.500 0 000-5z'/>"},
      {"italic", "<path F d='M9 2h11v3h-4l-4 14h4v3H4v-3h4l4-14H9z'/>"},
      {"filled", "<path F d='M3 3h18v18H3z'/>"},
      {"outlined", "<path S stroke-width='3' d='M4 4h16v16H4z'/>"},
      {"eyedropper", "<path F fill-rule='evenodd' d='M15.500 3.500a3.500 3.500 0 015 5L17.500 11.500l1 1-2 2-7-7 2-2 1 1zM8.500 9.500l6 6-7 7H2.500l-1-1V16.500zM8.500 12.300L4 16.800V20h3.200l4.500-4.500z'/>"},
      {"nocolor", "<path fill='#fff' stroke='#889' stroke-width='1.500' d='M3 3h18v18H3z'/><path stroke='#ff3355' stroke-width='3' d='M5 19L19 5'/>"},
      {"optimize", "<path F d='M13 1L3 14h7l-2 9L20 9h-7z'/>"},
      {"resize", "<path S stroke-width='2' d='M3 11h10v10H3zM13 3h8v8M21 3l-8 8'/>"},
      {"colors", "<path F fill-rule='evenodd' d='M12 2a10 10 0 100 20c2 0 2.500-1.500 1.800-2.800-.700-1.500.200-3.200 2.200-3.200h2.500A3.500 3.500 0 0022 12.500C22 6.500 17.500 2 12 2zM7 8.500a1.600 1.600 0 110 3.200 1.600 1.600 0 010-3.200zm4-4a1.600 1.600 0 110 3.200 1.600 1.600 0 010-3.200zm5 1.500a1.600 1.600 0 110 3.200 1.600 1.600 0 010-3.200z'/>"},
      {"widths", "<path F d='M2 21C5 10 13 4 22 2c-3 8-10 16-20 19z'/>"},
      {"outlineshape", "<path S stroke-width='1.800' d='M2 16C6 6 13 3 20 3l2 5C15 8 10 11 7 19z'/>"},
      {"textshape", "<path S stroke-width='1.800' d='M3 3h18v6h-6v12H9V9H3z'/>"},
      {"blend", "<path S stroke-width='1.800' d='M9 3a6.500 6.500 0 100 13A6.500 6.500 0 009 3z'/><path F d='M15 8a6.500 6.500 0 110 13 6.500 6.500 0 010-13z' opacity='.7'/>"},
      {"canvas", "<path S stroke-width='2' d='M3 4h18v16H3z'/><path F d='M12 4h9v16h-9z'/>"},
      {"play", "<path F d='M6 3l15 9-15 9z'/>"},
      {"stopsquare", "<path F d='M5 5h14v14H5z'/>"},
      {"faster", "<path F d='M2 5l9 7-9 7zM12 5l10 7-10 7z'/>"},
      {"slower", "<path F d='M22 5l-9 7 9 7zM12 5L2 12l10 7z'/>"},
      {"louder", "<path F d='M2 9h4l6-5v16l-6-5H2z'/><path S d='M15.500 12h7M19 8.500v7'/>"},
      {"softer", "<path F d='M2 9h4l6-5v16l-6-5H2z'/><path S d='M15.500 12h7'/>"},
      {"fadein", "<path F d='M2 20L22 4v16z'/>"},
      {"fadeout", "<path F d='M2 4l20 16H2z'/>"},
      {"reverse", "<path S stroke-width='2.400' d='M21 18c0-7-5-9-16-9M9 4L4 9l5 5'/>"},
      {"robot", "<path F fill-rule='evenodd' d='M11 1h2v4h7v14H4V5h7zM7.500 9v3h3V9zm6 0v3h3V9zM7 15v1.800h10V15z'/>"},
      {"echo", "<path S d='M3 8v8M8 5v14M13 7v10M17.500 9v6M21.500 11v2' stroke-width='2.600'/>"},
      {"trim", "<path S d='M7 3v18M17 3v18M7 12h10' stroke-width='2.400'/>"},
      {"cw", "<path fill='none' stroke='#fff' stroke-width='3' stroke-linecap='round' d='M17 18.500A8 8 0 1119.500 11'/><path fill='#fff' stroke='#fff' stroke-linejoin='round' d='M15.500 10.500h7.500l-3.200 5.500z'/>"},
      {"ccw", "<path fill='none' stroke='#fff' stroke-width='3' stroke-linecap='round' d='M7 18.500A8 8 0 104.500 11'/><path fill='#fff' stroke='#fff' stroke-linejoin='round' d='M8.500 10.500H1l3.200 5.500z'/>"},
      {"repeat", "<path fill='none' stroke='#fff' stroke-width='3' stroke-linecap='round' d='M5 18.500h7.500a4.500 4.500 0 004.500-4.500V9'/><path fill='#fff' stroke='#fff' stroke-linejoin='round' d='M12 10l5-6 5 6z'/>"},
      {"pen", "<path fill='#fff' d='M3 21l1.500-6L16 3.500l4.500 4.500L9 19.500z'/><path fill='none' stroke='#fff' stroke-width='2' stroke-linecap='round' d='M12 21h9'/>"},
      {"music", "<path fill='#fff' d='M9 4l12-2v14.500a3.500 3 0 11-2.500-2.900V7L11.500 8v10.500A3.500 3 0 119 15.600z'/>"},
      {"speech", "<path fill='#fff' d='M3 3h18v13h-9l-5 5v-5H3z'/>"},
      {"key", "<path fill='#fff' fill-rule='evenodd' d='M3 4h18v16H3zm3 3v7h12V7z'/>"},
      {"close", "<path S stroke-width='3.200' d='M6 6l12 12M18 6L6 18'/>"},
      {"plus", "<path S stroke-width='3' d='M12 4v16M4 12h16'/>"},
      {"lock", "<path F fill-rule='evenodd' d='M6 10V7a6 6 0 0112 0v3h2v12H4V10zm3 0h6V7a3 3 0 00-6 0z'/>"},
      {"bitmap", "<path F fill-rule='evenodd' d='M2 4h20v16H2zm3 13h14l-4.500-6-3.500 4-2-2zM7.500 7a1.700 1.700 0 100 3.400 1.700 1.700 0 000-3.400z'/>"},
      {"vector", "<path S d='M4 19C5 9 11 5 20 5'/><path F d='M2 17h4v4H2zM18 3h4v4h-4zM2 4h4v4H2z'/>"},
      {"list", "<path S stroke-width='2.400' d='M9 6h12M9 12h12M9 18h12'/><circle F cx='4' cy='6' r='1.800'/><circle F cx='4' cy='12' r='1.800'/><circle F cx='4' cy='18' r='1.800'/>"},
      {"snap", "<path F fill-rule='evenodd' d='M4 3h5v9a3 3 0 006 0V3h5v9a8 8 0 01-16 0z'/><path S d='M4 7h5M15 7h5' opacity='.5'/>"},
      {"onion", "<path S d='M9 3h12v12H9z' opacity='.5'/><path S d='M6 6h12v12H6z' opacity='.75'/><path F d='M3 9h12v12H3z'/>"},
      {"switch", "<path S stroke-width='2.4' d='M3 8h16M15 4l4 4-4 4M21 16H5M9 12l-4 4 4 4'/>"},
      {"folder", "<path F d='M2 5h7l2 2.500h11V20H2z'/>"},
      {"note", "<path F d='M9 4l12-2v14.500a3.500 3 0 11-2.500-2.900V7L11.500 8v10.500A3.500 3 0 119 15.600z'/>"},
      {"logo", "<g fill='none' stroke='#d34673' stroke-linecap='round' stroke-width='3'><path d='M7.500 14Q5 21 2.500 17M16.500 14Q19 21 21.500 17M10.500 14Q9.500 22 7 20M13.500 14Q14.500 22 17 20'/></g><rect x='3.500' y='1.500' width='17' height='15.500' rx='7.700' fill='#ff7081'/><g fill='#27203f'><ellipse cx='8.500' cy='10' rx='1.200' ry='1.900'/><ellipse cx='15.500' cy='10' rx='1.200' ry='1.900'/></g>"}};
  static QHash<QString, QSharedPointer<QSvgRenderer>> cache;
  // Upright icons on screen are drawn from pictures of the exact size.
  auto m = p.worldTransform();
  auto device = p.device();
  double ratio = device ? device->devicePixelRatioF() : 1;
  QSizeF exact(r.width() * m.m11() * ratio, r.height() * m.m22() * ratio);
  if (m.type() <= QTransform::TxScale && m.m11() > 0 && m.m22() > 0 && exact.width() <= 128 && exact.height() <= 128 &&
      (device->devType() == QInternal::Widget || device->devType() == QInternal::Image)) {
    static QHash<QString, QPixmap> pictures;
    QSize size(qMax(1, qRound(exact.width())), qMax(1, qRound(exact.height())));
    auto key = QString("%1 %2 %3 %4").arg(name).arg(color.rgba()).arg(size.width()).arg(size.height());
    auto picture = pictures.value(key);
    if (picture.isNull()) {
      picture = QPixmap(size);
      picture.fill(Qt::transparent);
      {
        QPainter q(&picture);
        q.setRenderHint(QPainter::Antialiasing);
        drawIcon(q, name, QRectF(QPointF(), QSizeF(size)), color);
      }
      if (pictures.size() > 3000)
        pictures.clear();
      pictures[key] = picture;
    }
    picture.setDevicePixelRatio(ratio);
    auto at = m.map(r.topLeft()) * ratio;
    p.save();
    p.setWorldTransform({});
    p.drawPixmap(QPointF(std::round(at.x()), std::round(at.y())) / ratio, picture);
    p.restore();
    return;
  }
  auto key = name + color.name(QColor::HexArgb);
  auto &svg = cache[key];
  if (!svg) {
    auto body = art.value(name);
    auto c = color.name();
    auto alpha = QString::number(color.alphaF());
    body.replace("<path F ", "<path fill='" + c + "' ");
    body.replace("<path S ", "<path fill='none' stroke='" + c + "' ");
    body.replace("<circle F ", "<circle fill='" + c + "' ");
    body.replace("<circle S ", "<circle fill='none' stroke='" + c + "' ");
    body.replace("r='11' F/>", "r='11' fill='" + c + "'/>");
    // Strokes default to two units; explicit widths take precedence.
    svg.reset(new QSvgRenderer(
        ("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><g "
         "stroke-width='2' stroke-linecap='round' stroke-linejoin='round' opacity='" + alpha + "'>" + body + "</g></svg>").toUtf8()));
  }
  svg->render(&p, r);
}
QIcon icon(const QString &name, QColor color, int size) {
  if (!color.isValid())
    color = current.text;
  static QHash<QString, QIcon> made;
  auto key = QString("%1 %2 %3").arg(name).arg(color.rgba()).arg(size);
  if (made.size() > 1000)
    made.clear();
  auto &out = made[key];
  if (!out.isNull())
    return out;
  for (auto [mode, c] : {std::pair{QIcon::Normal, color},
                         std::pair{QIcon::Disabled,
                                   QColor(color.red(), color.green(), color.blue(), 90)}}) {
    QPixmap pm(size * 3, size * 3);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    drawIcon(p, name, QRectF(pm.rect()), c);
    p.end();
    out.addPixmap(pm, mode);
  }
  return out;
}
void compactTools(QWidget *of, bool on) {
  for (auto w : of->findChildren<QWidget *>())
    if (w->property("wideOnly").toBool())
      w->setVisible(!on);
  for (auto b : of->findChildren<QToolButton *>()) {
    if (b->text().isEmpty() || b->objectName() == "toolMenu" || b->toolButtonStyle() == Qt::ToolButtonTextBesideIcon ||
        b->property("textOnly").toBool() || qobject_cast<ColorPicker *>(b->parentWidget()))
      continue;
    b->setToolButtonStyle(on ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextUnderIcon);
    b->setToolTip(on ? b->text() : QString());
    b->setMinimumWidth(on ? 24 : 0);
    b->setMaximumWidth(on ? 26 : QWIDGETSIZE_MAX);
  }
}
QPushButton *flatButton(const QString &iconName, const QString &tip, int size,
                        QColor color) {
  auto b = new QPushButton;
  b->setObjectName("flat");
  b->setIcon(icon(iconName, color));
  b->setFixedSize(size, size);
  b->setIconSize(QSize(size * 2 / 3, size * 2 / 3));
  b->setToolTip(tip);
  b->setAccessibleName(tip);
  b->setFocusPolicy(Qt::NoFocus);
  return b;
}

FlowLayout::FlowLayout(QWidget *parent, int g) : QLayout(parent), gap(g) { setContentsMargins(0, 0, 0, 0); }
FlowLayout::~FlowLayout() {
  while (!items.isEmpty())
    delete items.takeFirst();
}
QSize FlowLayout::minimumSize() const {
  QSize s;
  for (auto i : items)
    s = s.expandedTo(i->minimumSize());
  return s;
}
QSize FlowLayout::sizeHint() const {
  QSize s;
  for (auto i : items)
    if (!i->isEmpty())
      s = {s.width() + i->sizeHint().width() + gap, qMax(s.height(), i->sizeHint().height())};
  return s;
}
void FlowLayout::setGeometry(const QRect &r) {
  QLayout::setGeometry(r);
  place(r, true);
}
int FlowLayout::place(const QRect &r, bool move) const {
  // Rows are filled first, so everything in a row can be centred in it.
  int y = r.y(), x = r.x(), high = 0;
  QList<QPair<QLayoutItem *, int>> row;
  auto finish = [&] {
    if (move)
      for (auto &[i, at] : row)
        i->setGeometry(QRect(QPoint(at, y + (high - i->sizeHint().height()) / 2), i->sizeHint()));
    row.clear();
  };
  for (auto i : items) {
    if (i->isEmpty())
      continue;
    auto s = i->sizeHint();
    if (!row.isEmpty() && x + s.width() > r.right() + 1) {
      finish();
      y += high + gap;
      x = r.x();
      high = 0;
    }
    row << qMakePair(i, x);
    x += s.width() + gap;
    high = qMax(high, s.height());
  }
  finish();
  return y + high - r.y();
}

AddButton::AddButton(const QString &iconName, QWidget *parent)
    : QToolButton(parent), name(iconName) {
  setFixedSize(54, 54);
  setCursor(Qt::PointingHandCursor);
  closer.setSingleShot(true);
  closer.setInterval(220);
  connect(&closer, &QTimer::timeout, this, [this] {
    if (tray)
      tray->hide();
  });
  connect(this, &QToolButton::clicked, this, [this] {
    if (!choices.isEmpty())
      choices.first().fn();
  });
}
void AddButton::addChoice(const QString &iconName, const QString &label,
                          std::function<void()> fn) {
  choices << Choice{iconName, label, std::move(fn)};
  if (choices.size() == 1) {
    setToolTip(label);
    setAccessibleName(label);
  }
}
void AddButton::place() {
  auto p = parentWidget();
  move(p->width() - width() - 11, p->height() - height() - 7);
  raise();
}
AddButton::~AddButton() {
  if (tray)
    tray->deleteLater();
}
void AddButton::openTray() {
  if (choices.size() < 2)
    return;
  // The tray is made once: replacing it here would delete widgets that a mouse
  // event is still being delivered to.
  if (!tray)
    buildTray();
  auto at = mapTo(window(), QPoint(width() / 2 - tray->width() / 2, 6 - tray->height()));
  tray->move(at);
  tray->show();
  tray->raise();
}
void AddButton::buildTray() {
  tray = new QWidget(window());
  tray->hide();
  tray->setAttribute(Qt::WA_StyledBackground);
  tray->setStyleSheet("background:" + current.accent.name() + ";border-radius:22px;");
  auto l = new QVBoxLayout(tray);
  l->setContentsMargins(4, 6, 4, 8);
  l->setSpacing(2);
  for (int i = int(choices.size()) - 1; i >= 0; --i) {
    auto b = new QToolButton;
    b->setIcon(::icon(choices[i].icon, Qt::white));
    b->setIconSize({22, 22});
    b->setFixedSize(36, 36);
    b->setToolTip(choices[i].label);
    b->setAccessibleName(choices[i].label);
    b->setStyleSheet("QToolButton{border-radius:18px;}QToolButton:hover{background:rgba(0,0,0,0.2);}");
    connect(b, &QToolButton::clicked, this, [this, i] {
      tray->hide();
      // Once the click is over, as this may rebuild the window.
      QTimer::singleShot(0, this, choices[i].fn);
    });
    l->addWidget(b);
  }
  tray->adjustSize();
  tray->installEventFilter(this);
}
bool AddButton::eventFilter(QObject *o, QEvent *e) {
  if (o == tray) {
    if (e->type() == QEvent::Enter)
      closer.stop();
    else if (e->type() == QEvent::Leave)
      closer.start();
  }
  return QToolButton::eventFilter(o, e);
}
void AddButton::enterEvent(QEnterEvent *e) {
  closer.stop();
  openTray();
  QToolButton::enterEvent(e);
}
void AddButton::leaveEvent(QEvent *e) {
  closer.start();
  QToolButton::leaveEvent(e);
}
void AddButton::paintEvent(QPaintEvent *) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(Qt::NoPen);
  auto halo = current.accent;
  halo.setAlpha(90);
  p.setBrush(halo);
  p.drawEllipse(QRectF(rect()).adjusted(1, 1, -1, -1));
  p.setBrush(underMouse() ? current.accent.lighter(108) : current.accent);
  p.drawEllipse(QRectF(rect()).adjusted(5, 5, -5, -5));
  drawIcon(p, name, QRectF(15, 15, 24, 24), Qt::white);
}

static void checkers(QPainter &p, const QRectF &r) {
  QPixmap tile(10, 10);
  tile.fill(Qt::white);
  QPainter t(&tile);
  t.fillRect(0, 0, 5, 5, QColor("#c4c9d4"));
  t.fillRect(5, 5, 5, 5, QColor("#c4c9d4"));
  t.end();
  p.drawTiledPixmap(r, tile);
}
QPixmap colorSample(QColor c, QSize size, bool none) {
  QPixmap pm(size * 2);
  pm.fill(Qt::white);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  if (none) {
    p.setPen(QPen(QColor("#ff3355"), 5));
    p.drawLine(4, pm.height() - 4, pm.width() - 4, 4);
  } else {
    if (c.alpha() < 255)
      checkers(p, pm.rect());
    p.fillRect(pm.rect(), c);
  }
  p.end();
  pm.setDevicePixelRatio(2);
  return pm;
}
QPixmap gradientSample(int kind, QColor a, QColor b, QSize size) {
  if (!kind)
    return colorSample(a, size, !a.alpha());
  QPixmap pm(size * 2);
  pm.fill(Qt::white);
  QPainter p(&pm);
  QRectF r(pm.rect());
  if (a.alpha() < 255 || b.alpha() < 255)
    checkers(p, r);
  QGradientStops stops{{0, a}, {1, b}};
  if (kind == 3) {
    QRadialGradient g(r.center(), r.width() / 2);
    g.setStops(stops);
    g.setInterpolationMode(QGradient::ComponentInterpolation); // as browsers do
    p.fillRect(r, g);
  } else {
    QLinearGradient g(r.topLeft(), kind == 1 ? r.topRight() : r.bottomLeft());
    g.setStops(stops);
    g.setInterpolationMode(QGradient::ComponentInterpolation); // as browsers do
    p.fillRect(r, g);
  }
  p.end();
  pm.setDevicePixelRatio(2);
  return pm;
}
ColorPicker::ColorPicker(QWidget *parent) : QFrame(parent, Qt::Popup) {
  setMouseTracking(true);
  auto styles = new QButtonGroup(this);
  const char *tips[] = {"Solid", "Left to right", "Top to bottom", "From the center"};
  for (int i = 0; i < 4; ++i) {
    auto b = kinds[size_t(i)] = new QToolButton(this);
    b->setCheckable(true);
    b->setGeometry(51 + i * 43, 9, 38, 32);
    b->setIconSize({24, 20});
    b->setIcon(gradientSample(i, current.dark ? QColor("#ffffff") : QColor("#575e75"), QColor(current.dark ? "#4a4a4a" : "#e6e8ee"), {24, 20}));
    b->setToolTip(T(tips[i]));
    b->setAccessibleName(T(tips[i]));
    b->setFocusPolicy(Qt::NoFocus);
    styles->addButton(b);
    connect(b, &QToolButton::clicked, this, [this, i] {
      kind = i;
      if (kind && !two[0].alpha())
        two[0] = QColor("#9966ff");
      if (kind && two[1] == two[0])
        two[1] = two[0] == QColor(Qt::white) ? Qt::black : Qt::white;
      side = 0;
      take(two[0]);
      arrange();
      update();
      emit pairPicked(kind, two[0], two[1]);
    });
  }
  auto group = new QButtonGroup(this);
  int x = 14;
  for (int i = 0; i < 3; ++i) {
    auto b = systems[size_t(i)] = new QToolButton(this);
    b->setText(QStringList{"HSB", "RGB", "OKHSL"}[i]);
    b->setCheckable(true);
    b->setGeometry(x, 12, i == 2 ? 88 : 56, 24);
    b->setFocusPolicy(Qt::NoFocus);
    b->setStyleSheet("font-weight:bold;padding:0;");
    x += b->width() + 4;
    group->addButton(b);
    connect(b, &QToolButton::clicked, this, [this, i] {
      auto c = color();
      system = i;
      QSettings("OctoWarp", "OctoWarp").setValue("colorSystem", i);
      take(c);
      update();
    });
  }
  const QString field = "border-radius:4px;padding:0 4px;min-height:20px;font-weight:normal;";
  for (int i = 0; i < 4; ++i) {
    auto s = fields[size_t(i)] = new QSpinBox(this);
    s->setButtonSymbols(QAbstractSpinBox::NoButtons);
    s->setStyleSheet(field);
    s->setAlignment(Qt::AlignRight);
    s->setGeometry(212, 44 + i * 46, 44, 22);
    connect(s, &QSpinBox::valueChanged, this, [this, i](int n) {
      (i == 3 ? opacity : value[size_t(i)]) = double(n) / fields[size_t(i)]->maximum();
      changed();
    });
  }
  hex = new QLineEdit(this);
  hex->setMaxLength(9);
  hex->setStyleSheet(field);
  hex->setAccessibleName(T("Hex color"));
  hex->setToolTip(T("Hex color"));
  connect(hex, &QLineEdit::textEdited, this, [this](QString s) {
    if (!s.startsWith('#'))
      s.prepend('#');
    static const QRegularExpression full("^#([0-9a-fA-F]{3}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$");
    if (!full.match(s).hasMatch())
      return;
    // The last two of eight digits are the opacity, as on the web.
    QColor c(s.left(s.size() == 9 ? 7 : -1));
    c.setAlphaF(alpha && s.size() == 9 ? float(s.right(2).toInt(nullptr, 16)) / 255 : alpha ? float(opacity) : 1.f);
    auto text = hex->text();
    take(c);
    hex->setText(text);
    used = true;
    update();
    tell();
  });
  connect(hex, &QLineEdit::returnPressed, this, &QWidget::hide);
  auto button = [this](const QString &art, const QString &tip) {
    auto b = new QToolButton(this);
    b->setIconSize({18, 18});
    b->setIcon(icon(art));
    b->setToolTip(tip);
    b->setAccessibleName(tip);
    b->setFocusPolicy(Qt::NoFocus);
    return b;
  };
  dropper = button("eyedropper", T("Eyedropper"));
  dropper->setCheckable(true);
  connect(dropper, &QToolButton::clicked, this, [this] {
    sampling = dropper->isChecked();
    update();
  });
  clear = button("nocolor", T("No color"));
  connect(clear, &QToolButton::clicked, this, [this] {
    if (pairs) {
      two[size_t(side)] = QColor(0, 0, 0, 0);
      emit pairPicked(kind, two[0], two[1]);
      update();
    } else
      emit picked(QColor(0, 0, 0, 0));
    if (!pairs || !kind)
      hide();
  });
  swap = button("swap", T("Swap colors"));
  swap->setGeometry(121, 53, 28, 28);
  connect(swap, &QToolButton::clicked, this, [this] {
    std::swap(two[0], two[1]);
    setSide(side);
    emit pairPicked(kind, two[0], two[1]);
  });
}
void ColorPicker::open(QColor c, const QPoint &global, bool allowNone, bool allowAlpha) {
  pairs = false;
  start(c, global, allowNone, allowAlpha);
}
void ColorPicker::openPair(int style, QColor a, QColor b, const QPoint &global) {
  pairs = true;
  kind = style;
  side = 0;
  two = {a, b};
  start(a, global, true, true);
}
void ColorPicker::setSide(int i) {
  side = i;
  auto c = two[size_t(i)];
  if (!c.alpha())
    c.setAlpha(255);
  before = c;
  take(c);
  update();
}
void ColorPicker::tell() {
  if (!pairs) {
    emit picked(color());
    return;
  }
  two[size_t(side)] = color();
  emit pairPicked(kind, two[0], two[1]);
}
void ColorPicker::arrange() {
  int h = head();
  for (int i = 0; i < 4; ++i) {
    kinds[size_t(i)]->setVisible(pairs);
    kinds[size_t(i)]->setChecked(i == kind);
    fields[size_t(i)]->move(212, h + 44 + i * 46);
    if (i < 3)
      systems[size_t(i)]->move(systems[size_t(i)]->x(), h + 12);
  }
  swap->setVisible(pairs && kind);
  hex->setGeometry(56, below() + 12, 86, 24);
  dropper->setGeometry(150, below() + 11, 28, 28);
  clear->setGeometry(182, below() + 11, 28, 28);
  setFixedSize(270, below() + 48 + (recent.isEmpty() ? 4 : 32));
  QPoint at = anchor;
  if (auto area = QGuiApplication::screenAt(anchor)) {
    auto r = area->availableGeometry();
    at.setX(qBound(r.left(), at.x(), qMax(r.left(), r.right() - width())));
    at.setY(qBound(r.top(), at.y(), qMax(r.top(), r.bottom() - height())));
  }
  move(at);
}
void ColorPicker::start(QColor c, const QPoint &global, bool allowNone, bool allowAlpha) {
  QSettings kept("OctoWarp", "OctoWarp");
  system = qBound(0, kept.value("colorSystem", 0).toInt(), 2);
  recent = kept.value("recentColors").toStringList().mid(0, 10);
  none = allowNone;
  alpha = allowAlpha;
  sampling = used = false;
  unsetCursor();
  c = c.isValid() ? c : QColor("#9966ff");
  if (!alpha || !c.alpha()) // choosing a colour after "none" should show it
    c.setAlpha(255);
  before = c;
  fields[3]->setVisible(alpha);
  clear->setVisible(none);
  dropper->setVisible(bool(sampler));
  dropper->setChecked(false);
  value = {0, 1, 1};
  take(c);
  anchor = global;
  arrange();
  show();
}
QColor ColorPicker::mixed(const std::array<double, 3> &v) const {
  if (system == Rgb)
    return QColor::fromRgbF(float(v[0]), float(v[1]), float(v[2]));
  if (system == Okhsl)
    return okhsl::toColor(v[0], v[1], v[2]);
  return QColor::fromHsvF(float(qMin(v[0], .9999)), float(v[1]), float(v[2])).toRgb();
}
QColor ColorPicker::color() const {
  auto c = mixed(value);
  c.setAlphaF(alpha ? float(opacity) : 1.f);
  return c;
}
void ColorPicker::take(QColor c) {
  c = c.toRgb();
  opacity = c.alphaF();
  // Greys have no hue of their own and keep the one that was set.
  double hue = system == Rgb ? 0 : value[0];
  if (system == Rgb)
    value = {c.redF(), c.greenF(), c.blueF()};
  else if (system == Okhsl) {
    auto t = okhsl::fromColor(c, hue);
    value = {t.a, t.b, t.c};
  } else {
    float h, s, v;
    c.getHsvF(&h, &s, &v);
    value = {h < 0 ? hue : h, s, v};
  }
  show_();
}
void ColorPicker::show_() {
  systems[size_t(system)]->setChecked(true);
  for (int i = 0; i < 4; ++i) {
    auto s = fields[size_t(i)];
    QSignalBlocker quiet(s);
    s->setRange(0, i == 3 ? 100 : system == Rgb ? 255 : system == Okhsl && !i ? 360 : 100);
    s->setValue(qRound((i == 3 ? opacity : value[size_t(i)]) * s->maximum()));
  }
  auto c = color();
  auto text = c.name();
  if (c.alpha() < 255)
    text += QString("%1").arg(c.alpha(), 2, 16, QChar('0'));
  if (hex->text().compare(text, Qt::CaseInsensitive))
    hex->setText(text);
}
void ColorPicker::changed() {
  used = true;
  show_();
  update();
  tell();
}
void ColorPicker::paintEvent(QPaintEvent *) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  p.fillRect(rect(), current.panel);
  p.setPen(current.border);
  p.setBrush(Qt::NoBrush);
  p.drawRect(rect().adjusted(0, 0, -1, -1));
  const QStringList names = QStringList{system == Rgb ? "Red" : system == Okhsl ? "Hue" : "Color", system == Rgb ? "Green" : "Saturation",
                                        system == Rgb ? "Blue" : system == Okhsl ? "Lightness" : "Brightness", "Opacity"};
  if (pairs)
    p.drawLine(1, head() - 1, width() - 2, head() - 1);
  for (int i = 0; pairs && kind && i < 2; ++i) {
    QRectF r = sideAt(i);
    p.setPen(Qt::NoPen);
    if (i == side) {
      p.setBrush(current.accent);
      p.drawRoundedRect(r.adjusted(-3, -3, 3, 3), 7, 7);
    }
    QPainterPath round;
    round.addRoundedRect(r, 5, 5);
    p.save();
    p.setClipPath(round);
    p.drawPixmap(r, colorSample(two[size_t(i)], r.size().toSize(), !two[size_t(i)].alpha()), QRectF());
    p.restore();
    p.setBrush(Qt::NoBrush);
    p.setPen(current.border);
    p.drawPath(round);
  }
  p.setFont(blockFont(12, QFont::Bold));
  for (int i = 0; i < rows(); ++i) {
    int y = head() + 46 + i * 46;
    p.setPen(current.text);
    p.drawText(QRect(16, y, 170, 18), Qt::AlignVCenter, T(names[i]));
    QLinearGradient g(23, 0, 247, 0);
    for (int k = 0; k <= 24; ++k) {
      double f = k / 24.;
      auto c = mixed(value);
      if (i == 3)
        c.setAlphaF(float(f));
      else {
        auto v = value;
        v[size_t(i)] = f;
        c = mixed(v);
      }
      g.setColorAt(f, c);
    }
    QRectF track(14, y + 23, 242, 16);
    if (i == 3) {
      QPainterPath round;
      round.addRoundedRect(track, 8, 8);
      p.save();
      p.setClipPath(round);
      checkers(p, track);
      p.restore();
    }
    p.setPen(QPen(QColor(128, 128, 128, 90), 1));
    p.setBrush(g);
    p.drawRoundedRect(track, 8, 8);
    double at = 23 + (i == 3 ? opacity : value[size_t(i)]) * 224;
    p.setBrush(Qt::white);
    p.setPen(QPen(QColor(0, 0, 0, 90), 1));
    p.drawEllipse(QPointF(at, y + 31), 10, 10);
    p.setPen(Qt::NoPen);
    p.setBrush(i == 3 ? mixed(value) : color());
    p.drawEllipse(QPointF(at, y + 31), 6.5, 6.5);
  }
  int y = below();
  p.setPen(current.border);
  p.drawLine(1, y + 4, width() - 2, y + 4);
  // The colour now, next to the one it was.
  QRectF box(14, y + 12, 34, 24);
  checkers(p, box);
  p.fillRect(QRectF(box.x(), box.y(), 17, 24), before);
  p.fillRect(QRectF(box.x() + 17, box.y(), 17, 24), color());
  p.setBrush(Qt::NoBrush);
  p.drawRect(box);
  if (sampling) {
    p.setPen(current.text);
    p.setFont(blockFont(10));
    p.drawText(QRect(none ? 212 : 182, y + 10, 56, 30), Qt::AlignVCenter | Qt::TextWordWrap, T("Click the stage"));
  }
  for (int i = 0; i < recent.size(); ++i) {
    auto r = recentAt(i);
    QColor c(recent[i]);
    if (c.alpha() < 255)
      checkers(p, r);
    p.setBrush(c);
    p.setPen(current.border);
    p.drawRect(r);
  }
}
void ColorPicker::apply(QPoint pt) {
  if (active < 0)
    return;
  (active == 3 ? opacity : value[size_t(active)]) = qBound(0., (pt.x() - 23) / 224., 1.);
  changed();
}
void ColorPicker::mousePressEvent(QMouseEvent *e) {
  auto pt = e->pos();
  if (sampling) {
    sampling = false;
    unsetCursor();
    dropper->setChecked(false);
    auto c = sampler ? sampler(e->globalPosition().toPoint()) : QColor();
    if (c.isValid()) {
      take(c);
      changed();
      hide();
    } else
      update();
    return;
  }
  if (!rect().contains(pt)) {
    hide();
    return;
  }
  active = -1;
  for (int i = 0; pairs && kind && i < 2; ++i)
    if (sideAt(i).contains(pt)) {
      setSide(i);
      return;
    }
  for (int i = 0; i < rows(); ++i)
    if (QRect(8, head() + 64 + i * 46, 254, 28).contains(pt))
      active = i;
  for (int i = 0; i < recent.size(); ++i)
    if (recentAt(i).contains(pt)) {
      take(QColor(recent[i]));
      changed();
    }
  if (QRect(14, below() + 12, 17, 24).contains(pt)) {
    take(before);
    changed();
  }
  apply(pt);
}
void ColorPicker::mouseMoveEvent(QMouseEvent *e) {
  if (sampling) { // the cursor shows the color that a click would take
    auto c = sampler ? sampler(e->globalPosition().toPoint()) : QColor();
    QPixmap art(48, 48);
    art.fill(Qt::transparent);
    QPainter p(&art);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(Qt::black, 1.5));
    p.drawLine(1, 7, 13, 7);
    p.drawLine(7, 1, 7, 13);
    p.setPen(QPen(Qt::white, 3));
    p.setBrush(c.isValid() ? c : QColor(128, 128, 128));
    p.drawEllipse(QPointF(30, 30), 14, 14);
    p.setPen(QPen(Qt::black, 1));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(30, 30), 15.5, 15.5);
    setCursor(QCursor(art, 7, 7));
    return;
  }
  if (e->buttons() & Qt::LeftButton)
    apply(e->pos());
}
void ColorPicker::mouseReleaseEvent(QMouseEvent *) { active = -1; }
void ColorPicker::keyPressEvent(QKeyEvent *e) {
  if (e->key() == Qt::Key_Escape || e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
    hide();
}
void ColorPicker::hideEvent(QHideEvent *) {
  active = -1;
  if (!std::exchange(used, false))
    return;
  auto c = color();
  auto name = c.name(c.alpha() < 255 ? QColor::HexArgb : QColor::HexRgb);
  recent.removeAll(name);
  recent.prepend(name);
  QSettings("OctoWarp", "OctoWarp").setValue("recentColors", recent.mid(0, 10));
}

Modal::Modal(QWidget *parent, const QString &title, QSize size)
    : QDialog(parent) {
  setWindowTitle(title);
  auto l = new QVBoxLayout(this);
  l->setContentsMargins(0, 0, 0, 0);
  l->setSpacing(0);
  auto head = new QLabel(title);
  head->setObjectName("modalTitle");
  head->setAlignment(Qt::AlignCenter);
  l->addWidget(head);
  auto w = new QWidget;
  body = new QVBoxLayout(w);
  body->setContentsMargins(28, 18, 28, 20);
  body->setSpacing(8);
  l->addWidget(w, 1);
  if (size.height())
    resize(size);
  else
    setMinimumWidth(size.width());
}
void Modal::showEvent(QShowEvent *e) {
  auto room = screen()->availableSize() * .94;
  if (sizeHint().height() > room.height() && !findChild<QScrollArea *>("tall")) {
    // Taller than the screen: the content scrolls.
    auto content = body->parentWidget();
    int wide = qMax(content->sizeHint().width(), minimumWidth());
    layout()->removeWidget(content);
    auto area = new QScrollArea;
    area->setObjectName("tall");
    area->setFrameShape(QFrame::NoFrame);
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    content->setObjectName("body");
    area->setWidget(content);
    static_cast<QBoxLayout *>(layout())->addWidget(area, 1);
    resize(qMin(wide + 16, room.width()), room.height());
  } else
    resize(size().boundedTo(room));
  QDialog::showEvent(e);
}
QDialogButtonBox *Modal::buttons(const QString &ok) {
  auto b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  b->button(QDialogButtonBox::Ok)->setText(ok);
  b->button(QDialogButtonBox::Ok)->setObjectName("primary");
  connect(b, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(b, &QDialogButtonBox::rejected, this, &QDialog::reject);
  body->addSpacing(8);
  body->addWidget(b);
  return b;
}
QString askText(QWidget *parent, const QString &title, const QString &label,
                const QString &value, bool *ok) {
  Modal m(parent, title, {360, 0});
  m.body->addWidget(new QLabel(label));
  auto e = new QLineEdit(value);
  e->setAccessibleName(label);
  m.body->addWidget(e);
  m.buttons();
  e->selectAll();
  e->setFocus();
  bool yes = m.exec() == QDialog::Accepted;
  if (ok)
    *ok = yes;
  return yes ? e->text() : QString();
}
