#pragma once
// Escritor JSON mínimo (o estado da UI é enviado ao Kotlin como JSON).
#include <cstdio>
#include <string>

namespace pd {

class JsonWriter {
 public:
  JsonWriter& beginObject() { sep(); s_ += '{'; first_ = true; return *this; }
  JsonWriter& endObject() { s_ += '}'; first_ = false; return *this; }
  JsonWriter& beginArray() { sep(); s_ += '['; first_ = true; return *this; }
  JsonWriter& endArray() { s_ += ']'; first_ = false; return *this; }
  JsonWriter& key(const char* k) { sep(); quote(k); s_ += ':'; first_ = true; return *this; }
  JsonWriter& value(const std::string& v) { sep(); quote(v); return *this; }
  JsonWriter& value(const char* v) { sep(); quote(v); return *this; }
  JsonWriter& value(bool v) { sep(); s_ += v ? "true" : "false"; return *this; }
  JsonWriter& value(int v) { sep(); s_ += std::to_string(v); return *this; }
  JsonWriter& value(unsigned v) { sep(); s_ += std::to_string(v); return *this; }
  JsonWriter& value(long long v) { sep(); s_ += std::to_string(v); return *this; }
  JsonWriter& value(float v) { sep(); char b[40]; std::snprintf(b, sizeof b, "%.5g", double(v)); s_ += b; return *this; }
  template <class V>
  JsonWriter& field(const char* k, const V& v) { key(k); return value(v); }
  const std::string& str() const { return s_; }

 private:
  void sep() { if (!first_) s_ += ','; first_ = false; }
  void quote(const std::string& v) {
    s_ += '"';
    for (char c : v) {
      if (c == '"' || c == '\\') { s_ += '\\'; s_ += c; }
      else if (c == '\n') s_ += "\\n";
      else if (static_cast<unsigned char>(c) < 0x20) s_ += ' ';
      else s_ += c;
    }
    s_ += '"';
  }
  std::string s_;
  bool first_{true};
};

}  // namespace pd
