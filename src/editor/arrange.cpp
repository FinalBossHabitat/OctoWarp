#include "editor/editor.h"
#include "editor/modebuttons.h"
#include "base/addons.h"

// ---------------------------------------------------------------- arranging the window

static const Korean texts{
    {"Arrange", "꾸미기"},
    {"Arrange the window", "화면 꾸미기"},
    {"Click a button to hide it or to show it again.", "버튼을 누르면 숨기거나 다시 보여줍니다."},
    {"Drag it along its row to change the order.", "버튼을 줄 안에서 끌면 순서가 바뀝니다."},
    {"Drag a dashed box to another place.", "점선 상자는 끌어서 다른 자리로 옮깁니다."},
    {"Click a tab to arrange that page.", "탭을 누르면 그 화면을 꾸밀 수 있습니다."},
    {"Start over", "처음대로"},
    {"%1: click to hide", "%1: 누르면 숨기기"},
    {"%1: click to show", "%1: 누르면 보이기"},
    {"Drag %1 to another place", "%1: 끌어서 옮기기"},
    {"Put it here", "여기에 놓기"},
    {"Compact", "컴팩트"},
    {"Simple", "간단"},
    {"Standard", "기본"},
    {"Everything", "전부"},
    {"Only what is needed most, with small buttons", "꼭 필요한 것만 작은 버튼으로 보여줍니다"},
    {"Like Scratch", "일반 스크래치처럼"},
    {"Like TurboWarp with its addons", "확장 기능을 켠 터보워프처럼"},
    {"With all that only OctoWarp has", "OctoWarp에만 있는 기능까지 모두"},
};

ModeButtons::ModeButtons(int columns, std::function<void()> picked) {
  auto l = new QGridLayout(this);
  l->setContentsMargins(0, 0, 0, 0);
  l->setSpacing(6);
  int n = 0;
  for (auto [name, about] : {std::pair{"Compact", "Only what is needed most, with small buttons"}, {"Simple", "Like Scratch"},
                             {"Standard", "Like TurboWarp with its addons"}, {"Everything", "With all that only OctoWarp has"}}) {
    auto b = buttons[size_t(n)] = new QPushButton(T(name));
    b->setCheckable(true);
    b->setAutoDefault(false);
    b->setMinimumHeight(34);
    b->setToolTip(T(about));
    b->setStyleSheet(QString("QPushButton{font-weight:bold;padding:0 6px;}QPushButton:checked{background:%1;color:white;}").arg(theme().accent.name()));
    connect(b, &QPushButton::clicked, this, [this, n, picked] {
      setWindowMode(n);
      follow();
      picked();
    });
    l->addWidget(b, n / columns, n % columns);
    ++n;
  }
  follow();
}
void ModeButtons::follow() {
  int now = windowMode();
  for (int i = 0; i < 4; ++i)
    buttons[size_t(i)]->setChecked(i == now);
}

namespace {
// Lies over the whole window. The window below it is the real one, with
// everything shown that can be chosen.
class Arranger : public QWidget {
public:
  Arranger(QWidget *over, std::function<void()> rebuild, std::function<void()> done, std::function<QAbstractButton *(QPoint)> tabAt)
      : QWidget(over), rebuild(rebuild), done(done), tabAt(tabAt) {
    setObjectName("arranger");
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    over->installEventFilter(this);
    card = new QFrame(this);
    card->setObjectName("panel");
    auto l = new QVBoxLayout(card);
    l->setContentsMargins(16, 12, 16, 14);
    l->setSpacing(6);
    auto head = new QLabel(T("Arrange the window"));
    head->setStyleSheet("font-weight:bold;font-size:16px;");
    l->addWidget(head);
    modes = new ModeButtons(2, [this] { this->rebuild(); });
    l->addWidget(modes);
    l->addSpacing(4);
    for (auto s : {"Click a button to hide it or to show it again.", "Drag it along its row to change the order.", "Drag a dashed box to another place.", "Click a tab to arrange that page."}) {
      auto line = new QLabel(T(s));
      line->setWordWrap(true);
      line->setStyleSheet("font-size:13px;");
      l->addWidget(line);
    }
    auto row = new QHBoxLayout;
    l->addSpacing(6);
    l->addLayout(row);
    auto reset = new QPushButton(T("Start over")), ok = new QPushButton(T("Done"));
    ok->setObjectName("primary");
    row->addWidget(reset);
    row->addStretch();
    row->addWidget(ok);
    connect(reset, &QPushButton::clicked, this, [this] {
      resetPieces();
      this->rebuild();
    });
    connect(ok, &QPushButton::clicked, this, [this] { this->done(); });
    // The window below changes its layout on its own.
    connect(&timer, &QTimer::timeout, this, [this] { settle(); });
    timer.start(200);
    card->hide(); // until its place is known
    QTimer::singleShot(0, this, [this] { settle(); });
  }
  void settle() {
    setGeometry(parentWidget()->rect());
    modes->follow();
    QWidget *stage = nullptr;
    for (auto w : parentWidget()->findChildren<QWidget *>("stageArea"))
      stage = w; // the last one, as those from before are about to be deleted
    if (moved) { // where someone put it
      card->move(qBound(0, card->x(), qMax(0, width() - card->width())), qBound(0, card->y(), qMax(0, height() - card->height())));
    } else if (stage) {
      auto r = rectOf(stage);
      card->setFixedWidth(qBound(230, r.width() - 24, 380));
      card->adjustSize();
      card->move(QPoint(r.center().x() - card->width() / 2, r.top() + 60));
    } else { // costumes in a window of their own
      card->setFixedWidth(340);
      card->adjustSize();
      card->move((width() - card->width()) / 2, (height() - card->height()) / 2);
    }
    card->show();
    update();
  }

protected:
  struct Part {
    QWidget *widget;
    QString key;
    QRect rect;
  };
  QRect rectOf(QWidget *w) const { return {w->mapTo(parentWidget(), QPoint()), w->size()}; }
  QVector<Part> all(const char *kind) const {
    QVector<Part> out;
    for (auto w : parentWidget()->findChildren<QWidget *>())
      if (auto key = w->property(kind).toString(); !key.isEmpty() && w->isVisible())
        out << Part{w, key, rectOf(w)};
    return out;
  }
  // The smallest one, as the stage holds others.
  Part at(const char *kind, QPoint p) const {
    Part best{};
    for (auto &x : all(kind))
      if (x.rect.adjusted(-2, -2, 2, 2).contains(p) && (!best.widget || x.rect.width() * x.rect.height() < best.rect.width() * best.rect.height()))
        best = x;
    return best;
  }
  QVector<QPair<QString, QRect>> zones() const {
    QVector<QPair<QString, QRect>> out;
    auto area = moving.widget ? moving.widget->property("area").value<QWidget *>() : nullptr;
    if (!area)
      return out;
    auto r = rectOf(area);
    int w = qMax(70, r.width() / 4), h = qMax(60, r.height() / 5);
    auto places = piecePlaces(moving.key);
    int top = places.contains("top") ? h + 8 : 0;
    for (auto &p : places)
      out << qMakePair(p, p == "top" ? QRect(r.left(), r.top(), r.width(), h)
                                     : QRect(p == "left" ? r.left() : r.right() - w + 1, r.top() + top, w, r.height() - top));
    return out;
  }
  // Where a dragged piece would go in its row.
  struct Spot {
    QString beside;
    bool after = false;
    QRect bar;
  };
  Spot spot() const {
    auto row = sorting.widget->property("row").toString();
    QHash<QString, QVector<QRect>> all;
    QString best;
    int index = 0, distance = 60;
    bool column = true; // buttons below each other
    int left = -1;
    for (auto w : parentWidget()->findChildren<QWidget *>()) {
      if (w->property("row") != row || !w->isVisible() || w->property("line").toBool())
        continue;
      auto key = w->property("rowKey").toString();
      auto r = rectOf(w);
      column = column && (left < 0 || left == r.left());
      left = r.left();
      all[key] << r;
    }
    for (auto it = all.begin(); it != all.end(); ++it) {
      auto &list = it.value();
      std::ranges::sort(list, [](auto &a, auto &b) { return a.top() + a.height() / 2 < b.top() || (a.bottom() > b.top() + b.height() / 2 && a.left() < b.left()); });
      for (int i = 0; i < list.size(); ++i) {
        auto &r = list[i];
        int d = qMax(0, qMax(r.left() - mouse.x(), mouse.x() - r.right())) + qMax(0, qMax(r.top() - mouse.y(), mouse.y() - r.bottom()));
        if (d < distance) {
          distance = d;
          best = it.key();
          index = i;
        }
      }
    }
    if (best.isEmpty() || best == sorting.key)
      return {};
    auto &list = all[best];
    auto &r = list[index];
    bool beyond = column ? mouse.y() > r.center().y() : mouse.x() > r.center().x();
    Spot s{best, 2 * index + 1 + (beyond ? 1 : 0) > list.size(), {}};
    auto &edge = s.after ? list.last() : list.first();
    s.bar = column ? QRect(edge.left(), (s.after ? edge.bottom() : edge.top()) - 2, edge.width(), 5)
                   : QRect((s.after ? edge.right() : edge.left()) - 2, edge.top() - 3, 5, edge.height() + 6);
    return s;
  }
  // All buttons of a piece in one picture.
  QPixmap pictureOf(const Part &x) const {
    auto around = x.widget->parentWidget();
    QRect r;
    for (auto w : around->findChildren<QWidget *>(Qt::FindDirectChildrenOnly))
      if (w->isVisible() && w->property("row") == x.widget->property("row") && w->property("rowKey") == x.key && !w->property("line").toBool() &&
          w->y() < x.widget->geometry().bottom() && w->geometry().bottom() > x.widget->y())
        r |= w->geometry();
    return around->grab(r);
  }
  // The handle of a movable part, which wins over the pieces around it.
  Part gripAt(QPoint p) const {
    for (auto &[part, r] : grips)
      if (r.contains(p))
        return part;
    return {};
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    auto accent = theme().accent;
    auto pieces = all("piece");
    QRegion dim(rect());
    for (auto &x : pieces)
      dim -= x.rect.adjusted(-2, -2, 2, 2);
    p.save();
    p.setClipRegion(dim);
    p.fillRect(rect(), QColor(0, 0, 0, 105));
    p.restore();
    for (auto &x : all("movable")) {
      auto r = QRectF(x.rect).adjusted(2, 2, -2, -2);
      p.setPen(QPen(accent, 2, Qt::DashLine));
      p.setBrush(Qt::NoBrush);
      p.drawRoundedRect(r, 8, 8);
    }
    for (auto &x : pieces) {
      auto r = QRectF(x.rect).adjusted(-1, -1, 1, 1);
      bool on = pieceOn(x.key), same = x.key == over.key;
      p.setPen(QPen(on ? QColor("#4cbf56") : QColor("#8a8a8a"), same ? 3 : 1.6));
      p.setBrush(on ? QBrush(Qt::NoBrush) : QBrush(QColor(20, 20, 20, 190)));
      p.drawRoundedRect(r, 6, 6);
      if (!on) {
        double s = qMin(20., r.height() - 6);
        drawIcon(p, "eyeoff", {r.width() > 80 ? r.left() + 10 : r.center().x() - s / 2, r.center().y() - s / 2, s, s}, QColor("#dddddd"));
      }
    }
    p.setFont(blockFont(13, 700));
    QFontMetricsF text(p.font());
    auto pill = [&](const QString &s, QPointF middle, QColor back) {
      QRectF r(0, 0, text.horizontalAdvance(s) + 22, 26);
      r.moveCenter(middle);
      r.moveLeft(qBound(4., r.left(), qMax(4., width() - r.width() - 4)));
      r.moveTop(qBound(4., r.top(), height() - r.height() - 4));
      p.setPen(Qt::NoPen);
      p.setBrush(back);
      p.drawRoundedRect(r, 13, 13);
      p.setPen(Qt::white);
      p.drawText(r, Qt::AlignCenter, s);
      return r;
    };
    if (dragging && sorting.widget) {
      if (auto s = spot(); !s.beside.isEmpty()) {
        p.setPen(QPen(Qt::white, 1.5));
        p.setBrush(accent);
        p.drawRoundedRect(QRectF(s.bar), 2.5, 2.5);
      }
      p.setOpacity(.85);
      p.drawPixmap(QPointF(mouse) - QPointF(picture.width(), picture.height()) / picture.devicePixelRatio() / 2, picture);
      p.setOpacity(1);
      pill(pieceName(sorting.key), mouse + QPoint(0, 38), accent);
      return;
    }
    if (dragging) {
      for (auto &[place, r] : zones()) {
        bool here = r.contains(mouse);
        auto fill = accent;
        fill.setAlpha(here ? 190 : 80);
        p.setPen(QPen(accent, 2, Qt::DashLine));
        p.setBrush(fill);
        p.drawRoundedRect(QRectF(r).adjusted(3, 3, -3, -3), 10, 10);
        if (here)
          pill(T("Put it here"), QRectF(r).center(), QColor(0, 0, 0, 170));
      }
      p.setOpacity(.8);
      p.drawPixmap(QPointF(mouse) - QPointF(picture.width(), picture.height()) / picture.devicePixelRatio() / 2, picture);
      p.setOpacity(1);
      pill(pieceName(moving.key), mouse + QPoint(0, 30), accent);
      return;
    }
    auto held = over.widget ? Part{} : at("movable", mouse);
    grips.clear();
    for (auto &x : all("movable")) {
      // A narrow part has no room for its name, which is there under the mouse.
      auto name = "✥ " + pieceName(x.key);
      bool fits = text.horizontalAdvance(name) + 22 <= x.rect.width();
      grips << qMakePair(x, pill(fits ? name : QString("✥"), {QRectF(x.rect).center().x(), x.rect.bottom() - 18.}, accent));
    }
    if (held.widget && !tabAt(mouse))
      pill(T("Drag %1 to another place").arg(pieceName(held.key)), mouse + QPoint(0, 34), accent);
    if (over.widget)
      pill(QString(pieceOn(over.key) ? T("%1: click to hide") : T("%1: click to show")).arg(pieceName(over.key)), mouse + QPoint(0, 34), QColor(0, 0, 0, 220));
  }
  void mousePressEvent(QMouseEvent *e) override {
    if (e->button() != Qt::LeftButton)
      return;
    press = mouse = e->position().toPoint();
    if (card->geometry().contains(press)) {
      holding = true;
      grip = press - card->pos();
      return;
    }
    pressed = true;
    moving = gripAt(press);
    sorting = {};
    if (!moving.widget) {
      moving = at("movable", press);
      if (auto x = at("piece", press); x.widget && !x.widget->property("row").toString().isEmpty())
        sorting = x;
    }
  }
  void mouseMoveEvent(QMouseEvent *e) override {
    mouse = e->position().toPoint();
    if (holding) {
      moved = true;
      card->move(mouse - grip);
      settle();
      return;
    }
    if (!pressed && card->geometry().contains(mouse)) {
      mouse = {-1, -1};
      over = {};
      setCursor(Qt::ArrowCursor);
      update();
      return;
    }
    if (pressed && !dragging && (moving.widget || sorting.widget) && (mouse - press).manhattanLength() > 8) {
      dragging = true;
      picture = sorting.widget ? pictureOf(sorting) : moving.widget->grab();
      auto most = QSizeF(260, 220) * picture.devicePixelRatio();
      if (picture.width() > most.width() || picture.height() > most.height())
        picture = picture.scaled(most.toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    over = dragging || gripAt(mouse).widget ? Part{} : at("piece", mouse);
    setCursor(dragging ? Qt::ClosedHandCursor : over.widget || tabAt(mouse) ? Qt::PointingHandCursor : at("movable", mouse).widget ? Qt::OpenHandCursor : Qt::ArrowCursor);
    update();
  }
  void mouseReleaseEvent(QMouseEvent *e) override {
    if (e->button() == Qt::LeftButton)
      holding = false;
    if (!pressed || e->button() != Qt::LeftButton)
      return;
    pressed = false;
    mouse = e->position().toPoint();
    if (dragging && sorting.widget) {
      dragging = false;
      auto s = spot();
      auto part = std::exchange(sorting, {});
      moving = {};
      over = {};
      if (!s.beside.isEmpty()) {
        moveInRow(part.widget->property("row").toString(), part.key, s.beside, s.after);
        rebuild();
      }
    } else if (std::exchange(dragging, false)) {
      auto key = moving.key;
      auto list = zones();
      moving = {};
      for (auto &[place, r] : list)
        if (r.contains(mouse) && place != piecePlace(key)) {
          setPiecePlace(key, place);
          over = {};
          rebuild();
          break;
        }
    } else if (gripAt(mouse).widget) {
      // only for dragging
    } else if (auto x = at("piece", mouse); x.widget && x.rect.adjusted(-2, -2, 2, 2).contains(press)) {
      setPiece(x.key, !pieceOn(x.key));
      modes->follow();
      if (x.key == "script-list" || x.key == "paint-buttons/layers") // they bring a panel
        rebuild();
    } else if (auto tab = tabAt(mouse)) {
      tab->click();
      setFocus(); // for the Escape key
    }
    update();
  }
  void leaveEvent(QEvent *) override {
    over = {};
    update();
  }
  void keyPressEvent(QKeyEvent *e) override {
    if (e->key() == Qt::Key_Escape || e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
      done();
  }
  bool eventFilter(QObject *o, QEvent *e) override {
    if (o == parentWidget() && e->type() == QEvent::Resize)
      QMetaObject::invokeMethod(this, [this] { settle(); }, Qt::QueuedConnection);
    return false;
  }

private:
  std::function<void()> rebuild, done;
  std::function<QAbstractButton *(QPoint)> tabAt;
  QFrame *card;
  ModeButtons *modes;
  QTimer timer;
  Part over{}, moving{}, sorting{}; // sorting: a piece on its way to another place in its row
  QVector<QPair<Part, QRectF>> grips;
  QPoint press, mouse, grip;
  QPixmap picture;
  bool pressed = false, dragging = false;
  bool holding = false, moved = false; // the card with the explanation
};
} // namespace

void Editor::arrange() {
  if (arranger)
    return;
  if (fullscreen)
    setFullscreen(false);
  auto over = front();
  paint->finish();
  arranging() = true;
  applyTheme();
  auto rebuild = [this] {
    applyTheme();
    arranger->raise();
    arranger->setFocus();
    QMetaObject::invokeMethod(arranger, [this] { static_cast<Arranger *>(arranger.data())->settle(); }, Qt::QueuedConnection);
  };
  auto done = [this] {
    arranging() = false;
    arranger->hide();
    arranger->deleteLater();
    arranger = nullptr;
    applyTheme();
  };
  arranger = new Arranger(over, rebuild, done, [this, over](QPoint p) -> QAbstractButton * {
    for (auto t : tabs)
      if (over == this && t->isVisible() && t->rect().contains(t->mapFrom(this, p)))
        return t;
    return nullptr;
  });
  // Its window can be closed meanwhile.
  connect(arranger, &QObject::destroyed, this, [this] {
    if (!arranger && std::exchange(arranging(), false))
      applyTheme();
  }, Qt::QueuedConnection);
  arranger->show();
  arranger->raise();
  arranger->setFocus();
}
