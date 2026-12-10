#pragma once
#include <string>

#include "engine.hpp"

namespace pd {
// Exporta o filme como MP4 (H.264) usando o MediaCodec/MediaMuxer do NDK. Bloqueante.
bool exportMp4(Engine& engine, const std::string& path, int bitrateKbps);
}  // namespace pd
