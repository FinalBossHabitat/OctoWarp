#pragma once
#include <QtCore>
#include <memory>
#include <vector>
struct SDL_AudioStream;

struct Clip {
  std::vector<float> data; // interleaved
  int rate = 44100, channels = 1;
  qint64 frames() const { return qint64(data.size()) / channels; }
  double seconds() const { return double(frames()) / rate; }
};
using ClipP = std::shared_ptr<const Clip>;

ClipP decodeAudio(const QByteArray &data);
QByteArray encodeWav(const Clip &clip);
QByteArray encodeMp3(const Clip &clip); // empty when the format is not available
ClipP withoutSilence(const Clip &clip); // at both ends
ClipP synthNote(int instrument, double note, double seconds);
ClipP synthDrum(int drum);

// Software mixer. Without an audio device it still advances time, so blocks
// that wait for a sound behave the same.
class Mixer {
public:
  Mixer() = default;
  ~Mixer();
  bool open();
  int play(ClipP clip, const void *owner, double gain = 1);
  // Starts as soon as the clip is decoded, and counts as playing until then.
  int play(const QFuture<ClipP> &coming, const void *owner);
  bool playing(int id);
  double position(int id);
  void stop(int id);
  void stopOwner(const void *owner);
  void stopAll();
  void setOwner(const void *owner, double volume, double pitch, double pan);
  void setPaused(bool on);
  void setSpeed(double times); // of the sounds of a project, not of others
  void setMaster(double gain);
  void mix(float *out, int frames);
  bool active();
  // Keeps what is played for a video, as loud as the project made it.
  void listen(bool on);
  std::vector<float> heard(); // stereo, since the last call

private:
  struct Voice {
    int id;
    ClipP clip;
    const void *owner;
    double gain, pos = 0;
    QFuture<ClipP> coming{};
    bool over() const { return clip ? pos >= double(clip->frames()) : coming.isFinished(); }
  };
  struct Params {
    double volume = 1, rate = 1, left = 1, right = 1;
  };
  void idle();
  void advance(float *out, int frames); // with the lock held
  std::vector<Voice> voices;
  QHash<const void *, Params> owners;
  QMutex lock;
  QElapsedTimer clock; // since sound was last mixed
  SDL_AudioStream *stream = nullptr;
  bool tried = false, paused = false;
  double master = 1, speed = 1;
  bool listening = false;
  std::vector<float> tap;
  int next = 1;
};

class Recorder {
public:
  ~Recorder() { stop(); }
  bool start();
  void poll();
  ClipP stop();
  double level = 0; // 0..100, like the loudness block
  std::shared_ptr<Clip> clip;
  bool keep = false;
  bool active() const { return stream; }

private:
  SDL_AudioStream *stream = nullptr;
};
