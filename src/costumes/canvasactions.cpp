#include "costumes/paint.h"
#include "base/addons.h"
#include "costumes/knots.h"
#include "costumes/vectortools.h"
#include "project/project.h"
#include <cmath>

QVector<VecItem> PaintCanvas::clipItems;
QImage PaintCanvas::clipImage;

void PaintCanvas::taper() {
  int at = -1;
  for (int i : selected)
    if (doc.items[i].kind == VecItem::Path && doc.items[i].stroke.style() != Qt::NoPen)
      at = i;
  if (at < 0) {
    QMessageBox::information(this, T("Line widths"), T("Select a line first."));
    return;
  }
  auto line = doc.items[at];
  if (!editWidths(this, line))
    return;
  if (doc.items[at].fill.style() != Qt::NoBrush) {
    doc.items[at].stroke = Qt::NoPen;
    doc.items.insert(++at, line);
  } else
    doc.items[at] = line;
  selected = {at};
  emitChange();
  update();
}
void PaintCanvas::outline(bool text) {
  bool any = std::any_of(selected.begin(), selected.end(), [&](int i) {
    auto &item = doc.items[i];
    return text ? item.kind == VecItem::Text : item.kind == VecItem::Path && item.stroke.style() != Qt::NoPen;
  });
  if (!any) {
    QMessageBox::information(this, T("Vector tools"), text ? T("Select text first.") : T("Select a line first."));
    return;
  }
  text ? outlineText(doc.items, selected) : outlineLines(doc.items, selected);
  emitChange();
  update();
}

// ---------------------------------------------------------------- actions

void PaintCanvas::combine(const QString &how) {
  outlineText(doc.items, selected);
  QList<int> list;
  for (int i : selected)
    if (doc.items[i].kind == VecItem::Path)
      list << i;
  std::sort(list.begin(), list.end());
  if (list.size() < 2) {
    QMessageBox::information(this, T("Combine shapes"), T("Select two or more shapes first."));
    return;
  }
  // The lowest shape gives the result its colours.
  auto base = doc.items[list[0]];
  auto area = [](const VecItem &i) { return i.fill.style() == Qt::NoBrush ? i.outline() : i.path; };
  auto path = area(base);
  for (int k = 1; k < list.size(); ++k) {
    auto o = area(doc.items[list[k]]);
    path = how == "merge" ? path.united(o) : how == "mask" ? path.intersected(o) : how == "subtract" ? path.subtracted(o)
                                                                                                    : path.united(o).subtracted(path.intersected(o));
  }
  if (base.fill.style() == Qt::NoBrush) {
    base.fill = base.stroke.brush();
    base.stroke = Qt::NoPen;
  }
  base.path = path;
  doc.items[list[0]] = base;
  for (int k = int(list.size()) - 1; k > 0; --k)
    doc.items.remove(list[k]);
  selected = {list[0]};
  if (path.isEmpty()) {
    doc.items.remove(list[0]);
    selected.clear();
  }
  emitChange();
  update();
}
void PaintCanvas::center() {
  if (selected.isEmpty())
    selectAll();
  auto c = selectionBox().center();
  for (int i : selected)
    doc.items[i].transform(QTransform::fromTranslate(-c.x(), -c.y()));
  if (!selected.isEmpty())
    emitChange();
  update();
}
void PaintCanvas::restroke() {
  bool any = false;
  for (int i : selected)
    if (auto &s = doc.items[i].stroke; doc.items[i].kind == VecItem::Path && s.style() != Qt::NoPen) {
      s.setJoinStyle(ui->join);
      s.setCapStyle(ui->cap);
      any = true;
    }
  if (any)
    emitChange();
  update();
}
bool PaintCanvas::hasText() const {
  return vector && std::any_of(selected.begin(), selected.end(), [&](int i) { return i < doc.items.size() && doc.items[i].kind == VecItem::Text; });
}
void PaintCanvas::restyleText() {
  if (entry && restyleEntry) { // still typing
    restyleEntry();
    entry->setFocus();
    return;
  }
  if (!hasText())
    return;
  for (int i : selected)
    if (auto &item = doc.items[i]; item.kind == VecItem::Text) {
      item.family = ui->family->currentData().toString();
      item.setBold(ui->bold->isChecked());
      item.italic = ui->italic->isChecked();
      if (item.align != ui->align) {
        // The words stay where they are.
        double w = 0;
        for (auto &line : item.text.split('\n'))
          w = qMax(w, item.advance(line));
        item.matrix = QTransform::fromTranslate(w * (ui->align - item.align) / 2, 0) * item.matrix;
        item.align = ui->align;
      }
    }
  emitChange();
  update();
}
void PaintCanvas::blend(const QString &mode) {
  if (selected.isEmpty()) {
    QMessageBox::information(this, T("Blend mode"), T("Select something first."));
    return;
  }
  for (int i : selected)
    doc.items[i].blend = mode;
  emitChange();
  update();
}

void PaintCanvas::applyFill() {
  if (entry && restyleEntry)
    restyleEntry();
  if (selected.isEmpty() || !vector)
    return;
  for (int i : selected)
    if (doc.items[i].kind != VecItem::Raw)
      doc.items[i].fill = doc.items[i].kind == VecItem::Text ? QBrush(ui->fill) : ui->brush(false, doc.items[i].bounds());
  emitChange();
  update();
}
void PaintCanvas::applyStroke() {
  if (selected.isEmpty() || !vector)
    return;
  for (int i : selected)
    if (doc.items[i].kind == VecItem::Path)
      doc.items[i].stroke = strokePen(doc.items[i].path.boundingRect());
  emitChange();
  update();
}
void PaintCanvas::group() {
  if (selected.size() < 2)
    return;
  int id = 1;
  for (auto &i : doc.items)
    for (int g : i.groups)
      id = qMax(id, g + 1);
  // Members of a group sit together at the topmost member's level.
  QVector<VecItem> rest, members;
  int top = *std::max_element(selected.begin(), selected.end());
  int at = 0;
  for (int i = 0; i < doc.items.size(); ++i) {
    if (selected.contains(i)) {
      auto m = doc.items[i];
      m.groups.prepend(id);
      members << m;
    } else {
      rest << doc.items[i];
      if (i < top)
        at = int(rest.size());
    }
  }
  selected.clear();
  for (int k = 0; k < members.size(); ++k) {
    rest.insert(at + k, members[k]);
    selected << at + k;
  }
  doc.items = rest;
  emitChange();
  update();
}
void PaintCanvas::ungroup() {
  bool any = false;
  for (int i : selected)
    if (!doc.items[i].groups.isEmpty()) {
      doc.items[i].groups.removeFirst();
      any = true;
    }
  if (any)
    emitChange();
  update();
}
void PaintCanvas::reorder(int step) {
  if (selected.isEmpty())
    return;
  QVector<int> order(doc.items.size());
  std::iota(order.begin(), order.end(), 0);
  auto in = [&](int i) { return selected.contains(i); };
  if (step == 2)
    std::stable_partition(order.begin(), order.end(), [&](int i) { return !in(i); });
  else if (step == -2)
    std::stable_partition(order.begin(), order.end(), in);
  else if (step == 1) {
    for (int k = int(order.size()) - 2; k >= 0; --k)
      if (in(order[k]) && !in(order[k + 1]))
        std::swap(order[k], order[k + 1]);
  } else
    for (int k = 1; k < order.size(); ++k)
      if (in(order[k]) && !in(order[k - 1]))
        std::swap(order[k], order[k - 1]);
  QVector<VecItem> next;
  QSet<int> now;
  for (int k = 0; k < order.size(); ++k) {
    next << doc.items[order[k]];
    if (in(order[k]))
      now << k;
  }
  doc.items = next;
  selected = now;
  emitChange();
  update();
}
void PaintCanvas::copy() {
  if (!vector) {
    clipImage = floating.isNull() ? image : floating;
    clipItems.clear();
    shareClip(addonOn("bitmap-copy"));
    return;
  }
  auto list = QList<int>(selected.begin(), selected.end());
  std::sort(list.begin(), list.end());
  if (list.isEmpty())
    return;
  clipItems.clear();
  for (int i : list)
    clipItems << doc.items[i];
  // The same content can be pasted into a bitmap costume.
  VecDoc part;
  part.items = clipItems;
  auto b = part.bounds();
  clipImage = QImage((b.size() * res).toSize() + QSize(2, 2), QImage::Format_ARGB32_Premultiplied);
  clipImage.fill(Qt::transparent);
  QPainter p(&clipImage);
  p.setRenderHint(QPainter::Antialiasing);
  p.scale(res, res);
  p.translate(-b.topLeft());
  part.paint(p);
  shareClip(false);
}
// Whichever was copied last is pasted, here or in another program.
static const char *clipMark = "application/x-octowarp-costume";
static QByteArray clipId;
void PaintCanvas::shareClip(bool picture) {
  auto mime = new QMimeData;
  clipId = QUuid::createUuid().toByteArray();
  mime->setData(clipMark, clipId);
  if (picture)
    mime->setImageData(clipImage);
  QGuiApplication::clipboard()->setMimeData(mime);
}
bool PaintCanvas::takeClip() {
  auto mime = QGuiApplication::clipboard()->mimeData();
  if (!mime || (!clipId.isEmpty() && mime->data(clipMark) == clipId))
    return true;
  QStringList files;
  for (auto &u : mime->urls())
    if (u.isLocalFile())
      files << u.toLocalFile();
  if (!files.isEmpty()) {
    emit ui->filesPasted(files);
    return false;
  }
  auto img = mime->hasImage() ? qvariant_cast<QImage>(mime->imageData()) : QImage();
  if (img.isNull())
    return true;
  // As large as an uploaded picture would be.
  auto most = page * int(res);
  if (img.width() > most.width() || img.height() > most.height())
    img = img.scaled(most, Qt::KeepAspectRatio, Qt::SmoothTransformation);
  clipImage = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
  clipImage.setDevicePixelRatio(1);
  clipItems.clear();
  return true;
}
void PaintCanvas::paste() {
  if (!converting && !takeClip())
    return;
  if (vector) {
    auto items = clipItems;
    if (items.isEmpty() && !clipImage.isNull()) {
      QSizeF s = QSizeF(clipImage.size()) / res;
      auto svg = QString("<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" viewBox=\"0 0 %1 %2\"><image width=\"%1\" height=\"%2\" xlink:href=\"data:image/png;base64,%3\"/></svg>")
                     .arg(s.width()).arg(s.height()).arg(QString::fromLatin1(pngOf(clipImage).toBase64()));
      items = VecDoc::parse(svg.toUtf8(), {s.width() / 2, s.height() / 2}).items;
    }
    if (items.isEmpty())
      return;
    selected.clear();
    for (auto &i : items) {
      if (!converting && !addonOn("disable-paste-offset"))
        i.transform(QTransform::fromTranslate(10, 10));
      i.groups.clear();
      doc.items << i;
      selected << int(doc.items.size()) - 1;
    }
    clipItems = items;
    ui->setTool("select");
    emitChange();
  } else {
    if (clipImage.isNull())
      return;
    ui->setTool("select");
    dropFloating();
    floating = clipImage;
    floatPos = -QPointF(clipImage.width(), clipImage.height()) / res / 2;
  }
  update();
}
void PaintCanvas::removeSelected() {
  if (!vector) {
    if (!floating.isNull())
      floating = {};
    else
      image.fill(Qt::transparent);
    emitChange();
    update();
    return;
  }
  if (tool == "reshape" && !nodes.isEmpty()) {
    QSet<int> empty;
    for (int i : selected) {
      if (doc.items[i].kind != VecItem::Path)
        continue;
      auto &path = doc.items[i].path;
      auto all = strands(path);
      int number = 0;
      QVector<Strand> left;
      for (auto &s : all) {
        QVector<Knot> keep;
        for (auto &k : s.knots)
          if (!nodes.contains({i, number++}))
            keep << k;
        s.knots = keep;
        if (keep.size() > 1)
          left << s;
      }
      if (left.isEmpty())
        empty << i;
      else
        path = joined(left, path.fillRule());
    }
    nodes.clear();
    if (empty.isEmpty()) {
      emitChange();
      update();
      return;
    }
    selected = empty; // nothing is left of these
  }
  if (selected.isEmpty())
    return;
  QVector<VecItem> next;
  for (int i = 0; i < doc.items.size(); ++i)
    if (!selected.contains(i))
      next << doc.items[i];
  doc.items = next;
  selected.clear();
  emitChange();
  update();
}
void PaintCanvas::flip(bool horizontal) {
  if (!vector) {
    auto &img = floating.isNull() ? image : floating;
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    img = img.flipped(horizontal ? Qt::Horizontal : Qt::Vertical);
#else
    img = img.mirrored(horizontal, !horizontal);
#endif
    if (floating.isNull())
      emitChange();
    update();
    return;
  }
  auto which = selected;
  if (which.isEmpty())
    for (int i = 0; i < doc.items.size(); ++i)
      which << i;
  QRectF box;
  for (int i : which)
    box = box.united(doc.items[i].bounds());
  auto c = box.center();
  QTransform t;
  t.translate(c.x(), c.y());
  t.scale(horizontal ? -1 : 1, horizontal ? 1 : -1);
  t.translate(-c.x(), -c.y());
  for (int i : which)
    doc.items[i].transform(t);
  emitChange();
  update();
}
void PaintCanvas::convert() {
  finish();
  if (vector) {
    image = QImage(page * int(res), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(middle());
    p.scale(res, res);
    doc.paint(p);
    p.end();
    vector = false;
    selected.clear();
    emitChange();
  } else {
    clipImage = image;
    clipItems.clear();
    vector = true;
    doc = {};
    converting = true;
    paste();
    converting = false;
    clipItems.clear();
    emitChange();
  }
  update();
}
void PaintCanvas::zoomBy(double f) {
  zoom = qBound(.4, zoom * f, 20.);
  pan *= f;
  update();
}
void PaintCanvas::resetView() {
  zoom = 1;
  pan = {};
  update();
}
void PaintCanvas::selectAll() {
  selected.clear();
  for (int i = 0; vector && i < doc.items.size(); ++i)
    selected << i;
  update();
}
void PaintCanvas::dropFloating() {
  if (floating.isNull())
    return;
  QPainter p(&image);
  p.drawImage(toPixel(floatPos), floating);
  p.end();
  floating = {};
  emitChange();
  update();
}
void PaintCanvas::floodFill(QPoint at) {
  if (!image.rect().contains(at))
    return;
  QRgb target = image.pixel(at), paint = qPremultiply(ui->fill.rgba());
  auto bits = reinterpret_cast<QRgb *>(image.bits());
  int w = image.width(), h = image.height();
  target = bits[at.y() * w + at.x()];
  auto close = [&](QRgb c) {
    // Tolerate antialiased edges.
    return std::abs(qRed(c) - qRed(target)) + std::abs(qGreen(c) - qGreen(target)) +
               std::abs(qBlue(c) - qBlue(target)) + std::abs(qAlpha(c) - qAlpha(target)) < 80;
  };
  if (target == paint)
    return;
  std::vector<bool> seen(size_t(w) * h);
  std::vector<QPoint> stack{at};
  while (!stack.empty()) {
    auto p = stack.back();
    stack.pop_back();
    int x = p.x();
    while (x > 0 && !seen[p.y() * w + x - 1] && close(bits[p.y() * w + x - 1]))
      --x;
    for (; x < w && !seen[p.y() * w + x] && close(bits[p.y() * w + x]); ++x) {
      seen[p.y() * w + x] = true;
      for (int y : {p.y() - 1, p.y() + 1})
        if (y >= 0 && y < h && !seen[y * w + x] && close(bits[y * w + x]))
          stack.push_back({x, y});
    }
  }
  for (size_t i = 0; i < seen.size(); ++i)
    if (seen[i])
      bits[i] = paint;
  emitChange();
}
void PaintCanvas::editText(QPointF at, int index) {
  auto e = new QTextEdit(this);
  entry = e;
  editing = index;
  e->setPlaceholderText(T("Type text"));
  e->setAccessibleName(T("Text"));
  e->setAcceptRichText(false);
  e->setFrameStyle(QFrame::NoFrame);
  e->setLineWrapMode(QTextEdit::NoWrap);
  e->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  e->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  e->document()->setDocumentMargin(0);
  e->viewport()->setAutoFillBackground(false);
  VecItem now;
  now.kind = VecItem::Text;
  now.fontSize = 24;
  now.matrix = QTransform::fromTranslate(at.x(), at.y());
  if (index >= 0) {
    now = doc.items[index];
    ui->adopt(now);
  }
  // The field stands where the words will be and follows the chosen style.
  auto settle = [this, e, now] {
    auto item = now;
    item.family = ui->family->currentData().toString();
    item.setBold(ui->bold->isChecked());
    item.italic = ui->italic->isChecked();
    item.align = ui->align;
    double size = std::sqrt(std::fabs(item.matrix.determinant())) * scale();
    auto font = item.font();
    font.setPixelSize(qMax(4, int(std::round(item.fontSize * size))));
    QSignalBlocker quiet(e);
    e->setFont(font);
    auto color = ui->fill;
    if (color.alpha() < 40)
      color.setAlpha(255);
    QStringList families = font.families();
    e->setStyleSheet(QString("QTextEdit{background:transparent;color:%1;border:0;padding:0;font-family:\"%2\";font-size:%3px;font-weight:%4;font-style:%5;}")
                         .arg(color.name(QColor::HexArgb), families.join("\",\"")).arg(font.pixelSize())
                         .arg(item.bold() ? "bold" : "normal", item.italic ? "italic" : "normal"));
    QTextCursor all(e->document());
    all.select(QTextCursor::Document);
    QTextBlockFormat lines;
    lines.setLineHeight(item.lineHeight() * size, QTextBlockFormat::FixedHeight);
    lines.setAlignment(item.align == 1 ? Qt::AlignHCenter : item.align ? Qt::AlignRight : Qt::AlignLeft);
    all.mergeBlockFormat(lines);
    QFontMetricsF fm(font);
    double wide = fm.horizontalAdvance(e->placeholderText());
    if (!e->toPlainText().isEmpty()) {
      wide = 0;
      for (auto &line : e->toPlainText().split('\n'))
        wide = qMax(wide, fm.horizontalAdvance(line));
    }
    wide += 14;
    auto s = view().map(item.matrix.map(QPointF()));
    // A line of fixed height keeps its letters at the bottom.
    double top = s.y() - (item.lineHeight() * size - fm.descent()), left = s.x() - (item.align == 1 ? wide / 2 : item.align ? wide - 2 : 2);
    e->setGeometry(int(std::round(left)), int(std::round(top)), int(wide) + 4, int(item.lineHeight() * size * e->document()->blockCount() + fm.descent()) + 2);
  };
  restyleEntry = settle;
  if (index >= 0)
    e->setPlainText(now.text);
  settle();
  e->selectAll();
  e->installEventFilter(this);
  connect(e, &QTextEdit::textChanged, this, settle);
  finishEntry = [this, e, now, index] {
    auto text = e->toPlainText();
    editing = -1;
    restyleEntry = nullptr;
    auto i = now;
    i.text = text;
    i.family = ui->family->currentData().toString();
    i.setBold(ui->bold->isChecked());
    i.italic = ui->italic->isChecked();
    i.align = ui->align;
    if (index < 0) {
      // The field shows nearly clear colors as solid, so the words are kept the same way.
      auto color = ui->fill;
      if (color.alpha() < 40)
        color.setAlpha(255);
      i.fill = color;
    }
    if (index >= 0 ? index >= doc.items.size() : text.trimmed().isEmpty())
      return;
    if (index >= 0) {
      auto &old = doc.items[index];
      if (i.text == old.text && i.family == old.family && i.weight == old.weight && i.italic == old.italic && i.align == old.align)
        return;
      if (text.trimmed().isEmpty()) {
        doc.items.remove(index);
        selected.clear();
      } else {
        i.fill = old.fill;
        old = i;
      }
    } else if (vector) {
      doc.items << i;
      selected = {int(doc.items.size()) - 1};
    } else {
      QPainter p(&image);
      p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
      p.translate(middle());
      p.scale(res, res);
      i.paint(p);
    }
    emitChange();
    update();
  };
  e->show();
  e->setFocus();
  update();
}
bool PaintCanvas::eventFilter(QObject *o, QEvent *e) {
  if (o == entry && e->type() == QEvent::KeyPress) {
    auto k = static_cast<QKeyEvent *>(e);
    if (k->key() == Qt::Key_Escape || ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) && k->modifiers() & Qt::ControlModifier)) {
      QTimer::singleShot(0, this, [this] { finish(); });
      return true;
    }
  }
  return QWidget::eventFilter(o, e);
}
