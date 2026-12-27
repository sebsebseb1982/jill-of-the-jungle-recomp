#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace jill {

class BinaryReader {
public:
    explicit BinaryReader(std::span<const std::byte> data) noexcept;

    std::size_t position() const noexcept;
    std::size_t remaining() const noexcept;
    bool empty() const noexcept;

    std::uint8_t read_u8();
    std::uint16_t read_u16_le();
    std::uint32_t read_u32_le();
    std::uint64_t read_u64_le();
    std::span<const std::byte> read_bytes(std::size_t count);
    BinaryReader read_reader(std::size_t count);
    void skip(std::size_t count);
    void seek(std::size_t position);

private:
    std::span<const std::byte> take(std::size_t count);

    std::span<const std::byte> data_;
    std::size_t position_ = 0;
};

std::vector<std::byte> read_file_bytes(
    const std::filesystem::path& path,
    std::uint64_t maximum_size = 64U * 1024U * 1024U);

} // namespace jill
