#include "media_export.hpp"

#include <fcntl.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>
#include <media/NdkMediaMuxer.h>
#include <unistd.h>

#include <cstring>
#include <vector>

#include "log.hpp"

namespace pd {
namespace {

constexpr int32_t kColorFormatYuv420SemiPlanar = 21;  // NV12

void rgbaToNv12(const Raster& r, std::vector<std::uint8_t>& out) {
  const int w = r.w, h = r.h;
  out.assign(std::size_t(w) * h * 3 / 2, 0);
  std::uint8_t* y = out.data();
  std::uint8_t* uv = out.data() + std::size_t(w) * h;
  for (int j = 0; j < h; ++j) {
    for (int i = 0; i < w; ++i) {
      const std::uint8_t* p = &r.rgba[(std::size_t(j) * w + i) * 4];
      y[std::size_t(j) * w + i] = std::uint8_t(((66 * p[0] + 129 * p[1] + 25 * p[2] + 128) >> 8) + 16);
    }
  }
  for (int j = 0; j < h; j += 2) {
    for (int i = 0; i < w; i += 2) {
      int rs = 0, gs = 0, bs = 0;
      for (int dj = 0; dj < 2; ++dj)
        for (int di = 0; di < 2; ++di) {
          const std::uint8_t* p = &r.rgba[(std::size_t(j + dj) * w + (i + di)) * 4];
          rs += p[0]; gs += p[1]; bs += p[2];
        }
      rs /= 4; gs /= 4; bs /= 4;
      uv[std::size_t(j / 2) * w + i] = std::uint8_t(((-38 * rs - 74 * gs + 112 * bs + 128) >> 8) + 128);
      uv[std::size_t(j / 2) * w + i + 1] = std::uint8_t(((112 * rs - 94 * gs - 18 * bs + 128) >> 8) + 128);
    }
  }
}

struct Sink {
  AMediaCodec* codec{nullptr};
  AMediaMuxer* mux{nullptr};
  ssize_t track{-1};
  bool started{false};
  bool eos{false};

  // Esvazia o encoder; `wait` espera até o fim do fluxo.
  bool drain(bool wait) {
    for (;;) {
      AMediaCodecBufferInfo info;
      const ssize_t idx = AMediaCodec_dequeueOutputBuffer(codec, &info, wait ? 10000 : 0);
      if (idx == AMEDIACODEC_INFO_TRY_AGAIN_LATER) {
        if (!wait) return true;
        continue;
      }
      if (idx == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
        AMediaFormat* f = AMediaCodec_getOutputFormat(codec);
        track = AMediaMuxer_addTrack(mux, f);
        AMediaFormat_delete(f);
        if (track < 0 || AMediaMuxer_start(mux) != AMEDIA_OK) return false;
        started = true;
        continue;
      }
      if (idx < 0) continue;
      size_t size = 0;
      uint8_t* buf = AMediaCodec_getOutputBuffer(codec, size_t(idx), &size);
      if (buf && started && info.size > 0 && !(info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG))
        AMediaMuxer_writeSampleData(mux, size_t(track), buf + info.offset, &info);
      AMediaCodec_releaseOutputBuffer(codec, size_t(idx), false);
      if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) { eos = true; return true; }
    }
  }
};

}  // namespace

bool exportMp4(Engine& engine, const std::string& path, int bitrateKbps) {
  const int frames = engine.movieFrames(), fps = engine.movieFps();
  Raster probe = engine.renderFrame(0, 64, 64);
  if (frames <= 0 || probe.rgba.empty()) return false;
  // resolução do filme limitada a 1920 e alinhada a 16 px (exigência de vários encoders)
  int w = 0, h = 0;
  engine.withMovie([&](Movie& m) { w = m.width; h = m.height; });
  const float k = std::min(1.0f, 1920.0f / float(std::max(w, h)));
  w = std::max(16, (int(float(w) * k) / 16) * 16);
  h = std::max(16, (int(float(h) * k) / 16) * 16);

  AMediaFormat* fmt = AMediaFormat_new();
  AMediaFormat_setString(fmt, AMEDIAFORMAT_KEY_MIME, "video/avc");
  AMediaFormat_setInt32(fmt, AMEDIAFORMAT_KEY_WIDTH, w);
  AMediaFormat_setInt32(fmt, AMEDIAFORMAT_KEY_HEIGHT, h);
  AMediaFormat_setInt32(fmt, AMEDIAFORMAT_KEY_BIT_RATE, std::max(500, bitrateKbps) * 1000);
  AMediaFormat_setInt32(fmt, AMEDIAFORMAT_KEY_FRAME_RATE, fps);
  AMediaFormat_setInt32(fmt, AMEDIAFORMAT_KEY_I_FRAME_INTERVAL, 1);
  AMediaFormat_setInt32(fmt, AMEDIAFORMAT_KEY_COLOR_FORMAT, kColorFormatYuv420SemiPlanar);

  Sink sink;
  sink.codec = AMediaCodec_createEncoderByType("video/avc");
  if (!sink.codec) { AMediaFormat_delete(fmt); LOGE("sem encoder H.264"); return false; }
  const media_status_t cs = AMediaCodec_configure(sink.codec, fmt, nullptr, nullptr, AMEDIACODEC_CONFIGURE_FLAG_ENCODE);
  AMediaFormat_delete(fmt);
  const int fd = open(path.c_str(), O_CREAT | O_RDWR | O_TRUNC, 0644);
  if (cs != AMEDIA_OK || fd < 0 || AMediaCodec_start(sink.codec) != AMEDIA_OK) {
    AMediaCodec_delete(sink.codec);
    if (fd >= 0) close(fd);
    return false;
  }
  sink.mux = AMediaMuxer_new(fd, AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4);

  bool ok = sink.mux != nullptr;
  std::vector<std::uint8_t> nv12;
  for (int f = 0; f < frames && ok; ++f) {
    const Raster r = engine.renderFrame(f, w, h);
    rgbaToNv12(r, nv12);
    for (;;) {  // espera um buffer de entrada livre
      const ssize_t in = AMediaCodec_dequeueInputBuffer(sink.codec, 10000);
      if (in >= 0) {
        size_t cap = 0;
        uint8_t* dst = AMediaCodec_getInputBuffer(sink.codec, size_t(in), &cap);
        const size_t n = std::min(cap, nv12.size());
        std::memcpy(dst, nv12.data(), n);
        AMediaCodec_queueInputBuffer(sink.codec, size_t(in), 0, n, uint64_t(f) * 1000000ull / uint64_t(fps), 0);
        break;
      }
      ok = sink.drain(false);
      if (!ok) break;
    }
    if (ok) ok = sink.drain(false);
    engine.setExportProgress((f + 1) * 100 / frames);
  }
  if (ok) {
    for (;;) {
      const ssize_t in = AMediaCodec_dequeueInputBuffer(sink.codec, 10000);
      if (in >= 0) {
        AMediaCodec_queueInputBuffer(sink.codec, size_t(in), 0, 0, uint64_t(frames) * 1000000ull / uint64_t(fps), AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
        break;
      }
      sink.drain(false);
    }
    ok = sink.drain(true);
  }
  AMediaCodec_stop(sink.codec);
  AMediaCodec_delete(sink.codec);
  if (sink.mux) {
    if (sink.started) AMediaMuxer_stop(sink.mux);
    AMediaMuxer_delete(sink.mux);
  }
  close(fd);
  return ok && sink.started;
}

}  // namespace pd
