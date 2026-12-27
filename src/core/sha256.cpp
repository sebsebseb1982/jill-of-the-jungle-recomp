#include "core/sha256.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace jill {
namespace {

constexpr std::array<std::uint32_t, 64> kRoundConstants = {
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U,
    0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U,
    0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU,
    0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U,
    0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U,
    0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U,
    0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U,
    0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U,
    0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U,
};

constexpr std::uint32_t choose(std::uint32_t x, std::uint32_t y, std::uint32_t z) {
    return (x & y) ^ (~x & z);
}

constexpr std::uint32_t majority(std::uint32_t x, std::uint32_t y, std::uint32_t z) {
    return (x & y) ^ (x & z) ^ (y & z);
}

constexpr std::uint32_t sigma0(std::uint32_t x) {
    return std::rotr(x, 2) ^ std::rotr(x, 13) ^ std::rotr(x, 22);
}

constexpr std::uint32_t sigma1(std::uint32_t x) {
    return std::rotr(x, 6) ^ std::rotr(x, 11) ^ std::rotr(x, 25);
}

constexpr std::uint32_t small_sigma0(std::uint32_t x) {
    return std::rotr(x, 7) ^ std::rotr(x, 18) ^ (x >> 3U);
}

constexpr std::uint32_t small_sigma1(std::uint32_t x) {
    return std::rotr(x, 17) ^ std::rotr(x, 19) ^ (x >> 10U);
}

} // namespace

Sha256::Sha256() {
    reset();
}

void Sha256::reset() {
    state_ = {0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
              0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U};
    buffer_.fill(std::byte{0});
    buffer_size_ = 0;
    total_size_ = 0;
}

void Sha256::update(std::span<const std::byte> input) {
    total_size_ += input.size();
    while (!input.empty()) {
        const std::size_t count = std::min(input.size(), buffer_.size() - buffer_size_);
        std::memcpy(buffer_.data() + buffer_size_, input.data(), count);
        buffer_size_ += count;
        input = input.subspan(count);
        if (buffer_size_ == buffer_.size()) {
            compress(buffer_.data());
            buffer_size_ = 0;
        }
    }
}

std::array<std::byte, 32> Sha256::finish() {
    const std::uint64_t bit_size = total_size_ * 8U;
    buffer_[buffer_size_++] = std::byte{0x80};
    if (buffer_size_ > 56) {
        std::fill(buffer_.begin() + static_cast<std::ptrdiff_t>(buffer_size_), buffer_.end(), std::byte{0});
        compress(buffer_.data());
        buffer_size_ = 0;
    }
    std::fill(buffer_.begin() + static_cast<std::ptrdiff_t>(buffer_size_), buffer_.begin() + 56, std::byte{0});
    for (std::size_t index = 0; index < 8; ++index) {
        buffer_[56 + index] = static_cast<std::byte>(bit_size >> ((7 - index) * 8U));
    }
    compress(buffer_.data());
    buffer_size_ = 0;

    std::array<std::byte, 32> digest{};
    for (std::size_t word = 0; word < state_.size(); ++word) {
        for (std::size_t byte = 0; byte < 4; ++byte) {
            digest[word * 4 + byte] = static_cast<std::byte>(state_[word] >> ((3 - byte) * 8U));
        }
    }
    return digest;
}

void Sha256::compress(const std::byte* block) {
    std::array<std::uint32_t, 64> words{};
    for (std::size_t index = 0; index < 16; ++index) {
        words[index] = (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(block[index * 4])) << 24U) |
                       (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(block[index * 4 + 1])) << 16U) |
                       (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(block[index * 4 + 2])) << 8U) |
                       static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(block[index * 4 + 3]));
    }
    for (std::size_t index = 16; index < words.size(); ++index) {
        words[index] = small_sigma1(words[index - 2]) + words[index - 7] +
                       small_sigma0(words[index - 15]) + words[index - 16];
    }

    auto a = state_[0];
    auto b = state_[1];
    auto c = state_[2];
    auto d = state_[3];
    auto e = state_[4];
    auto f = state_[5];
    auto g = state_[6];
    auto h = state_[7];
    for (std::size_t index = 0; index < words.size(); ++index) {
        const std::uint32_t temporary1 = h + sigma1(e) + choose(e, f, g) + kRoundConstants[index] + words[index];
        const std::uint32_t temporary2 = sigma0(a) + majority(a, b, c);
        h = g;
        g = f;
        f = e;
        e = d + temporary1;
        d = c;
        c = b;
        b = a;
        a = temporary1 + temporary2;
    }
    state_[0] += a;
    state_[1] += b;
    state_[2] += c;
    state_[3] += d;
    state_[4] += e;
    state_[5] += f;
    state_[6] += g;
    state_[7] += h;
}

std::string hex_encode(std::span<const std::byte> bytes) {
    constexpr char digits[] = "0123456789abcdef";
    std::string result;
    result.reserve(bytes.size() * 2);
    for (const std::byte value : bytes) {
        const auto integer = std::to_integer<std::uint8_t>(value);
        result.push_back(digits[integer >> 4U]);
        result.push_back(digits[integer & 0x0fU]);
    }
    return result;
}

std::string sha256(std::span<const std::byte> bytes) {
    Sha256 hash;
    hash.update(bytes);
    const auto digest = hash.finish();
    return hex_encode(digest);
}

std::string sha256(std::string_view bytes) {
    return sha256(std::as_bytes(std::span<const char>(bytes.data(), bytes.size())));
}

std::string sha256_file(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("Cannot open file for SHA-256: " + path.string());
    }

    Sha256 hash;
    std::array<std::byte, 64 * 1024> chunk{};
    while (input) {
        input.read(reinterpret_cast<char*>(chunk.data()), static_cast<std::streamsize>(chunk.size()));
        const std::streamsize count = input.gcount();
        if (count > 0) {
            hash.update(std::span<const std::byte>(chunk.data(), static_cast<std::size_t>(count)));
        }
    }
    if (!input.eof()) {
        throw std::runtime_error("Cannot read file for SHA-256: " + path.string());
    }
    const auto digest = hash.finish();
    return hex_encode(digest);
}

} // namespace jill
