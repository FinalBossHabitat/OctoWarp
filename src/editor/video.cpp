#include "editor/editor.h"
#include "base/addons.h"
#include <QTemporaryFile>

// ---------------------------------------------------------------- filming the stage

static const Korean texts{
    {"Record a video of the stage", "무대를 동영상으로 녹화"},
    {"Stop recording", "녹화 멈추기"},
    {"Save the video", "동영상 저장"},
    {"Videos (*.webm)", "동영상 (*.webm)"},
    {"Could not record the video", "동영상을 녹화하지 못했습니다"},
    {"Could not save the video", "동영상을 저장하지 못했습니다"},
    {"Throw the video away?", "동영상을 버릴까요?"},
    {"It is not saved yet.", "아직 저장하지 않았습니다."},
    {"There is not enough room, or the file cannot be written.", "공간이 부족하거나 파일을 쓸 수 없습니다."},
};

void Editor::startVideo() {
  if (video)
    return;
  videoFile = std::make_unique<QTemporaryFile>(QDir::tempPath() + "/octowarp-XXXXXX.webm");
  if (!videoFile->open()) {
    warn(T("Could not record the video"), videoFile->errorString());
    return;
  }
  videoFile->close(); // the writer opens it again
  double times = qMin(2., 1920. / qMax(vm.opt.width, vm.opt.height));
  auto even = [&](int n) { return qMax(16, int(n * times) / 2 * 2); };
  video = std::make_unique<VideoWriter>(videoFile->fileName(), QSize(even(vm.opt.width), even(vm.opt.height)));
  vm.mixer.listen(true);
  videoClock.start();
  videoNext = 0;
  film();
}
// Called for every step of the project.
void Editor::film() {
  if (!video)
    return;
  double ms = double(videoClock.nsecsElapsed()) / 1e6;
  if (ms < videoNext)
    return;
  videoNext = ms + 12; // more than 60 pictures in a second are of no use
  video->add(stage->picture(video->size()), ms, vm.mixer.heard());
  refreshVideo();
}
bool Editor::stopVideo() {
  if (!video)
    return false;
  double ms = double(videoClock.nsecsElapsed()) / 1e6;
  video->add({}, ms, vm.mixer.heard());
  vm.mixer.listen(false);
  bool ok = video->finish(ms);
  video.reset();
  refreshVideo();
  return ok;
}
void Editor::refreshVideo() {
  auto s = videoClock.isValid() ? videoClock.elapsed() / 1000 : 0;
  auto text = video ? QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0')) : QString();
  if (videoButton->property("on").toBool() == bool(video) && videoButton->text() == text)
    return;
  videoButton->setProperty("on", bool(video));
  videoButton->setIcon(icon(video ? "filming" : "film", Qt::white));
  videoButton->setText(text);
  auto tip = video ? T("Stop recording") : T("Record a video of the stage");
  videoButton->setToolTip(tip);
  videoButton->setAccessibleName(tip);
  // What is being recorded can always be stopped.
  videoButton->setVisible(video || pieceShown("mediarecorder"));
}
void Editor::keepVideo() {
  if (!stopVideo()) {
    warn(T("Could not record the video"), T("There is not enough room, or the file cannot be written."));
    videoFile.reset();
    return;
  }
  auto name = title->text().trimmed();
  name.replace(QRegularExpression("[\\\\/:*?\"<>|]"), "_");
  auto folder = settings.value("videoFolder", QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)).toString();
  while (true) {
    auto path = QFileDialog::getSaveFileName(this, T("Save the video"), folder + "/" + (name.isEmpty() ? "video" : name) + ".webm", T("Videos (*.webm)"));
    if (path.isEmpty()) {
      if (QMessageBox::question(this, T("Throw the video away?"), T("Throw the video away?") + "\n" + T("It is not saved yet.")) == QMessageBox::Yes)
        break;
      continue;
    }
    if (!path.endsWith(".webm", Qt::CaseInsensitive))
      path += ".webm";
    // Only a whole copy takes the place of a file with that name.
    QFile from(videoFile->fileName());
    QSaveFile to(path);
    bool ok = from.open(QIODevice::ReadOnly) && to.open(QIODevice::WriteOnly);
    while (ok && !from.atEnd()) {
      auto part = from.read(1 << 20);
      ok = !part.isEmpty() && to.write(part) == part.size();
    }
    if (ok && to.commit()) {
      settings.setValue("videoFolder", QFileInfo(path).path());
      break;
    }
    warn(T("Could not save the video"), from.error() != QFile::NoError ? from.errorString() : to.errorString());
  }
  videoFile.reset();
}
