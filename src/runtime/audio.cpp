#include "runtime/audio.h"
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_init.h>
#include <cmath>
#include <sndfile.h>

namespace {
constexpr int outRate = 48000;
struct Memory {
  const QByteArray *in = nullptr;
  QByteArray *out = nullptr;
  sf_count_t pos = 0;
  sf_count_t size() const { return in ? in->size() : out->size(); }
};
SF_VIRTUAL_IO memoryIo() {
  SF_VIRTUAL_IO io;
  io.get_filelen = [](void *p) { return static_cast<Memory *>(p)->size(); };
  io.seek = [](sf_count_t off, int whence, void *p) {
    auto m = static_cast<Memory *>(p);
    sf_count_t base = whence == SEEK_SET   ? 0
                      : whence == SEEK_CUR ? m->pos
                                           : m->size();
    return m->pos = std::clamp<sf_count_t>(base + off, 0, m->size());
  };
  io.read = [](void *dst, sf_count_t n, void *p) {
    auto m = static_cast<Memory *>(p);
    n = m->in ? std::clamp<sf_count_t>(n, 0, std::max<sf_count_t>(0, m->in->size() - m->pos)) : 0;
    if (n)
      memcpy(dst, m->in->constData() + m->pos, n);
    m->pos += n;
    return n;
  };
  io.write = [](const void *src, sf_count_t n, void *p) {
    auto m = static_cast<Memory *>(p);
    if (m->pos + n > m->out->size())
      m->out->resize(m->pos + n);
    memcpy(m->out->data() + m->pos, src, n);
    m->pos += n;
    return n;
  };
  io.tell = [](void *p) { return static_cast<Memory *>(p)->pos; };
  return io;
}
bool audioReady() {
  return SDL_WasInit(SDL_INIT_AUDIO) || SDL_InitSubSystem(SDL_INIT_AUDIO);
}
} // namespace

ClipP decodeAudio(const QByteArray &data) {
  Memory m;
  m.in = &data;
  auto io = memoryIo();
  SF_INFO info{};
  auto f = sf_open_virtual(&io, SFM_READ, &info, &m);
  if (!f)
    return {};
  auto clip = std::make_shared<Clip>();
  clip->rate = info.samplerate;
  clip->channels = qBound(1, info.channels, 8);
  // Frame counts in headers can lie, so read until the decoder stops.
  std::vector<float> part(4096 * clip->channels);
  constexpr size_t limit = 200u * 1000 * 1000;
  while (clip->data.size() < limit) {
    auto n = sf_readf_float(f, part.data(), 4096);
    if (n <= 0)
      break;
    clip->data.insert(clip->data.end(), part.begin(),
                      part.begin() + n * clip->channels);
  }
  sf_close(f);
  if (clip->channels > 2) {
    std::vector<float> mono;
    for (size_t i = 0; i < clip->data.size(); i += clip->channels)
      mono.push_back(clip->data[i]);
    clip->data = std::move(mono);
    clip->channels = 1;
  }
  return clip;
}
static QByteArray encode(const Clip &clip, int format, double level) {
  QByteArray out;
  Memory m;
  m.out = &out;
  auto io = memoryIo();
  SF_INFO info{};
  info.samplerate = clip.rate;
  info.channels = clip.channels;
  info.format = format;
  auto f = sf_open_virtual(&io, SFM_WRITE, &info, &m);
  if (!f)
    return {};
  sf_command(f, SFC_SET_CLIPPING, nullptr, SF_TRUE);
  if (level >= 0) {
    int mode = SF_BITRATE_MODE_CONSTANT;
    sf_command(f, SFC_SET_BITRATE_MODE, &mode, sizeof mode);
    sf_command(f, SFC_SET_COMPRESSION_LEVEL, &level, sizeof level);
  }
  auto done = sf_writef_float(f, clip.data.data(), clip.frames());
  sf_close(f);
  return done == clip.frames() ? out : QByteArray();
}
QByteArray encodeWav(const Clip &clip) { return encode(clip, SF_FORMAT_WAV | SF_FORMAT_PCM_16, -1); }
QByteArray encodeMp3(const Clip &clip) {
  if (clip.channels > 2 || !clip.frames())
    return {};
  // Of the range from 320 to 32 kbit/s: 192 for stereo and 128 for mono.
  double rate = clip.rate < 16000 ? 48 : clip.rate < 32000 ? 96 : clip.channels == 1 ? 128 : 192;
  double top = clip.rate < 32000 ? 160 : 320, low = clip.rate < 32000 ? 8 : 32;
  return encode(clip, SF_FORMAT_MPEG | SF_FORMAT_MPEG_LAYER_III, (top - rate) / (top - low));
}

Mixer::~Mixer() {
  if (stream)
    SDL_DestroyAudioStream(stream);
}
bool Mixer::open() {
  if (tried)
    return stream;
  tried = true;
  clock.start();
  if (!audioReady())
    return false;
  SDL_AudioSpec spec{SDL_AUDIO_F32, 2, outRate};
  stream = SDL_OpenAudioDeviceStream(
      SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
      [](void *self, SDL_AudioStream *s, int need, int) {
        float buf[2048];
        while (need > 0) {
          int frames = qMin(need / 8 + 1, 1024);
          static_cast<Mixer *>(self)->mix(buf, frames);
          SDL_PutAudioStreamData(s, buf, frames * 8);
          need -= frames * 8;
        }
      },
      this);
  if (stream)
    SDL_ResumeAudioStreamDevice(stream);
  return stream;
}
void Mixer::mix(float *out, int frames) {
  QMutexLocker l(&lock);
  clock.start();
  advance(out, frames);
}
void Mixer::advance(float *out, int frames) {
  std::fill(out, out + frames * 2, 0.f);
  if (paused) {
    if (listening)
      tap.insert(tap.end(), out, out + frames * 2);
    return;
  }
  for (auto &v : voices) {
    if (!v.clip) {
      if (!v.coming.isFinished())
        continue;
      v.clip = v.coming.result();
      if (!v.clip)
        continue;
    }
    auto p = owners.value(v.owner);
    auto &d = v.clip->data;
    int ch = v.clip->channels;
    qint64 total = v.clip->frames();
    double step = p.rate * (owners.contains(v.owner) ? speed : 1) * v.clip->rate / outRate;
    float left = float(v.gain * p.volume * p.left),
          right = float(v.gain * p.volume * p.right);
    for (int i = 0; i < frames; ++i) {
      auto k = qint64(v.pos);
      if (k >= total)
        break;
      float f = float(v.pos - double(k));
      auto n = qMin(k + 1, total - 1);
      float a = d[k * ch] * (1 - f) + d[n * ch] * f;
      float b = ch > 1 ? d[k * ch + 1] * (1 - f) + d[n * ch + 1] * f : a;
      out[i * 2] += a * left;
      out[i * 2 + 1] += b * right;
      v.pos += step;
    }
  }
  std::erase_if(voices, [](const Voice &v) { return v.over(); });
  if (listening) {
    auto from = tap.size();
    tap.insert(tap.end(), out, out + frames * 2);
    for (auto i = from; i < tap.size(); ++i)
      tap[i] = qBound(-1.f, tap[i], 1.f);
  }
  for (int i = 0; i < frames * 2; ++i)
    out[i] = qBound(-1.f, out[i] * float(master), 1.f);
}
void Mixer::idle() {
  // A device can stop asking for sound, for example when it is unplugged or
  // the computer slept. Scripts that wait for a sound would then wait forever.
  constexpr qint64 patience = 1000;
  QMutexLocker l(&lock);
  if (!tried || (stream && clock.elapsed() < patience))
    return;
  float scrap[2048];
  auto frames = clock.restart() * outRate / 1000;
  while (frames > 0 && !voices.empty()) {
    int n = int(qMin<qint64>(frames, 1024));
    advance(scrap, n);
    frames -= n;
  }
}
int Mixer::play(ClipP clip, const void *owner, double gain) {
  if (!clip || !clip->frames())
    return 0;
  open();
  idle();
  QMutexLocker l(&lock);
  voices.push_back({next, clip, owner, gain});
  return next++;
}
int Mixer::play(const QFuture<ClipP> &coming, const void *owner) {
  open();
  idle();
  QMutexLocker l(&lock);
  voices.push_back({next, {}, owner, 1, 0, coming});
  return next++;
}
bool Mixer::playing(int id) {
  idle();
  QMutexLocker l(&lock);
  return std::any_of(voices.begin(), voices.end(),
                     [&](const Voice &v) { return v.id == id; });
}
double Mixer::position(int id) {
  idle();
  QMutexLocker l(&lock);
  for (auto &v : voices)
    if (v.id == id)
      return v.clip ? v.pos / double(qMax<qint64>(1, v.clip->frames())) : 0;
  return -1;
}
bool Mixer::active() {
  idle();
  QMutexLocker l(&lock);
  return !voices.empty();
}
void Mixer::stop(int id) {
  QMutexLocker l(&lock);
  std::erase_if(voices, [&](const Voice &v) { return v.id == id; });
}
void Mixer::stopOwner(const void *owner) {
  QMutexLocker l(&lock);
  std::erase_if(voices, [&](const Voice &v) { return v.owner == owner; });
  owners.remove(owner);
}
void Mixer::stopAll() {
  QMutexLocker l(&lock);
  voices.clear();
}
void Mixer::setOwner(const void *owner, double volume, double pitch,
                     double pan) {
  QMutexLocker l(&lock);
  Params p;
  p.volume = volume / 100;
  p.rate = std::exp2(pitch / 120);
  double x = (qBound(-100., pan, 100.) + 100) / 200 * M_PI / 2;
  // Equal power panning, normalised so centred sound keeps its level.
  p.left = qMin(1.4142, std::cos(x) * M_SQRT2);
  p.right = qMin(1.4142, std::sin(x) * M_SQRT2);
  owners[owner] = p;
}
void Mixer::setPaused(bool on) {
  idle();
  QMutexLocker l(&lock);
  paused = on;
}
void Mixer::setSpeed(double times) {
  idle();
  QMutexLocker l(&lock);
  speed = times;
}
void Mixer::listen(bool on) {
  if (on)
    open();
  QMutexLocker l(&lock);
  listening = on;
  tap.clear();
}
std::vector<float> Mixer::heard() {
  QMutexLocker l(&lock);
  return std::exchange(tap, {});
}
void Mixer::setMaster(double gain) {
  QMutexLocker l(&lock);
  master = gain;
}

bool Recorder::start() {
  if (stream)
    return true;
  if (!audioReady())
    return false;
  SDL_AudioSpec spec{SDL_AUDIO_F32, 1, 44100};
  stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_RECORDING, &spec,
                                     nullptr, nullptr);
  if (!stream)
    return false;
  clip = std::make_shared<Clip>();
  SDL_ResumeAudioStreamDevice(stream);
  return true;
}
void Recorder::poll() {
  if (!stream)
    return;
  float buf[4096];
  int got;
  double sum = 0;
  qint64 count = 0;
  while ((got = SDL_GetAudioStreamData(stream, buf, sizeof buf)) > 0) {
    int n = got / 4;
    for (int i = 0; i < n; ++i)
      sum += double(buf[i]) * buf[i];
    count += n;
    if (keep && clip->data.size() < 44100u * 60 * 10)
      clip->data.insert(clip->data.end(), buf, buf + n);
  }
  if (count) {
    double rms = std::sqrt(sum / double(count));
    level = qMin(100., std::round(std::sqrt(rms * 1.63) * 100));
  }
}
ClipP Recorder::stop() {
  if (!stream)
    return {};
  poll();
  SDL_DestroyAudioStream(stream);
  stream = nullptr;
  level = 0;
  return clip;
}

ClipP withoutSilence(const Clip &c) {
  auto out = std::make_shared<Clip>(c);
  float loudest = 0;
  for (float v : c.data)
    loudest = qMax(loudest, std::fabs(v));
  // Compared with the loudest part, as microphones differ and always hiss a little.
  float least = qMax(.01f, loudest * .06f);
  auto heard = [&](float v) { return std::fabs(v) >= least; };
  auto first = std::find_if(c.data.begin(), c.data.end(), heard);
  if (first == c.data.end())
    return out;
  auto last = std::find_if(c.data.rbegin(), c.data.rend(), heard).base();
  // Soft beginnings and endings of words stay.
  auto frame = [&](auto it) { return qint64(it - c.data.begin()) / c.channels; };
  auto from = qMax<qint64>(0, frame(first) - c.rate / 10), to = qMin(c.frames(), frame(last) + c.rate / 4);
  out->data.assign(c.data.begin() + from * c.channels, c.data.begin() + to * c.channels);
  return out;
}
ClipP synthNote(int instrument, double note, double seconds) {
  // Additive voices: harmonic levels, attack, decay rate, vibrato.
  struct Timbre {
    float h[6];
    double attack, decay, vibrato;
  };
  static const Timbre timbres[21] = {
      {{1, .5f, .3f, .15f, .08f, .04f}, .004, 2.2, 0}, // piano
      {{1, .3f, .1f, .3f, .05f, .02f}, .004, 1.8, 0},  // electric piano
      {{1, .6f, .5f, .4f, .25f, .2f}, .02, 0, 4},      // organ
      {{1, .6f, .4f, .2f, .15f, .1f}, .003, 3, 0},     // guitar
      {{1, .8f, .6f, .5f, .3f, .2f}, .003, 1.6, 0},    // electric guitar
      {{1, .5f, .2f, .1f, .03f, 0}, .005, 2.6, 0},     // bass
      {{1, .7f, .3f, .2f, .1f, .05f}, .002, 8, 0},     // pizzicato
      {{1, .6f, .5f, .4f, .3f, .2f}, .09, 0, 5},       // cello
      {{1, .9f, .7f, .5f, .3f, .2f}, .05, 0, 4},       // trombone
      {{1, .05f, .5f, .05f, .3f, .05f}, .04, 0, 3},    // clarinet
      {{1, .8f, .6f, .6f, .3f, .3f}, .04, 0, 5},       // saxophone
      {{1, .2f, .05f, .01f, 0, 0}, .05, 0, 5},         // flute
      {{1, .1f, .02f, 0, 0, 0}, .06, 0, 5},            // wooden flute
      {{1, .5f, .7f, .4f, .4f, .2f}, .05, 0, 4},       // bassoon
      {{1, .3f, .2f, .1f, .05f, 0}, .12, 0, 5},        // choir
      {{1, .05f, .3f, .02f, .1f, .02f}, .002, 3.5, 0}, // vibraphone
      {{1, .02f, .4f, .01f, .1f, 0}, .002, 6, 0},      // music box
      {{1, .1f, .5f, 0, .2f, 0}, .002, 5, 0},          // steel drum
      {{1, .01f, .2f, .1f, 0, 0}, .002, 9, 0},         // marimba
      {{1, 0, .33f, 0, .2f, 0}, .01, 0, 0},            // synth lead
      {{1, .5f, .33f, .25f, .2f, .16f}, .25, 0, 2}};   // synth pad
  auto &t = timbres[qBound(1, instrument, 21) - 1];
  auto clip = std::make_shared<Clip>();
  double freq = 440 * std::exp2((note - 69) / 12), release = .12;
  seconds = qBound(.02, seconds, 60.);
  auto n = size_t((seconds + release) * clip->rate);
  clip->data.resize(n);
  float sum = 0;
  for (float h : t.h)
    sum += h;
  for (size_t i = 0; i < n; ++i) {
    double s = double(i) / clip->rate;
    double w = 2 * M_PI * freq * s;
    if (t.vibrato > 0)
      w += .06 * std::sin(2 * M_PI * t.vibrato * s) * freq / 100;
    double v = 0;
    for (int k = 0; k < 6; ++k)
      if (t.h[k] > 0 && freq * (k + 1) < clip->rate / 2.)
        v += t.h[k] * std::sin(w * (k + 1)) * std::exp(-t.decay * k * s * .5);
    double env = qMin(1., s / t.attack) * std::exp(-t.decay * s);
    if (s > seconds)
      env *= 1 - (s - seconds) / release;
    clip->data[i] = float(.42 * v / sum * env);
  }
  return clip;
}
ClipP synthDrum(int drum) {
  // Pitch, pitch drop, tone level, noise level, decay, high-pass flag.
  struct Hit {
    double hz, drop, tone, noise, decay;
    bool high;
  };
  static const Hit hits[18] = {
      {190, 40, .5, .7, 16, true},    {120, 90, 1, .05, 10, false},
      {400, 0, .3, .5, 40, true},     {5200, 0, .05, .6, 4, true},
      {7000, 0, .05, .5, 9, true},    {8000, 0, .05, .5, 45, true},
      {800, 0, .1, .5, 14, true},     {900, 0, 0, .8, 22, true},
      {2500, 0, .8, 0, 45, false},    {1200, 0, .8, 0, 40, false},
      {620, 0, .7, .05, 14, false},   {3300, 0, .7, 0, 5, false},
      {330, 40, .9, .1, 11, false},   {240, 30, .9, .1, 12, false},
      {420, 60, .9, .05, 18, false},  {4000, 0, 0, .4, 12, true},
      {1500, 300, .3, .3, 10, true},  {500, 180, .7, .1, 8, false}};
  auto &h = hits[qBound(1, drum, 18) - 1];
  auto clip = std::make_shared<Clip>();
  auto n = size_t(clip->rate * qMin(1.4, 6 / h.decay));
  clip->data.resize(n);
  QRandomGenerator rng(quint32(drum) * 7919u);
  double phase = 0, last = 0;
  for (size_t i = 0; i < n; ++i) {
    double s = double(i) / clip->rate, env = std::exp(-h.decay * s);
    phase += 2 * M_PI * (h.hz * .5 + h.drop * std::exp(-30 * s)) / clip->rate;
    double noise = rng.generateDouble() * 2 - 1;
    double hiss = h.high ? noise - last : noise;
    last = noise;
    clip->data[i] =
        float(.6 * env * (h.tone * std::sin(phase * 2) + h.noise * hiss));
  }
  return clip;
}
