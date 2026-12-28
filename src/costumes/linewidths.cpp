#include "costumes/vectortools.h"
#include "ui/ui.h"
#include <cmath>

// ---------------------------------------------------------------- line widths

namespace {
class WidthView : public QWidget {
public:
  struct Knot {
    int run;
    qsizetype at; // in the samples of its run
    double half;
  };
  explicit WidthView(const VecItem &item) : line(item) {
    setMinimumSize(520, 340);
    setMouseTracking(true);
    double half = item.stroke.widthF() / 2;
    for (int i = 0; i < item.path.elementCount(); ++i) {
      auto e = item.path.elementAt(i);
      if (e.type == QPainterPath::MoveToElement) {
        runs << QVector<QPointF>{QPointF(e)};
      } else if (e.type == QPainterPath::LineToElement) {
        QLineF l(runs.last().last(), e);
        for (int k = 1; k <= 8; ++k)
          runs.last() << l.pointAt(k / 8.);
      } else {
        QPainterPath c(runs.last().last());
        c.cubicTo(e, item.path.elementAt(i + 1), item.path.elementAt(i + 2));
        i += 2;
        for (int k = 1; k <= 16; ++k)
          runs.last() << c.pointAtPercent(k / 16.);
      }
      if (runs.last().size() == 1 || knots.size() < 60)
        knots << Knot{int(runs.size()) - 1, runs.last().size() - 1, half};
    }
    // Freehand lines have a point every few pixels; a few handles are enough.
    if (knots.size() > 12) {
      QVector<Knot> few;
      for (int r = 0; r < runs.size(); ++r) {
        auto n = runs[r].size() - 1;
        int count = int(qBound(qsizetype(2), n / 16, qsizetype(7)));
        for (int k = 0; k < count; ++k)
          few << Knot{r, n * k / (count - 1), half};
      }
      knots = few;
    }
  }
  QPainterPath result() const {
    QPainterPath out;
    out.setFillRule(Qt::WindingFill);
    for (int r = 0; r < runs.size(); ++r) {
      QVector<Knot> mine;
      for (auto &k : knots)
        if (k.run == r)
          mine << k;
      if (mine.isEmpty())
        continue;
      QVector<double> half;
      for (qsizetype i = 0; i < runs[r].size(); ++i) {
        qsizetype n = 0;
        while (n + 1 < mine.size() && mine[n + 1].at < i)
          ++n;
        auto &a = mine[n], &b = mine[qMin(n + 1, mine.size() - 1)];
        double t = b.at > a.at ? qBound(0., double(i - a.at) / double(b.at - a.at), 1.) : 0;
        half << a.half + (b.half - a.half) * t * t * (3 - 2 * t);
      }
      out.addPath(ribbon(runs[r], half));
    }
    out.setFillRule(Qt::WindingFill);
    return out;
  }

protected:
  QTransform view() const {
    auto b = line.path.boundingRect().adjusted(-20, -20, 20, 20);
    double s = qMin(width() / b.width(), height() / b.height());
    return QTransform::fromTranslate(-b.center().x(), -b.center().y()) * QTransform::fromScale(s, s) * QTransform::fromTranslate(width() / 2., height() / 2.);
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), theme().dark ? QColor("#262626") : QColor("#f2f2f2"));
    auto v = view();
    p.setPen(Qt::NoPen);
    p.setBrush(line.stroke.brush().color());
    p.drawPath(v.map(result()));
    double s = v.m11();
    for (int i = 0; i < knots.size(); ++i) {
      auto c = v.map(runs[knots[i].run][knots[i].at]);
      double r = qMax(7., knots[i].half * s);
      p.setBrush(Qt::NoBrush);
      p.setPen(QPen(QColor("#4c97ff"), i == active ? 2.4 : 1.4));
      p.drawEllipse(c, r, r);
      p.setBrush(Qt::white);
      p.drawEllipse(c, 4, 4);
    }
  }
  int nearest(QPointF p) const {
    int best = -1;
    double d = 1e9;
    for (int i = 0; i < knots.size(); ++i)
      if (double n = QLineF(view().map(runs[knots[i].run][knots[i].at]), p).length(); n < d) {
        d = n;
        best = i;
      }
    return best;
  }
  void mousePressEvent(QMouseEvent *e) override {
    active = nearest(e->position());
    mouseMoveEvent(e);
  }
  void mouseMoveEvent(QMouseEvent *e) override {
    if (!(e->buttons() & Qt::LeftButton))
      active = nearest(e->position());
    else if (active >= 0) {
      auto &k = knots[active];
      k.half = qBound(0., QLineF(view().map(runs[k.run][k.at]), e->position()).length() / view().m11(), 100.);
    }
    update();
  }

private:
  VecItem line;
  QVector<QVector<QPointF>> runs;
  QVector<Knot> knots;
  int active = -1;
};
} // namespace
bool editWidths(QWidget *parent, VecItem &item) {
  Modal m(parent, T("Line widths"), {580, 0});
  auto hint = new QLabel(T("Drag away from a point to make the line thicker there. The line becomes a shape."));
  hint->setObjectName("hint");
  hint->setWordWrap(true);
  m.body->addWidget(hint);
  auto v = new WidthView(item);
  m.body->addWidget(v, 1);
  m.buttons(T("Apply"));
  if (m.exec() != QDialog::Accepted)
    return false;
  item.path = v->result();
  item.fill = item.stroke.brush();
  item.stroke = Qt::NoPen;
  return true;
}
