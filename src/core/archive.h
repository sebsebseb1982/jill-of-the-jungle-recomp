#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace jill {

// Reads the two kinds of archives that releases are made of: zip for Windows, tar.gz for Linux.
// Everything is bounded: a broken or hostile archive gives an error, never a crash nor a flood of memory.
inline constexpr std::size_t kMaxArchiveEntries = 4096;
inline constexpr std::size_t kMaxUnpacked = 256U << 20; // bytes, all entries together

// A raw DEFLATE stream (RFC 1951); nothing if it is broken or gives more than max_out bytes.
std::optional<std::vector<std::uint8_t>> inflate_raw(const std::uint8_t* data, std::size_t size, std::size_t max_out,
                                                     std::size_t* consumed = nullptr);
// A gzip file (RFC 1952), its checksum verified.
std::optional<std::vector<std::uint8_t>> gunzip(const std::uint8_t* data, std::size_t size, std::size_t max_out);
std::uint32_t crc32(const std::uint8_t* data, std::size_t size);

struct ArchiveEntry {
    std::string path; // as stored, with '/'
    bool directory = false;
    bool executable = false;
    std::vector<std::uint8_t> data;
};

enum class ArchiveFormat { kZip, kTarGz };

struct ArchiveResult {
    bool ok = false;
    std::string error; // for the log
};

// Calls each for every file and directory, in order, until it returns false (which is then an error).
ArchiveResult read_archive(const std::vector<std::uint8_t>& bytes, ArchiveFormat format, const std::function<bool(ArchiveEntry&)>& each);

} // namespace jill
