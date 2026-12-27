#include "engine/screen.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace jill {
namespace {

constexpr int kSkip = -1;
constexpr int kOpaque = 0x4000; // shape flag: copy every pixel, as for map cells

int font_step(int font) {
    return font == 1 ? 8 : font == 2 ? 6 : 0;
}

} // namespace

Screen::Screen(const ShapeFile& shapes) : shapes_(shapes) {}

void Screen::set_width(int width) {
    for (Page& page : pages_) {
        page.width = width;
        page.pixels.assign(static_cast<std::size_t>(width) * kHeight, 0);
    }
}

void Screen::set_page_mode(bool paged) {
    paged_ = paged;
    if (paged) {
        drawn_ = 1 - shown_;
        target() = visible();
    } else {
        drawn_ = shown_;
    }
}

void Screen::flip() {
    shown_ = 1 - shown_;
    drawn_ = 1 - drawn_;
}

void Screen::shape(const Viewport& viewport, int number, int x, int y) {
    const bool opaque = (number & kOpaque) != 0;
    const int table_number = (number >> 8) & 0xFF & ~(kOpaque >> 8);
    if (table_number <= 0 || table_number >= 0x40) {
        return;
    }
    const ShapeTable& table = shapes_.tables[static_cast<std::size_t>(table_number)];
    const std::size_t index = static_cast<std::size_t>(number & 0xFF);
    if (index >= table.shapes.size()) {
        return;
    }
    const Shape& shape = table.shapes[index];
    const bool font = (table.flags & ShapeTable::kFont) != 0;
    x -= viewport.ox;
    y -= viewport.oy;
    const int left = std::max({x, 0, -viewport.x});
    const int top = std::max({y, 0, -viewport.y});
    const int right = std::min({x + shape.width, viewport.xl, width() - viewport.x});
    const int bottom = std::min({y + shape.height, viewport.yl, kHeight - viewport.y});
    Page& page = target();
    for (int row = top; row < bottom; ++row) {
        const std::uint8_t* source = shape.pixels.data() + (row - y) * shape.width + (left - x);
        std::uint8_t* output = page.pixels.data() + (viewport.y + row) * page.width + viewport.x + left;
        for (int column = left; column < right; ++column, ++source, ++output) {
            if (opaque) {
                *output = *source;
            } else if (font) {
                const int color = *source < font_colors_.size() ? font_colors_[*source] : kSkip;
                if (color != kSkip) {
                    *output = static_cast<std::uint8_t>(color);
                }
            } else if (*source != 0) {
                *output = *source;
            }
        }
    }
}

void Screen::clear(const Viewport& viewport) {
    const int right = std::min(viewport.x + (viewport.xl & ~7), width());
    const int bottom = std::min(viewport.y + viewport.yl, kHeight);
    Page& page = target();
    for (int y = std::max(viewport.y, 0); y < bottom; ++y) {
        for (int x = std::max(viewport.x, 0); x < right; ++x) {
            page.pixels[static_cast<std::size_t>(y * page.width + x)] = static_cast<std::uint8_t>(viewport.back);
        }
    }
}

void Screen::scroll(const Viewport& viewport, int dx, int dy) {
    // Uncovered pixels keep their old value; the caller redraws them.
    const int left = std::max(0, -dx);
    const int right = viewport.xl - std::max(0, dx);
    const int height = std::min(viewport.yl, viewport.xl); // the original clamps rows with the width
    const int top = std::max(0, -dy);
    const int bottom = height - std::max(0, dy);
    if (left >= right || top >= bottom) {
        return;
    }
    Page& page = target();
    const auto row_at = [&](int y) { return page.pixels.data() + (viewport.y + y) * page.width + viewport.x; };
    for (int i = 0; i < bottom - top; ++i) {
        const int y = dy > 0 ? bottom - 1 - i : top + i;
        std::uint8_t* source = row_at(y) + left;
        std::uint8_t* output = row_at(y + dy) + left + dx;
        std::memmove(output, source, static_cast<std::size_t>(right - left));
    }
}

void Screen::font_color(Viewport& viewport, int color, int back) {
    const int number = std::abs(color);
    const int hi = (number & 7) + 8;
    const int lo = number == 0 ? 0 : hi;
    font_colors_ = {kSkip, hi, lo, back == -1 ? kSkip : back};
    viewport.hi = hi;
    viewport.back = back;
    font_hi_ = hi;
    font_back_ = back;
}

void Screen::print(Viewport& viewport, int x, int y, int font, std::string_view text) {
    if (viewport.hi != font_hi_ || viewport.back != font_back_) {
        font_color(viewport, viewport.hi, viewport.back);
    }
    const int step = font_step(font);
    if (step == 0) {
        return;
    }
    for (const char character : text) {
        shape(viewport, font * 0x100 + (character & 0x7F), x, y);
        x += step;
    }
}

Window Screen::make_window(int x, int y, int xl, int yl, int side, int side_top, int flags) {
    const bool thin = (flags & 2) != 0;
    Window window;
    window.flags = flags;
    window.xl = xl;
    window.yl = yl;
    window.side = side;
    window.side_top = side_top;
    window.border = {x * 8, y, xl * 16 + 16, yl * 16 + (thin ? 16 : 28), 0, 0, 1, 0};
    window.inner = {x * 8 + 8, y + (thin ? 8 : 16), xl * 16, yl * 16, 0, 0, 1, 0};
    if (side != 0) {
        window.inner.xl -= side * 16 + 8;
        window.inner.x += side * 16 + 8;
    }
    window.top = {x * 8 + 8, y + 16, side * 16, side_top * 16 + 5, 0, 0, 1, 8};
    window.bottom = {x * 8 + 8, side_top * 16 + y + 27, side * 16, (yl - side_top) * 16 - 11, 0, 0, 1, 8};
    return window;
}

void Screen::draw_window(Window& window) {
    const Viewport& vp = window.border;
    clear(vp);
    const int width = window.xl * 16;
    const int height = window.yl * 16;
    if ((window.flags & 2) != 0) {
        shape(vp, 0x4701, 0, 0);
        shape(vp, 0x4703, width + 8, 0);
        shape(vp, 0x4706, 0, height + 8);
        shape(vp, 0x4708, width + 8, height + 8);
        for (int i = 1; i < window.xl * 2 + 1; ++i) {
            shape(vp, 0x4702, i * 8, 0);
            shape(vp, 0x4707, i * 8, height + 8);
        }
        for (int i = 1; i < window.yl * 2 + 1; ++i) {
            shape(vp, 0x4704, 0, i * 8);
            shape(vp, 0x4705, width + 8, i * 8);
        }
        for (int i = 0; i < window.xl * 2; ++i) {
            for (int j = 0; j < window.yl * 2; ++j) {
                shape(window.inner, 0x4709, i * 8, j * 8);
            }
        }
        return;
    }
    shape(vp, 0x4302, 0, 0);
    shape(vp, 0x4307, width + 8, height + 16);
    shape(vp, 0x4305, 0, height + 16);
    for (int i = 0; i < window.xl; ++i) {
        if (window.side != i || i == 0) {
            shape(vp, 0x4304, i * 16 + 8, 0);
            shape(vp, 0x4306, i * 16 + 8, height + 16);
        }
    }
    shape(vp, 0x4303, width + 8, 0);
    for (int i = 0; i < window.yl; ++i) {
        shape(vp, 0x4301, width + 8, i * 16 + 16);
        if (i == 0 || window.side_top != i) {
            shape(vp, 0x4300, 0, i * 16 + 16);
        }
    }
    if ((window.flags & 1) != 0) {
        shape(vp, 0x430E, width + 8, 0x20);
        shape(vp, 0x430F, width + 8, height - 16);
    }
    if (window.side > 0) {
        const int side = window.side * 16 + 8;
        shape(vp, 0x430A, side, 0);
        for (int i = 0; i < window.yl; ++i) {
            if (i == 0 || window.side_top != i) {
                shape(vp, 0x4309, side, i * 16 + 16);
            }
        }
        shape(vp, 0x4308, side, height + 16);
        if (window.side_top > 0) {
            const int split = window.side_top * 16 + 16;
            shape(vp, 0x430D, 0, split);
            for (int i = 0; i < window.side; ++i) {
                shape(vp, 0x430C, i * 16 + 8, split);
            }
            shape(vp, 0x430B, side, split);
        }
    }
}

void Screen::title_center(Window& window, std::string_view text) {
    const int length = static_cast<int>(text.size());
    print(window.border, (window.xl * 16 + window.side * 16) / 2 + 16 - length * 4, 4, 1, text);
}

void Screen::title_top(Window& window, std::string_view text) {
    print(window.border, window.side * 16 / 2 + 8 - static_cast<int>(text.size()) * 3, 5, 2, text);
}

void Screen::title_bottom(Window& window, std::string_view text) {
    print(window.border, window.side * 16 / 2 + 8 - static_cast<int>(text.size()) * 3, window.yl * 16 + 0x13, 2, text);
}

} // namespace jill
