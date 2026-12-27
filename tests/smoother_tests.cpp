// The filter that redraws staircases as slanted edges, on small pictures.
#include "check.h"
#include "engine/smoother.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

using namespace jill;

constexpr std::array<std::uint32_t, 256> kColors = {0xFF000000, 0xFFFFFFFF, 0xFFFF0000, 0xFF000000};

Screen::Page picture(const std::vector<std::string>& lines) {
    Screen::Page page;
    page.width = static_cast<int>(lines.front().size());
    page.pixels.clear();
    for (const std::string& line : lines) {
        for (const char c : line) {
            page.pixels.push_back(static_cast<std::uint8_t>(c - '0'));
        }
    }
    return page;
}

// Whether the filter only enlarged the picture.
bool plain(const Screen::Page& page, int scale) {
    Smoother smoother;
    const auto& pixels = smoother.enlarge(page, kColors, scale);
    CHECK(pixels.size() == page.pixels.size() * static_cast<std::size_t>(scale * scale));
    const int width = page.width * scale;
    for (std::size_t i = 0; i < pixels.size(); ++i) {
        const int x = static_cast<int>(i) % width / scale;
        const int y = static_cast<int>(i) / width / scale;
        if (pixels[i] != kColors[page.pixels[static_cast<std::size_t>(y * page.width + x)]]) {
            return false;
        }
    }
    return true;
}

void test_straight_edges() {
    for (int scale = 1; scale <= Smoother::kMaximumScale; ++scale) {
        CHECK(plain(picture({"0"}), scale));
        CHECK(plain(picture({"000111", "000111", "000111", "000111"}), scale));
        CHECK(plain(picture({"0000", "0000", "1111", "1111"}), scale));
        CHECK(plain(picture({"00000000", "00000000", "00111100", "00111100", "00111100", "00111100", "00000000", "00000000"}), scale)); // a square stays one
        CHECK(plain(picture({"0303", "3030", "0303", "3030"}), scale)); // two indices, the same color
    }
}

void test_slanted_edges() {
    const Screen::Page diagonal = picture({"10000000", "11000000", "11100000", "11110000", "11111000", "11111100", "11111110", "11111111"});
    for (int scale = 2; scale <= Smoother::kMaximumScale; ++scale) {
        CHECK(!plain(diagonal, scale));
        Smoother smoother;
        const auto pixels = smoother.enlarge(diagonal, kColors, scale);
        const int width = diagonal.width * scale;
        const auto level = [&](int x, int y) { return pixels[static_cast<std::size_t>(y * width + x)] & 0xFF; };
        for (int y = 0; y < width; ++y) {
            for (int x = 0; x < width; ++x) {
                CHECK(pixels[static_cast<std::size_t>(y * width + x)] >> 24 == 0xFF);
                CHECK(x == 0 || level(x, y) <= level(x - 1, y)); // from white to black, once
                CHECK(level(x, y) == level(width - 1 - y, width - 1 - x)); // the same on both sides of the diagonal
            }
        }
        // Away from the ends, each line of the edge moves by one small pixel.
        for (int y = 3 * scale; y < 5 * scale; ++y) {
            for (int x = 2 * scale; x < 6 * scale; ++x) {
                CHECK(std::abs(static_cast<int>(level(x, y)) - static_cast<int>(level(x + 1, y + 1))) <= 2); // rounding
            }
        }
    }
}

// No direction is favored: turning the picture turns the result.
void test_turned() {
    const Screen::Page page = picture({"00000000", "01100020", "01111220", "00011120", "00221100", "02200110", "02000010", "00000000"});
    const int size = page.width;
    Screen::Page turned = page;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            turned.pixels[static_cast<std::size_t>(x * size + size - 1 - y)] = page.pixels[static_cast<std::size_t>(y * size + x)];
        }
    }
    constexpr int kScale = 4;
    Smoother smoother;
    const auto first = smoother.enlarge(page, kColors, kScale);
    const auto second = smoother.enlarge(turned, kColors, kScale);
    const int width = size * kScale;
    int different = 0; // where two corners of a pixel overlap, their order counts a little
    for (int y = 0; y < width; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::uint32_t a = first[static_cast<std::size_t>(y * width + x)];
            const std::uint32_t b = second[static_cast<std::size_t>(x * width + width - 1 - y)];
            different += a != b;
        }
    }
    CHECK(different < width * width / 50);
}

void test_colors() {
    const Screen::Page page = picture({"1000", "1100", "1110", "1111"});
    Smoother smoother;
    smoother.enlarge(page, kColors, 3);
    const std::array<std::uint32_t, 256> black{}; // as at the end of a fade
    const auto& faded = smoother.enlarge(page, black, 3);
    CHECK(std::all_of(faded.begin(), faded.end(), [](std::uint32_t pixel) { return pixel == 0; }));
    CHECK_THROWS(smoother.enlarge(page, kColors, 0));
    CHECK_THROWS(smoother.enlarge(page, kColors, Smoother::kMaximumScale + 1));
}

} // namespace

int main() {
    test_straight_edges();
    test_slanted_edges();
    test_turned();
    test_colors();
    std::cout << "Smoother passed\n";
    return 0;
}
