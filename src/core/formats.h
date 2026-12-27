#pragma once

#include "core/word.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace jill {

// ---- SHA: indexed shapes, decoded to 8-bit VGA pixels ------------------------------------------

struct Shape {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels;
};

struct ShapeTable {
    static constexpr int kFont = 1;
    static constexpr int kTile = 4;
    int flags = 0;
    std::vector<Shape> shapes;
    std::vector<std::byte> tail; // undeclared bytes that follow the last shape, kept verbatim
};

struct ShapeFile {
    static constexpr std::size_t kTables = 128;
    std::array<ShapeTable, kTables> tables;
};

ShapeFile parse_shapes(std::span<const std::byte> data);

// ---- DMA: map cell definitions -----------------------------------------------------------------

struct TileRecord {
    int code = 0;
    int shape = 0;
    int flags = 0; // XORed into the engine's default flags
    std::string name;
};

std::vector<TileRecord> parse_tiles(std::span<const std::byte> data);

// ---- JN: levels and saved games ----------------------------------------------------------------

struct Object {
    std::int8_t kind = 0;
    Word x;
    Word y;
    Word xd;
    Word yd;
    Word xl;
    Word yl;
    Word state;
    Word substate;
    Word statecount;
    Word counter;
    std::uint16_t flags = 0;
    std::uint32_t inside_pointer = 0; // a stale DOS pointer: only "is it zero" matters
    Word info1;
    Word zaphold;
    std::string inside;
};

struct PlayerRecord {
    static constexpr int kInventory = 16;
    Word level = 1;
    Word health;
    Word inventory_count;
    std::array<Word, kInventory> inventory{};
    std::int32_t score = 0;
    Word ouched;
    std::int32_t old_score = 0;
    std::array<std::byte, 22> padding{};
};

struct Board {
    static constexpr int kColumns = 128;
    static constexpr int kRows = 64;
    static constexpr std::size_t kMaximumObjects = 0x101;
    std::array<std::uint16_t, kColumns * kRows> cells{}; // column-major
    std::vector<Object> objects;
    PlayerRecord player;
};

Board parse_board(std::span<const std::byte> data);
std::vector<std::byte> serialize_board(const Board& board);

// ---- VCL: digitised sounds and texts -----------------------------------------------------------

struct SoundFile {
    static constexpr std::size_t kSounds = 50;
    static constexpr std::size_t kTexts = 40;
    static constexpr std::size_t kSequences = 128;
    std::array<std::vector<std::uint8_t>, kSounds> sounds; // unsigned 8-bit samples
    std::array<std::uint16_t, kSounds> rates{};
    std::array<std::string, kTexts> texts;
    std::array<std::vector<std::byte>, kSequences> sequences; // PC speaker programs
};

SoundFile parse_sounds(std::span<const std::byte> data);

// ---- CFG: high scores, save names and settings -------------------------------------------------

struct Configuration {
    static constexpr std::size_t kSize = 254;
    static constexpr int kScores = 10;
    static constexpr int kSlots = 6;
    std::array<std::string, kScores> score_names;
    std::array<std::int32_t, kScores> scores{};
    std::array<std::string, kSlots> slot_names;
    std::array<std::byte, 20> opaque{};
    std::array<std::int16_t, 11> settings{};
};

Configuration parse_configuration(std::span<const std::byte> data);
std::vector<std::byte> serialize_configuration(const Configuration& configuration);

} // namespace jill
