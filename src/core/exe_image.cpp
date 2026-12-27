#include "core/exe_image.h"

#include "core/binary_reader.h"

#include <stdexcept>

namespace jill {
namespace {

constexpr std::uint16_t kDebugMagic = 0x52FB;
constexpr std::size_t kSymbolSize = 9;
constexpr std::size_t kFirstTableOffset = 0x20;
constexpr std::size_t kLastTableOffset = 0x200;
constexpr std::size_t kMaximumText = 4096;

std::uint16_t u16(std::span<const std::byte> data, std::size_t offset) {
    BinaryReader reader(data);
    reader.seek(offset);
    return reader.read_u16_le();
}

} // namespace

ExeImage::ExeImage(std::vector<std::byte> data) : data_(std::move(data)) {
    BinaryReader header(data_);
    if (header.read_u16_le() != 0x5A4D) {
        throw std::runtime_error("Not an MZ executable");
    }
    const std::size_t last_page = header.read_u16_le();
    const std::size_t pages = header.read_u16_le();
    header.skip(2);
    image_ = std::size_t{header.read_u16_le()} * 16;
    if (pages == 0 || last_page >= 512) {
        throw std::runtime_error("Invalid MZ header");
    }
    image_end_ = pages * 512 - (last_page == 0 ? 0 : 512 - last_page);
    if (image_ > image_end_ || image_end_ > data_.size()) {
        throw std::runtime_error("Truncated MZ image");
    }

    const auto debug = std::span<const std::byte>(data_).subspan(image_end_);
    BinaryReader info(debug);
    if (debug.size() < kFirstTableOffset || info.read_u16_le() != kDebugMagic) {
        throw std::runtime_error("Executable has no TDINFO symbols");
    }
    info.skip(2);
    const std::size_t pool_size = info.read_u32_le();
    const std::size_t name_count = info.read_u16_le();
    info.skip(4);
    const std::size_t symbol_count = info.read_u16_le();
    if (pool_size > debug.size() || symbol_count == 0) {
        throw std::runtime_error("Invalid TDINFO header");
    }

    std::vector<std::string_view> names = {std::string_view{}};
    const auto pool = debug.subspan(debug.size() - pool_size);
    const std::string_view characters(reinterpret_cast<const char*>(pool.data()), pool.size());
    for (std::size_t begin = 0; begin < characters.size() && names.size() <= name_count;) {
        const std::size_t end = characters.find('\0', begin);
        names.push_back(characters.substr(begin, end - begin));
        if (end == std::string_view::npos) {
            break;
        }
        begin = end + 1;
    }

    // The table position depends on the TDINFO revision: take the first offset where every record is
    // plausible (valid name index, address inside the real-mode memory, nearly all records named).
    const auto plausible = [&](std::size_t table) {
        if (table + symbol_count * kSymbolSize > debug.size()) {
            return false;
        }
        std::size_t named = 0;
        for (std::size_t i = 0; i < symbol_count; ++i) {
            const std::size_t at = table + i * kSymbolSize;
            const std::size_t name = u16(debug, at);
            const std::size_t address = std::size_t{u16(debug, at + 6)} * 16 + u16(debug, at + 4);
            if (name >= names.size() || address > 0xA0000) {
                return false;
            }
            named += name != 0;
        }
        return named * 100 >= symbol_count * 95;
    };
    std::size_t table = kFirstTableOffset;
    while (table < kLastTableOffset && !plausible(table)) {
        ++table;
    }
    if (table == kLastTableOffset) {
        throw std::runtime_error("TDINFO symbol table not found");
    }
    for (std::size_t i = 0; i < symbol_count; ++i) {
        const std::size_t at = table + i * kSymbolSize;
        const std::string_view name = names[u16(debug, at)];
        const bool is_static = debug[at + 8] == std::byte{0};
        if (is_static && !name.empty()) {
            symbols_.emplace(name, std::size_t{u16(debug, at + 6)} * 16 + u16(debug, at + 4));
        }
    }
}

bool ExeImage::has_symbol(std::string_view name) const {
    return symbols_.find(name) != symbols_.end();
}

std::size_t ExeImage::locate(std::string_view symbol) const {
    const auto found = symbols_.find(symbol);
    if (found == symbols_.end()) {
        throw std::runtime_error("Missing symbol in executable: " + std::string(symbol));
    }
    return image_ + found->second;
}

std::span<const std::byte> ExeImage::bytes(std::string_view symbol, std::size_t offset, std::size_t count) const {
    const std::size_t begin = locate(symbol) + offset;
    if (begin > image_end_ || count > image_end_ - begin) {
        throw std::runtime_error("Symbol outside initialised data: " + std::string(symbol));
    }
    return std::span<const std::byte>(data_).subspan(begin, count);
}

int ExeImage::word(std::string_view symbol, std::size_t index) const {
    return static_cast<std::int16_t>(u16(bytes(symbol, index * 2, 2), 0));
}

int ExeImage::byte(std::string_view symbol, std::size_t index) const {
    return std::to_integer<int>(bytes(symbol, index, 1)[0]);
}

std::string ExeImage::text_at(std::size_t position) const {
    std::string result;
    for (; position < image_end_ && result.size() < kMaximumText; ++position) {
        const char value = std::to_integer<char>(data_[position]);
        if (value == '\0') {
            return result;
        }
        result.push_back(value);
    }
    throw std::runtime_error("Unterminated text in executable");
}

std::string ExeImage::text(std::string_view symbol) const {
    return text_at(locate(symbol));
}

std::string ExeImage::far_text(std::string_view symbol, std::size_t index) const {
    const auto pointer = bytes(symbol, index * 4, 4);
    const std::size_t offset = u16(pointer, 0);
    const std::size_t segment = u16(pointer, 2);
    return offset == 0 && segment == 0 ? std::string{} : text_at(image_ + segment * 16 + offset);
}

} // namespace jill
