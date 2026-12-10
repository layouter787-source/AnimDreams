#pragma once
// Formato de projeto .pdream (binário, tiles com RLE) e utilidades da Theater.
#include <string>
#include <vector>

#include "model.hpp"

namespace pd {

std::vector<std::uint8_t> serializeMovie(const Movie& m);
bool deserializeMovie(const std::uint8_t* data, std::size_t size, Movie& out);
bool saveMovieFile(const Movie& m, const std::string& path);
bool loadMovieFile(const std::string& path, Movie& out);

}  // namespace pd
