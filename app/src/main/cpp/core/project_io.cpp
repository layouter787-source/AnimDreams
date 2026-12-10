#include "project_io.hpp"

#include <fstream>

#include "binio.hpp"

namespace pd {
namespace {

constexpr std::uint32_t kMagic = 0x4D524450;  // "PDRM"
constexpr std::uint32_t kVersion = 2;

void writeRle(ByteWriter& w, const std::uint8_t* px) {
  ByteWriter tmp;
  std::size_t i = 0;
  const std::size_t n = kTile * kTile;
  while (i < n) {
    std::size_t run = 1;
    while (i + run < n && run < 255 && std::memcmp(px + i * 4, px + (i + run) * 4, 4) == 0) ++run;
    tmp.put<std::uint8_t>(std::uint8_t(run));
    tmp.bytes(px + i * 4, 4);
    i += run;
  }
  w.put<std::uint32_t>(std::uint32_t(tmp.buf.size()));
  w.bytes(tmp.buf.data(), tmp.buf.size());
}

bool readRle(ByteReader& r, Tile& t) {
  const auto len = r.get<std::uint32_t>();
  const std::uint8_t* d = r.take(len);
  if (!r.ok || !d) return false;
  std::size_t out = 0, pos = 0;
  while (pos + 5 <= len && out < std::size_t(kTile) * kTile) {
    const int run = d[pos];
    for (int k = 0; k < run && out < std::size_t(kTile) * kTile; ++k, ++out) std::memcpy(&t.px[out * 4], d + pos + 1, 4);
    pos += 5;
  }
  return out == std::size_t(kTile) * kTile;
}

}  // namespace

std::vector<std::uint8_t> serializeMovie(const Movie& m) {
  ByteWriter w;
  w.put(kMagic); w.put(kVersion);
  w.str(m.name);
  w.put<std::int32_t>(m.fps); w.put<std::int32_t>(m.width); w.put<std::int32_t>(m.height);
  w.put<std::uint32_t>(m.nextId);
  w.put<std::uint32_t>(std::uint32_t(m.s.tracks.size()));
  for (const auto& t : m.s.tracks) {
    w.put<std::uint32_t>(t.id); w.str(t.name); w.put<std::uint8_t>(t.visible);
    w.put<std::uint32_t>(std::uint32_t(t.contents.size()));
    for (const auto& c : t.contents) {
      w.put<std::uint32_t>(c.id); w.put<std::uint8_t>(std::uint8_t(c.type)); w.str(c.name);
      w.put<std::int32_t>(c.start); w.put<std::int32_t>(c.dur); w.put<std::uint8_t>(c.visible);
      for (float f : c.base) w.put(f);
      w.put<std::uint32_t>(c.art);
      w.put<std::uint32_t>(std::uint32_t(c.ftracks.size()));
      for (const auto& ft : c.ftracks) {
        w.str(ft.name); w.put<std::uint8_t>(ft.color); w.put<std::uint8_t>(ft.visible);
        w.put(ft.opacity); w.put<std::uint8_t>(std::uint8_t(ft.blend));
        w.put<std::uint32_t>(std::uint32_t(ft.frames.size()));
        for (const auto& f : ft.frames) { w.put<std::int32_t>(f.start); w.put<std::int32_t>(f.dur); w.put<std::uint32_t>(f.art); }
      }
      w.put<std::uint32_t>(std::uint32_t(c.keys.size()));
      for (const auto& kt : c.keys) {
        w.put<std::uint8_t>(std::uint8_t(kt.kind));
        w.put<std::uint32_t>(std::uint32_t(kt.keys.size()));
        for (const auto& k : kt.keys) {
          w.put<std::int32_t>(k.frame);
          for (float f : k.v) w.put(f);
          w.put<std::uint8_t>(std::uint8_t(k.ease));
        }
      }
    }
  }
  w.put<std::uint32_t>(std::uint32_t(m.arts.size()));
  for (const auto& [id, bm] : m.arts) {
    std::uint32_t count = 0;
    bm->forEachTile([&](int, int, const Tile&) { ++count; });
    w.put<std::uint32_t>(id); w.put<std::uint32_t>(count);
    bm->forEachTile([&](int tx, int ty, const Tile& t) {
      w.put<std::int32_t>(tx); w.put<std::int32_t>(ty);
      writeRle(w, t.px.data());
    });
  }
  w.put<std::uint32_t>(std::uint32_t(m.s.audioClips.size()));
  for (const auto& a : m.s.audioClips) {
    w.put<std::uint32_t>(a.id); w.str(a.name); w.str(a.path);
    w.put<std::int32_t>(a.start); w.put<std::int32_t>(a.dur); w.put(a.gain);
  }
  return std::move(w.buf);
}

bool deserializeMovie(const std::uint8_t* data, std::size_t size, Movie& out) {
  ByteReader r(data, size);
  if (r.get<std::uint32_t>() != kMagic) return false;
  const std::uint32_t version = r.get<std::uint32_t>();
  if (version < 1 || version > kVersion) return false;
  Movie m;
  m.name = r.str();
  m.fps = r.get<std::int32_t>(); m.width = r.get<std::int32_t>(); m.height = r.get<std::int32_t>();
  m.nextId = r.get<std::uint32_t>();
  if (!r.ok || m.fps < 1 || m.width < 16 || m.height < 16 || m.width > 8192 || m.height > 8192) return false;
  const auto nt = r.get<std::uint32_t>();
  for (std::uint32_t i = 0; i < nt && r.ok; ++i) {
    Track t;
    t.id = r.get<std::uint32_t>(); t.name = r.str(); t.visible = r.get<std::uint8_t>() != 0;
    const auto nc = r.get<std::uint32_t>();
    for (std::uint32_t j = 0; j < nc && r.ok; ++j) {
      Content c;
      c.id = r.get<std::uint32_t>(); c.type = ContentType(r.get<std::uint8_t>()); c.name = r.str();
      c.start = r.get<std::int32_t>(); c.dur = r.get<std::int32_t>(); c.visible = r.get<std::uint8_t>() != 0;
      for (float& f : c.base) f = r.get<float>();
      c.art = r.get<std::uint32_t>();
      const auto nf = r.get<std::uint32_t>();
      for (std::uint32_t a = 0; a < nf && r.ok; ++a) {
        FlipTrack ft;
        ft.name = r.str(); ft.color = r.get<std::uint8_t>(); ft.visible = r.get<std::uint8_t>() != 0;
        ft.opacity = r.get<float>(); ft.blend = Blend(r.get<std::uint8_t>());
        const auto nfr = r.get<std::uint32_t>();
        for (std::uint32_t b = 0; b < nfr && r.ok; ++b) {
          Frame f;
          f.start = r.get<std::int32_t>(); f.dur = r.get<std::int32_t>(); f.art = r.get<std::uint32_t>();
          ft.frames.push_back(f);
        }
        c.ftracks.push_back(std::move(ft));
      }
      const auto nk = r.get<std::uint32_t>();
      for (std::uint32_t a = 0; a < nk && r.ok; ++a) {
        KeyTrack kt;
        kt.kind = KeyKind(r.get<std::uint8_t>());
        const auto n = r.get<std::uint32_t>();
        for (std::uint32_t b = 0; b < n && r.ok; ++b) {
          Key k;
          k.frame = r.get<std::int32_t>();
          for (float& f : k.v) f = r.get<float>();
          k.ease = Easing(r.get<std::uint8_t>());
          kt.keys.push_back(k);
        }
        c.keys.push_back(std::move(kt));
      }
      t.contents.push_back(std::move(c));
    }
    m.s.tracks.push_back(std::move(t));
  }
  const auto na = r.get<std::uint32_t>();
  for (std::uint32_t i = 0; i < na && r.ok; ++i) {
    const Id id = r.get<std::uint32_t>();
    const auto count = r.get<std::uint32_t>();
    auto bm = std::make_shared<Bitmap>(m.width, m.height);
    for (std::uint32_t k = 0; k < count && r.ok; ++k) {
      const int tx = r.get<std::int32_t>(), ty = r.get<std::int32_t>();
      if (tx < 0 || ty < 0 || tx >= bm->tilesX() || ty >= bm->tilesY()) return false;
      if (!readRle(r, bm->ensure(tx, ty))) return false;
    }
    m.arts[id] = std::move(bm);
  }
  if (version >= 2) {
    const auto audioCount = r.get<std::uint32_t>();
    if (audioCount > 10000) return false;
    for (std::uint32_t i = 0; i < audioCount && r.ok; ++i) {
      AudioClip a;
      a.id = r.get<std::uint32_t>(); a.name = r.str(); a.path = r.str();
      a.start = r.get<std::int32_t>(); a.dur = r.get<std::int32_t>(); a.gain = r.get<float>();
      if (a.start < 0 || a.dur < 1 || a.gain < 0.0f || a.gain > 2.0f) return false;
      m.s.audioClips.push_back(std::move(a));
    }
  }
  if (!r.ok) return false;
  out = std::move(m);
  return true;
}

bool saveMovieFile(const Movie& m, const std::string& path) {
  const auto bytes = serializeMovie(m);
  const std::string tmp = path + ".tmp";
  {
    std::ofstream f(tmp, std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    if (!f) return false;
  }
  return std::rename(tmp.c_str(), path.c_str()) == 0;
}

bool loadMovieFile(const std::string& path, Movie& out) {
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f) return false;
  const auto n = std::size_t(f.tellg());
  f.seekg(0);
  std::vector<std::uint8_t> buf(n);
  f.read(reinterpret_cast<char*>(buf.data()), std::streamsize(n));
  return f && deserializeMovie(buf.data(), buf.size(), out);
}

}  // namespace pd
