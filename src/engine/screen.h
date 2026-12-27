#pragma once

#include "core/formats.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace jill {

// A clipped rectangle of the page, with its scroll origin and text colors.
struct Viewport {
    int x = 0;
    int y = 0;
    int xl = 0;
    int yl = 0;
    int ox = 0;
    int oy = 0;
    int hi = 1;
    int back = 0;
};

struct Window {
    int flags = 0;
    int xl = 0; // inner size in 16-pixel units
    int yl = 0;
    int side = 0;     // width of the left column, in 16-pixel units
    int side_top = 0; // height of its upper part
    Viewport border;
    Viewport inner;
    Viewport top;
    Viewport bottom;
};

// The two 320x200 VGA pages of the original, addressed as linear 8-bit pixels. They can be made wider.
class Screen {
public:
    static constexpr int kWidth = 320;
    static constexpr int kHeight = 200;
    static constexpr int kMaximumWidth = 1280; // a wide picture grows by whole cells
    struct Page {
        int width = kWidth;
        std::vector<std::uint8_t> pixels = std::vector<std::uint8_t>(static_cast<std::size_t>(kWidth) * kHeight);
    };

    explicit Screen(const ShapeFile& shapes);

    const Page& visible() const noexcept { return pages_[static_cast<std::size_t>(shown_)]; }
    const Page& drawn() const noexcept { return pages_[static_cast<std::size_t>(drawn_)]; }
    int draw_page() const noexcept { return drawn_; }
    bool paged() const noexcept { return paged_; }
    int width() const noexcept { return pages_[0].width; }
    void set_width(int width); // clears both pages

    void set_page_mode(bool paged);
    void flip();
    void draw_on_visible() noexcept { drawn_ = shown_; }
    void draw_on_page(int page) noexcept { drawn_ = page; }

    void shape(const Viewport& viewport, int shape, int x, int y);
    void clear(const Viewport& viewport);
    void scroll(const Viewport& viewport, int dx, int dy);

    void font_color(Viewport& viewport, int color, int back);
    void print(Viewport& viewport, int x, int y, int font, std::string_view text);

    static Window make_window(int x, int y, int xl, int yl, int side, int side_top, int flags);
    void draw_window(Window& window);
    void title_center(Window& window, std::string_view text);
    void title_top(Window& window, std::string_view text);
    void title_bottom(Window& window, std::string_view text);

private:
    Page& target() noexcept { return pages_[static_cast<std::size_t>(drawn_)]; }

    const ShapeFile& shapes_;
    std::array<Page, 2> pages_{};
    int shown_ = 0;
    int drawn_ = 0;
    bool paged_ = false;
    int font_hi_ = 0;
    int font_back_ = 0;
    std::array<int, 4> font_colors_{};
};

} // namespace jill
