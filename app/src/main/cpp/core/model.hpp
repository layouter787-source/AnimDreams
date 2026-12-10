#pragma once
// Modelo do filme: Tracks -> Contents (Flipbook / Drawing) -> faixas do Flipbook -> quadros.
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "bitmap.hpp"
#include "keyframes.hpp"
#include "math.hpp"

namespace pd {

enum class Blend : std::uint8_t { Normal, Multiply, Screen, Add };
enum class ContentType : std::uint8_t { Flipbook, Drawing };

struct Frame {
  int start{};
  int dur{1};
  Id art{0};
};

struct FlipTrack {
  std::string name;
  std::uint8_t color{0};
  bool visible{true};
  float opacity{1};
  Blend blend{Blend::Normal};
  std::vector<Frame> frames;  // ordenados, sem sobreposição; lacuna = célula vazia
};

struct Content {
  Id id{};
  ContentType type{ContentType::Flipbook};
  std::string name;
  int start{0};
  int dur{12};
  bool visible{true};
  Params base{0, 0, 1, 1, 0};  // posição/escala/rotação do Compose (somada aos keyframes)
  std::vector<FlipTrack> ftracks;
  Id art{0};  // só para Drawing
  std::vector<KeyTrack> keys;
  int end() const { return start + dur; }
  KeyTrack* keyTrack(KeyKind k);
  const KeyTrack* keyTrack(KeyKind k) const;
  KeyTrack& ensureKeyTrack(KeyKind k);
};

struct AudioClip {
  Id id{};
  std::string name;
  std::string path;
  int start{};
  int dur{1};
  float gain{1.0f};
  int end() const { return start + dur; }
};

struct Track {
  Id id{};
  std::string name;
  bool visible{true};
  std::vector<Content> contents;
};

struct Structure {
  std::vector<Track> tracks;  // tracks[0] = topo da timeline = frente do palco
  std::vector<AudioClip> audioClips;
};

struct Movie {
  std::string name{"Untitled"};
  int fps{12};
  int width{1920};
  int height{1080};
  Structure s;
  std::unordered_map<Id, std::shared_ptr<Bitmap>> arts;
  Id nextId{1};

  Id newId() { return nextId++; }
  Id newArt();                 // bitmap vazio com o tamanho do palco
  Id cloneArt(Id src);         // cópia profunda
  Bitmap* art(Id id) const;
  int duration() const;        // fim do último content (mínimo 1 s)
};

}  // namespace pd
