#pragma once

#include "engine/screen.h"

#include <array>
#include <cstdint>
#include <vector>

namespace jill {

// Enlarges a picture by a whole factor and redraws its staircases as slanted edges. Not in the original.
class Smoother {
public:
    static constexpr int kMaximumScale = 6;

    // colors: 0xAARRGGBB for each index. The result has page.width * scale pixels per line; it is valid until the next call.
    const std::vector<std::uint32_t>& enlarge(const Screen::Page& page, const std::array<std::uint32_t, 256>& colors, int scale);

private:
    // How much of each small pixel lies beyond the edge that cuts the lower right corner, out of 256.
    using Coverage = std::array<std::uint16_t, static_cast<std::size_t>(kMaximumScale) * kMaximumScale>;

    void measure_colors(const std::array<std::uint32_t, 256>& colors);
    void measure_edges(int scale);
    int distance(std::uint8_t a, std::uint8_t b) const { return distances_[static_cast<std::size_t>(a) << 8 | b]; }

    std::array<std::uint32_t, 256> colors_{};
    std::vector<int> distances_; // between two indices, as the eye sees them; 0 for the same color
    int scale_ = 0;
    std::array<Coverage, 4> coverages_{}; // +1: the edge goes on to the left, +2: it goes on upwards
    std::vector<std::uint32_t> pixels_;
};

} // namespace jill
