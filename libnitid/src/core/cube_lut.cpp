#include "core/cube_lut.hpp"

#include <charconv>
#include <cmath>
#include <fstream>
#include <sstream>

namespace nitid {

namespace {

bool read_float(std::string_view& s, float& out)
{
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    if (s.empty()) return false;
    const auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), out);
    if (ec != std::errc() || !std::isfinite(out)) return false;
    s.remove_prefix(size_t(p - s.data()));
    return true;
}

} // namespace

bool parse_cube_lut(const std::string& text, CubeLut& lut, std::string& error)
{
    CubeLut out;
    std::istringstream in(text);
    std::string line;
    size_t expected = 0, line_no = 0;
    while (std::getline(in, line)) {
        ++line_no;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::string_view s(line);
        while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
        if (s.empty() || s.front() == '#') continue;
        if (s.starts_with("TITLE") || s.starts_with("LUT_1D_INPUT_RANGE") || s.starts_with("LUT_3D_INPUT_RANGE")) continue;
        if (s.starts_with("LUT_1D_SIZE")) {
            error = "1D LUTs are not supported (only LUT_3D_SIZE)";
            return false;
        }
        if (s.starts_with("LUT_3D_SIZE")) {
            s.remove_prefix(11);
            float n = 0;
            if (!read_float(s, n) || n < 2 || n > 129 || n != std::floor(n)) {
                error = "bad LUT_3D_SIZE (line " + std::to_string(line_no) + ")";
                return false;
            }
            out.size = int(n);
            expected = size_t(out.size) * out.size * out.size;
            out.rgb.reserve(expected * 3);
            continue;
        }
        if (s.starts_with("DOMAIN_MIN") || s.starts_with("DOMAIN_MAX")) {
            const bool min = s.starts_with("DOMAIN_MIN");
            s.remove_prefix(10);
            float a = 0, b = 0, c = 0;
            if (!read_float(s, a) || !read_float(s, b) || !read_float(s, c) || a != (min ? 0.0f : 1.0f) ||
                b != (min ? 0.0f : 1.0f) || c != (min ? 0.0f : 1.0f)) {
                error = "only the domain 0..1 is supported (line " + std::to_string(line_no) + ")";
                return false;
            }
            continue;
        }
        float r = 0, g = 0, b = 0;
        if (!out.size || !read_float(s, r) || !read_float(s, g) || !read_float(s, b)) {
            error = (out.size ? "can't read line " : "no LUT_3D_SIZE before line ") + std::to_string(line_no);
            return false;
        }
        out.rgb.insert(out.rgb.end(), {r, g, b});
    }
    if (!out.size) {
        error = "no LUT_3D_SIZE (not a .cube 3D LUT)";
        return false;
    }
    if (out.rgb.size() != expected * 3) {
        error = "expected " + std::to_string(expected) + " entries, found " + std::to_string(out.rgb.size() / 3);
        return false;
    }
    lut = std::move(out);
    return true;
}

bool load_cube_lut(const std::string& path, CubeLut& lut, std::string& error)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        error = "can't open " + path;
        return false;
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    if (!parse_cube_lut(ss.str(), lut, error)) {
        error = path + ": " + error;
        return false;
    }
    return true;
}

} // namespace nitid
