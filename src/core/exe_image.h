#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace jill {

// Read-only view of an original MZ executable and of the Turbo Debugger (TDINFO) symbols appended to
// it. The program is only parsed: palette, menus and messages are looked up by symbol name.
class ExeImage {
public:
    explicit ExeImage(std::vector<std::byte> data);

    bool has_symbol(std::string_view name) const;
    std::size_t symbol_count() const noexcept { return symbols_.size(); }

    std::span<const std::byte> bytes(std::string_view symbol, std::size_t offset, std::size_t count) const;
    int word(std::string_view symbol, std::size_t index = 0) const; // sign-extended 16-bit value
    int byte(std::string_view symbol, std::size_t index = 0) const; // unsigned
    std::string text(std::string_view symbol) const;                  // NUL-terminated array
    std::string far_text(std::string_view symbol, std::size_t index = 0) const; // via a table of far pointers

private:
    std::size_t locate(std::string_view symbol) const;
    std::string text_at(std::size_t position) const;

    std::vector<std::byte> data_;
    std::size_t image_ = 0; // first byte after the MZ header
    std::size_t image_end_ = 0;
    std::map<std::string, std::size_t, std::less<>> symbols_;
};

} // namespace jill
