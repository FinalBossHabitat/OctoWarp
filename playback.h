#pragma once
#include "project.h"
#include <QtWidgets>
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_init.h>

struct Audio {
  SDL_AudioStream *stream = nullptr;
  int volume = 100;
  double targetVolume = 100;
  ~Audio() { clear(); }
  void clear() {
    if (stream)
      SDL_DestroyAudioStream(stream);
    stream = nullptr;
  }
  void gain(int value) {
    volume = value;
    if (stream)
      SDL_SetAudioStreamGain(stream, volume * targetVolume / 10000.);
  }
  bool playing() const {
    return stream && SDL_GetAudioStreamQueued(stream) > 0;
  }
  void pause(bool paused) {
    if (!stream)
      return;
    if (paused)
      SDL_PauseAudioStreamDevice(stream);
    else
      SDL_ResumeAudioStreamDevice(stream);
  }
  void play(const Project &p, Obj target, Obj sound) {
    clear();
    auto key = sound["md5ext"].toString(sound["assetId"].toString() + "." +
                                        sound["dataFormat"].toString());
    auto data = assetData(p, key);
    SDL_AudioSpec spec{};
    Uint8 *samples = nullptr;
    Uint32 size = 0;
    if (!SDL_LoadWAV_IO(SDL_IOFromConstMem(data.constData(), data.size()), true,
                        &spec, &samples, &size))
      throw QString("Preview supports PCM WAV sounds.");
    std::unique_ptr<Uint8, decltype(&SDL_free)> buffer(samples, SDL_free);
    if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO))
      throw QString::fromUtf8(SDL_GetError());
    stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                       nullptr, nullptr);
    if (!stream || !SDL_PutAudioStreamData(stream, samples, size) ||
        !SDL_FlushAudioStream(stream)) {
      clear();
      throw QString("Audio playback unavailable");
    }
    targetVolume = qBound(0., target.value("volume").toDouble(100), 100.);
    gain(volume);
    if (!SDL_ResumeAudioStreamDevice(stream)) {
      clear();
      throw QString("Cannot start audio");
    }
  }
};

inline QIcon symbol(QString name) {
  QPixmap pm(48, 48);
  pm.fill(Qt::transparent);
  pm.setDevicePixelRatio(2);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(Qt::NoPen);
  p.setBrush(QColor("#f1f1f1"));
  if (name == "Start") {
    p.setPen(QPen(QColor("#4cbe65"), 1.8, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(4, 3, 4, 22);
    QPainterPath flag;
    flag.moveTo(4, 5);
    flag.cubicTo(10, -1, 15, 10, 21, 4);
    flag.lineTo(21, 15);
    flag.cubicTo(15, 21, 10, 10, 4, 16);
    p.setBrush(QColor("#54cc69"));
    p.drawPath(flag);
  } else if (name == "Stop") {
    p.setBrush(QColor("#ff5454"));
    p.drawPolygon(QPolygon{{8, 2},
                           {16, 2},
                           {22, 8},
                           {22, 16},
                           {16, 22},
                           {8, 22},
                           {2, 16},
                           {2, 8}});
  } else if (name == "Pause") {
    p.drawRoundedRect(5, 3, 5, 18, 1, 1);
    p.drawRoundedRect(14, 3, 5, 18, 1, 1);
  } else if (name == "Resume")
    p.drawPolygon(QPolygon{{5, 3}, {21, 12}, {5, 21}});
  else {
    p.drawPolygon(
        QPolygon{{2, 9}, {6, 9}, {12, 4}, {12, 20}, {6, 15}, {2, 15}});
    p.setPen(QPen(Qt::white, 1.8, Qt::SolidLine, Qt::RoundCap));
    if (name == "Mute") {
      p.drawArc(6, 6, 12, 12, -660, 1320);
      p.drawArc(2, 2, 20, 20, -660, 1320);
    } else {
      p.drawLine(16, 10, 21, 15);
      p.drawLine(16, 15, 21, 10);
    }
  }
  return QIcon(pm);
}
