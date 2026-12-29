#pragma once
#include <QImage>
#include <QThreadPool>
#include <atomic>
#include <memory>
#include <vector>

// Writes a WebM file with a VP8 picture and Opus sound, on a thread of its own.
class VideoWriter {
public:
  static constexpr int soundRate = 48000;
  VideoWriter(const QString &path, QSize size); // of the picture; both sides even
  ~VideoWriter();
  // A picture, the time it was shown and the stereo sound since the last one.
  void add(const QImage &picture, double ms, std::vector<float> sound);
  bool finish(double ms); // waits for the thread; false when something went wrong
  QSize size() const { return pictureSize; }

private:
  struct Work;
  std::unique_ptr<Work> work;
  QSize pictureSize;
  std::atomic<int> waiting = 0;
  bool finished = false;
  QThreadPool thread; // last, so that it ends before the things it uses
};
