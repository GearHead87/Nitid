#pragma once

// 3D LUT files in the .cube format (Adobe / Resolve): "LUT_3D_SIZE N", optional DOMAIN_MIN / DOMAIN_MAX (0..1 only),
// TITLE and comments, then N^3 lines "r g b" with red changing fastest.
#include <string>
#include <vector>

namespace nitid {

struct CubeLut {
    int size = 0;              // N
    std::vector<float> rgb;    // N^3 * 3 values, red fastest
};

// Reads `path`. On failure returns false and sets `error`. Accepts sizes 2..129.
bool load_cube_lut(const std::string& path, CubeLut& lut, std::string& error);
// The same from text (for tests).
bool parse_cube_lut(const std::string& text, CubeLut& lut, std::string& error);

} // namespace nitid
