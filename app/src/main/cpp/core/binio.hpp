#pragma once
// Leitura/escrita binária little-endian com verificação de limites.
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace pd {

class ByteWriter {
 public:
  template <class T>
  void put(T v) {
    static_assert(std::is_trivially_copyable_v<T>);
    const auto* p = reinterpret_cast<const std::uint8_t*>(&v);
    buf.insert(buf.end(), p, p + sizeof(T));
  }
  void str(const std::string& s) {
    put<std::uint32_t>(std::uint32_t(s.size()));
    buf.insert(buf.end(), s.begin(), s.end());
  }
  void bytes(const std::uint8_t* d, std::size_t n) { buf.insert(buf.end(), d, d + n); }
  std::vector<std::uint8_t> buf;
};

class ByteReader {
 public:
  ByteReader(const std::uint8_t* d, std::size_t n) : p_(d), end_(d + n) {}
  template <class T>
  T get() {
    T v{};
    if (std::size_t(end_ - p_) < sizeof(T)) { ok = false; return v; }
    std::memcpy(&v, p_, sizeof(T));
    p_ += sizeof(T);
    return v;
  }
  std::string str() {
    const auto n = get<std::uint32_t>();
    if (!ok || std::size_t(end_ - p_) < n) { ok = false; return {}; }
    std::string s(reinterpret_cast<const char*>(p_), n);
    p_ += n;
    return s;
  }
  const std::uint8_t* take(std::size_t n) {
    if (std::size_t(end_ - p_) < n) { ok = false; return nullptr; }
    const auto* r = p_;
    p_ += n;
    return r;
  }
  bool ok{true};

 private:
  const std::uint8_t* p_;
  const std::uint8_t* end_;
};

}  // namespace pd
