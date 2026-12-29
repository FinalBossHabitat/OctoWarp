#include "runtime/video.h"
#include <QFile>
#include <QtEndian>
#include <map>
#include <opus.h>
#include <vpx/vp8cx.h>
#include <vpx/vpx_encoder.h>

// ---------------------------------------------------------------- WebM elements

namespace {
QByteArray bytes(quint64 v, int count) {
  QByteArray out(count, 0);
  for (int i = count; i--; v >>= 8)
    out[i] = char(v & 255);
  return out;
}
QByteArray number(quint64 v) {
  int count = 1;
  while (count < 8 && v >> (8 * count))
    ++count;
  return bytes(v, count);
}
QByteArray element(quint32 id, const QByteArray &content) {
  return number(id) + bytes((1ull << 56) | quint64(content.size()), 8) + content;
}
QByteArray integer(quint32 id, quint64 v, int count = 0) { return element(id, count ? bytes(v, count) : number(v)); }
QByteArray real(quint32 id, double v) {
  quint64 raw;
  memcpy(&raw, &v, 8);
  return element(id, bytes(raw, 8));
}
constexpr int soundPart = 960; // 20 ms, what Opus likes best
} // namespace

struct VideoWriter::Work {
  QFile file;
  QSize size;
  bool ok = false;
  vpx_codec_ctx_t vpx{};
  vpx_image_t *image = nullptr;
  bool vpxReady = false;
  OpusEncoder *opus = nullptr;
  int lookahead = 312;
  std::vector<float> sound; // not encoded yet
  qint64 soundFrames = 0;   // all that came
  qint64 soundParts = 0;    // written ones
  qint64 lastPicture = -1;

  struct Packet {
    int track;
    bool key;
    QByteArray data;
  };
  std::multimap<qint64, Packet> packets; // in order of time, until both tracks are that far
  QByteArray cluster;
  qint64 clusterStart = 0, clusterEnd = 0;
  bool clusterKey = false;
  QByteArray cues;
  qint64 segment = 0; // where its content starts

  Work(const QString &path, QSize s) : file(path), size(s) {
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
      return;
    vpx_codec_enc_cfg_t cfg;
    if (vpx_codec_enc_config_default(vpx_codec_vp8_cx(), &cfg, 0))
      return;
    cfg.g_w = unsigned(size.width());
    cfg.g_h = unsigned(size.height());
    cfg.g_timebase = {1, 1000};
    cfg.g_threads = unsigned(qBound(1, QThread::idealThreadCount() / 2, 4));
    cfg.g_lag_in_frames = 0;
    cfg.rc_end_usage = VPX_VBR;
    cfg.rc_target_bitrate = unsigned(qBound(1000, size.width() * size.height() / 200, 8000));
    cfg.rc_min_quantizer = 4;
    cfg.rc_max_quantizer = 48;
    cfg.kf_max_dist = 150;
    if (vpx_codec_enc_init(&vpx, vpx_codec_vp8_cx(), &cfg, 0))
      return;
    vpxReady = true;
    vpx_codec_control(&vpx, VP8E_SET_CPUUSED, 6);
    vpx_codec_control(&vpx, VP8E_SET_SCREEN_CONTENT_MODE, 1u);
    image = vpx_img_alloc(nullptr, VPX_IMG_FMT_I420, cfg.g_w, cfg.g_h, 16);
    int error = 0;
    opus = opus_encoder_create(soundRate, 2, OPUS_APPLICATION_AUDIO, &error);
    if (!image || !opus)
      return;
    opus_encoder_ctl(opus, OPUS_SET_BITRATE(128000));
    opus_encoder_ctl(opus, OPUS_GET_LOOKAHEAD(&lookahead));
    ok = true;
    put(header(0, 0));
  }
  ~Work() {
    if (image)
      vpx_img_free(image);
    if (vpxReady)
      vpx_codec_destroy(&vpx);
    if (opus)
      opus_encoder_destroy(opus);
  }
  void put(const QByteArray &data) { ok = ok && file.write(data) == data.size(); }

  // Has the same length whatever the numbers are, so it can be written again at the end.
  QByteArray header(double ms, qint64 cuesAt) {
    auto out = element(0x1A45DFA3, integer(0x4286, 1) + integer(0x42F7, 1) + integer(0x42F2, 4) + integer(0x42F3, 8) + element(0x4282, "webm") +
                                       integer(0x4287, 4) + integer(0x4285, 2));
    const auto end = cuesAt ? file.size() : 0;
    segment = out.size() + 12;
    out += number(0x18538067) + (end ? bytes((1ull << 56) | quint64(end - segment), 8) : bytes(0x01FFFFFFFFFFFFFF, 8));
    auto info = element(0x1549A966, integer(0x2AD7B1, 1000000) + real(0x4489, ms) + element(0x4D80, "OctoWarp") + element(0x5741, "OctoWarp"));
    auto head = QByteArray("OpusHead") + char(1) + char(2) + char(lookahead & 255) + char(lookahead >> 8) + QByteArray::fromHex("80bb0000") + QByteArray(3, 0);
    auto tracks = element(0x1654AE6B,
        element(0xAE, integer(0xD7, 1) + integer(0x73C5, 1) + integer(0x83, 1) + integer(0x9C, 0) + element(0x86, "V_VP8") +
                          element(0xE0, integer(0xB0, quint64(size.width())) + integer(0xBA, quint64(size.height())))) +
        element(0xAE, integer(0xD7, 2) + integer(0x73C5, 2) + integer(0x83, 2) + integer(0x9C, 0) + element(0x86, "A_OPUS") + element(0x63A2, head) +
                          integer(0x56AA, quint64(lookahead) * 1000000000 / soundRate) + integer(0x56BB, 80000000) +
                          element(0xE1, real(0xB5, soundRate) + integer(0x9F, 2))));
    auto seek = [](quint32 id, qint64 at) { return element(0x4DBB, element(0x53AB, number(id)) + integer(0x53AC, quint64(at), 8)); };
    auto places = [&](qint64 first) {
      return element(0x114D9B74, seek(0x1549A966, first) + seek(0x1654AE6B, first + info.size()) + seek(0x1C53BB6B, cuesAt ? cuesAt - segment : 0));
    };
    return out + places(places(0).size()) + info + tracks;
  }
  void closeCluster() {
    if (cluster.isEmpty())
      return;
    if (clusterKey)
      cues += element(0xBB, integer(0xB3, quint64(clusterStart)) +
                                element(0xB7, integer(0xF7, 1) + integer(0xF1, quint64(file.pos() - segment))));
    put(element(0x1F43B675, integer(0xE7, quint64(clusterStart)) + cluster));
    cluster.clear();
  }
  void release(qint64 until) {
    while (!packets.empty() && packets.begin()->first <= until) {
      auto [at, p] = *packets.begin();
      packets.erase(packets.begin());
      if (cluster.isEmpty() || (p.track == 1 && p.key) || at - clusterStart > 5000) {
        closeCluster();
        clusterStart = at;
        clusterKey = p.track == 1 && p.key;
      }
      cluster += element(0xA3, char(0x80 | p.track) + bytes(quint64(at - clusterStart), 2) + char(p.key ? 0x80 : 0) + p.data);
      clusterEnd = at;
    }
  }
  void addSound(std::vector<float> part, double ms) {
    // Without a sound device, or when it stalls, silence keeps both in step.
    auto have = soundFrames + qint64(part.size() / 2), wanted = qint64(ms * soundRate / 1000);
    if (wanted - have > soundRate / 4) {
      sound.insert(sound.end(), size_t(wanted - have) * 2, 0.f);
      soundFrames += wanted - have;
    }
    soundFrames += qint64(part.size() / 2);
    sound.insert(sound.end(), part.begin(), part.end());
    size_t used = 0;
    unsigned char buf[4000];
    for (; sound.size() - used >= soundPart * 2; used += soundPart * 2) {
      int n = opus_encode_float(opus, sound.data() + used, soundPart, buf, sizeof buf);
      if (n < 0) {
        ok = false;
        return;
      }
      packets.emplace(soundParts++ * 20, Packet{2, true, QByteArray(reinterpret_cast<char *>(buf), n)});
    }
    sound.erase(sound.begin(), sound.begin() + qsizetype(used));
  }
  void addPicture(const QImage &given, double ms) {
    auto img = given.convertToFormat(QImage::Format_RGB32);
    const int w = size.width(), h = size.height();
    if (img.size() != size)
      return;
    for (int y = 0; y < h; y += 2) {
      const QRgb *in[] = {reinterpret_cast<const QRgb *>(img.constScanLine(y)), reinterpret_cast<const QRgb *>(img.constScanLine(y + 1))};
      auto u = image->planes[1] + y / 2 * image->stride[1], v = image->planes[2] + y / 2 * image->stride[2];
      for (int x = 0; x < w; x += 2) {
        int r = 0, g = 0, b = 0;
        for (int k = 0; k < 4; ++k) {
          auto c = in[k / 2][x + k % 2];
          int cr = qRed(c), cg = qGreen(c), cb = qBlue(c);
          image->planes[0][(y + k / 2) * image->stride[0] + x + k % 2] = uchar(((66 * cr + 129 * cg + 25 * cb + 128) >> 8) + 16);
          r += cr;
          g += cg;
          b += cb;
        }
        u[x / 2] = uchar(((-38 * r - 74 * g + 112 * b + 512) >> 10) + 128);
        v[x / 2] = uchar(((112 * r - 94 * g - 18 * b + 512) >> 10) + 128);
      }
    }
    auto at = qMax(lastPicture + 1, qint64(ms));
    if (vpx_codec_encode(&vpx, image, at, 33, 0, VPX_DL_REALTIME)) {
      ok = false;
      return;
    }
    lastPicture = at;
    vpx_codec_iter_t iter = nullptr;
    while (auto p = vpx_codec_get_cx_data(&vpx, &iter))
      if (p->kind == VPX_CODEC_CX_FRAME_PKT)
        packets.emplace(p->data.frame.pts, Packet{1, bool(p->data.frame.flags & VPX_FRAME_IS_KEY),
                                                  QByteArray(static_cast<char *>(p->data.frame.buf), qsizetype(p->data.frame.sz))});
  }
  void finish(double ms) {
    if (!ok)
      return;
    sound.resize((sound.size() + soundPart * 2 - 1) / (soundPart * 2) * (soundPart * 2)); // fill the last part
    addSound({}, 0);
    release(std::numeric_limits<qint64>::max());
    closeCluster();
    auto cuesAt = file.pos();
    put(element(0x1C53BB6B, cues));
    ok = ok && file.flush();
    auto head = header(qMax(ms, double(clusterEnd)), cuesAt);
    ok = ok && file.seek(0);
    put(head);
    file.close();
    ok = ok && file.error() == QFile::NoError && lastPicture >= 0;
  }
};

// ---------------------------------------------------------------- the thread

VideoWriter::VideoWriter(const QString &path, QSize size) : work(std::make_unique<Work>(path, size)), pictureSize(size) { thread.setMaxThreadCount(1); }
VideoWriter::~VideoWriter() { thread.waitForDone(); }
void VideoWriter::add(const QImage &picture, double ms, std::vector<float> sound) {
  // A slow computer leaves out pictures, but never sound.
  bool late = waiting > 6;
  ++waiting;
  thread.start([this, picture = late ? QImage() : picture, ms, sound = std::move(sound)]() mutable {
    if (work->ok)
      work->addSound(std::move(sound), ms);
    if (work->ok && !picture.isNull())
      work->addPicture(picture, ms);
    if (work->ok)
      work->release(qMin(work->lastPicture, (work->soundParts - 1) * 20));
    --waiting;
  });
}
bool VideoWriter::finish(double ms) {
  thread.waitForDone();
  if (!std::exchange(finished, true))
    work->finish(ms);
  return work->ok;
}
