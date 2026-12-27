#include "engine/smoother.h"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace jill {
namespace {

std::uint32_t mix(std::uint32_t from, std::uint32_t to, std::uint32_t amount) {
    const std::uint32_t rest = 256 - amount;
    const std::uint32_t red_blue = ((from & 0xFF00FF) * rest + (to & 0xFF00FF) * amount) >> 8 & 0xFF00FF;
    const std::uint32_t green = ((from & 0x00FF00) * rest + (to & 0x00FF00) * amount) >> 8 & 0x00FF00;
    return (from & 0xFF000000) | red_blue | green;
}

} // namespace

// Brightness counts far more than hue.
void Smoother::measure_colors(const std::array<std::uint32_t, 256>& colors) {
    if (!distances_.empty() && colors == colors_) {
        return;
    }
    colors_ = colors;
    distances_.resize(256 * 256);
    for (std::size_t a = 0; a < 256; ++a) {
        for (std::size_t b = 0; b < a; ++b) {
            const auto difference = [&](int shift) {
                return static_cast<int>(colors[a] >> shift & 0xFF) - static_cast<int>(colors[b] >> shift & 0xFF);
            };
            const int red = difference(16);
            const int green = difference(8);
            const int blue = difference(0);
            const int brightness = 299 * red + 587 * green + 114 * blue;
            // Only equal colors are at no distance.
            const int value = (48 * std::abs(brightness) + 4 * std::abs(1000 * blue - brightness) + 4 * std::abs(1000 * red - brightness)) / 1000;
            distances_[a << 8 | b] = distances_[b << 8 | a] = value;
        }
    }
}

// The edge goes through the middle of the two sides of the corner, or to the far end of one when it is less steep.
void Smoother::measure_edges(int scale) {
    if (scale == scale_) {
        return;
    }
    scale_ = scale;
    constexpr int kSamples = 16; // per side of a small pixel
    const int side = 2 * kSamples * scale; // of the whole pixel, in half steps between samples
    const auto weight = [](int position) { return position > 0 ? 2 : position == 0 ? 1 : 0; }; // half when on the edge itself
    for (std::size_t shape = 0; shape < coverages_.size(); ++shape) {
        for (int row = 0; row < scale; ++row) {
            for (int column = 0; column < scale; ++column) {
                int beyond = 0;
                for (int i = 0; i < kSamples * kSamples; ++i) {
                    const int x = 2 * (column * kSamples + i % kSamples) + 1;
                    const int y = 2 * (row * kSamples + i / kSamples) + 1;
                    int most = weight(2 * (x + y) - 3 * side);
                    most = (shape & 1) != 0 ? std::max(most, weight(x + 2 * y - 2 * side)) : most;
                    most = (shape & 2) != 0 ? std::max(most, weight(2 * x + y - 2 * side)) : most;
                    beyond += most;
                }
                coverages_[shape][static_cast<std::size_t>(row * scale + column)] = static_cast<std::uint16_t>(beyond / 2);
            }
        }
    }
}

// The rules are those of the xBR filter by Hyllian. For the lower right corner of the pixel e:
//
//        b  c
//     d  e  f  f4
//     g  h  i  i4
//        h5 i5
//
// an edge goes from h to f when colors change less along that diagonal than along the other one, from e to i.
const std::vector<std::uint32_t>& Smoother::enlarge(const Screen::Page& page, const std::array<std::uint32_t, 256>& colors, int scale) {
    if (scale < 1 || scale > kMaximumScale) {
        throw std::invalid_argument("Smoother scale");
    }
    measure_colors(colors);
    measure_edges(scale);

    const int width = page.width;
    const int height = static_cast<int>(page.pixels.size()) / width;
    const int last = scale - 1;
    const std::ptrdiff_t line = static_cast<std::ptrdiff_t>(width) * scale;
    pixels_.resize(page.pixels.size() * static_cast<std::size_t>(scale * scale));

    const auto at = [&](int x, int y) {
        return page.pixels[static_cast<std::size_t>(std::clamp(y, 0, height - 1) * width + std::clamp(x, 0, width - 1))];
    };
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::uint8_t e = at(x, y);
            std::uint32_t* const block = pixels_.data() + y * line * scale + static_cast<std::ptrdiff_t>(x) * scale;
            for (int row = 0; row < scale; ++row) {
                std::fill_n(block + row * line, scale, colors[e]);
            }
            const std::array<bool, 4> differs = {distance(e, at(x + 1, y)) != 0, distance(e, at(x, y + 1)) != 0,
                                                 distance(e, at(x - 1, y)) != 0, distance(e, at(x, y - 1)) != 0};
            // Each corner in turn: right and down become down and left, and so on.
            int right_x = 1;
            int right_y = 0;
            for (std::size_t corner = 0; corner < 4; ++corner) {
                const int rx = right_x;
                const int ry = right_y;
                const int dx = -ry; // down
                const int dy = rx;
                right_x = dx;
                right_y = dy;
                if (!differs[corner] || !differs[(corner + 1) % 4]) {
                    continue;
                }
                const auto near = [&](int right, int down) { return at(x + right * rx + down * dx, y + right * ry + down * dy); };
                const std::uint8_t b = near(0, -1);
                const std::uint8_t c = near(1, -1);
                const std::uint8_t d = near(-1, 0);
                const std::uint8_t f = near(1, 0);
                const std::uint8_t g = near(-1, 1);
                const std::uint8_t h = near(0, 1);
                const std::uint8_t i = near(1, 1);
                const std::uint8_t f4 = near(2, 0);
                const std::uint8_t i4 = near(2, 1);
                const std::uint8_t h5 = near(0, 2);
                const std::uint8_t i5 = near(1, 2);
                const int along = distance(e, c) + distance(e, g) + distance(i, h5) + distance(i, f4) + 4 * distance(h, f);
                const int across = distance(h, d) + distance(h, i5) + distance(f, i4) + distance(f, b) + 4 * distance(e, i);
                if (along >= across) {
                    continue;
                }
                // Leaves alone the corners of what is really square.
                const auto alone = [&](std::uint8_t side, std::uint8_t first, std::uint8_t second) {
                    return distance(side, first) != 0 && distance(side, second) != 0;
                };
                const bool slanted = distance(e, g) == 0 || distance(e, c) == 0 || alone(f, b, c) || alone(h, d, g) ||
                                     (distance(e, i) == 0 && (alone(f, f4, i4) || alone(h, h5, i5)));
                if (!slanted) {
                    continue;
                }
                const int left = distance(f, g);
                const int up = distance(h, c);
                std::size_t shape = 0;
                shape |= 2 * left <= up && distance(e, g) != 0 && distance(d, g) != 0 ? 1U : 0U;
                shape |= 2 * up <= left && distance(e, c) != 0 && distance(b, c) != 0 ? 2U : 0U;
                const std::uint32_t color = colors[distance(e, f) <= distance(e, h) ? f : h];
                for (int down = 0; down < scale; ++down) {
                    for (int right = 0; right < scale; ++right) {
                        const std::uint32_t amount = coverages_[shape][static_cast<std::size_t>(down * scale + right)];
                        if (amount == 0) {
                            continue;
                        }
                        const int column = (rx + dx > 0 ? 0 : last) + right * rx + down * dx;
                        const int row = (ry + dy > 0 ? 0 : last) + right * ry + down * dy;
                        std::uint32_t& pixel = block[row * line + column];
                        pixel = mix(pixel, color, amount);
                    }
                }
            }
        }
    }
    return pixels_;
}

} // namespace jill
