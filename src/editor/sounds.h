#pragma once
#include "runtime/audio.h"
#include "ui/ui.h"
#include "base/addons.h"

// Waveform editor with trimming and volume.
class SoundEditor : public QWidget {
  Q_OBJECT
public:
  explicit SoundEditor(Mixer &mixer, QWidget *parent = nullptr);
  void setSound(const QString &name, ClipP clip);
  void clearSound();
  void restyle();

signals:
  void edited(ClipP clip, QString label);
  void renamed(QString name);
  void uploadWanted();
  void recordWanted();

protected:
  bool eventFilter(QObject *o, QEvent *e) override;
  void resizeEvent(QResizeEvent *) override { compactTools(tools, width() < 560 || addonOn("editor-compact")); }

private:
  void apply(const QString &label, std::function<void(std::vector<float> &, int channels, int rate)> fn,
             bool whole = false);
  void push(ClipP next, const QString &label);
  void togglePlay();
  void refresh();
  void copySelection();
  QPair<qint64, qint64> range() const; // frames
  Mixer &mixer;
  ClipP clip;
  QVector<ClipP> undo, redo;
  ClipP copied;
  QLineEdit *name;
  QWidget *wave, *content, *tools, *empty;
  QLabel *info;
  QPushButton *play;
  QToolButton *undoButton, *redoButton, *paste;
  QVector<QPair<QToolButton *, QString>> icons;
  double from = 0, to = 0, anchor = 0; // selection, 0..1
  int voice = 0;
  QTimer ticker;
};

// Asks for a recording; null when it is not wanted. While the microphone is on,
// quiet(true) has been called.
ClipP recordSound(QWidget *parent, Mixer &mixer, const std::function<void(bool)> &quiet);
