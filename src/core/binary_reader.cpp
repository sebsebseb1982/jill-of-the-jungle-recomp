#include "core/binary_reader.h"

#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>

namespace jill {

BinaryReader::BinaryReader(std::span<const std::byte> data) noexcept : data_(data) {}

std::size_t BinaryReader::position() const noexcept {
    return position_;
}

std::size_t BinaryReader::remaining() const noexcept {
    return data_.size() - position_;
}

bool BinaryReader::empty() const noexcept {
    return remaining() == 0;
}

std::span<const std::byte> BinaryReader::take(std::size_t count) {
    if (count > remaining()) {
        throw std::out_of_range("Binary read past end at offset " + std::to_string(position_) +
                                ": requested " + std::to_string(count) +
                                ", remaining " + std::to_string(remaining()));
    }
    const auto result = data_.subspan(position_, count);
    position_ += count;
    return result;
}

std::uint8_t BinaryReader::read_u8() {
    return std::to_integer<std::uint8_t>(take(1)[0]);
}

std::uint16_t BinaryReader::read_u16_le() {
    const auto bytes = take(2);
    return static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(bytes[0])) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(bytes[1])) << 8U);
}

std::uint32_t BinaryReader::read_u32_le() {
    const auto bytes = take(4);
    std::uint32_t value = 0;
    for (std::size_t index = 0; index < 4; ++index) {
        value |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[index])) << (index * 8U);
    }
    return value;
}

std::uint64_t BinaryReader::read_u64_le() {
    const auto bytes = take(8);
    std::uint64_t value = 0;
    for (std::size_t index = 0; index < 8; ++index) {
        value |= static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(bytes[index])) << (index * 8U);
    }
    return value;
}

std::span<const std::byte> BinaryReader::read_bytes(std::size_t count) {
    return take(count);
}

BinaryReader BinaryReader::read_reader(std::size_t count) {
    return BinaryReader(take(count));
}

void BinaryReader::skip(std::size_t count) {
    static_cast<void>(take(count));
}

void BinaryReader::seek(std::size_t position) {
    if (position > data_.size()) {
        throw std::out_of_range("Binary seek past end: " + std::to_string(position));
    }
    position_ = position;
}

std::vector<std::byte> read_file_bytes(const std::filesystem::path& path, std::uint64_t maximum_size) {
    if (maximum_size == 0 || maximum_size > std::numeric_limits<std::size_t>::max()) {
        throw std::invalid_argument("Invalid maximum binary file size");
    }
    if (!std::filesystem::is_regular_file(path)) {
        throw std::invalid_argument("Not a regular file: " + path.string());
    }
    const auto size = std::filesystem::file_size(path);
    if (size > maximum_size) {
        throw std::length_error("Binary file exceeds configured limit: " + path.string());
    }

    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("Cannot open binary file: " + path.string());
    }
    std::vector<std::byte> data(static_cast<std::size_t>(size));
    if (!data.empty()) {
        input.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
        if (input.gcount() != static_cast<std::streamsize>(data.size())) {
            throw std::runtime_error("Binary file changed or could not be read completely: " + path.string());
        }
    }
    char extra = 0;
    if (input.read(&extra, 1)) {
        throw std::runtime_error("Binary file grew while being read: " + path.string());
    }
    if (!input.eof()) {
        throw std::runtime_error("Error while reading binary file: " + path.string());
    }
    return data;
}

} // namespace jill
