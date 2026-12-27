#include "check.h"
#include "core/exe_image.h"
#include "core/formats.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace {

struct Bytes {
    std::vector<std::byte> data;
    Bytes& u8(unsigned value) {
        data.push_back(static_cast<std::byte>(value));
        return *this;
    }
    Bytes& u16(unsigned value) { return u8(value & 0xFFU).u8((value >> 8U) & 0xFFU); }
    Bytes& u32(std::uint32_t value) { return u16(value & 0xFFFFU).u16(value >> 16U); }
    Bytes& text(const std::string& value) {
        for (const char character : value) {
            u8(static_cast<unsigned char>(character));
        }
        return *this;
    }
    Bytes& zeros(std::size_t count) {
        data.resize(data.size() + count);
        return *this;
    }
    Bytes& append(const Bytes& other) {
        data.insert(data.end(), other.data.begin(), other.data.end());
        return *this;
    }
};

// Every strict prefix must be rejected with an exception, never read out of bounds.
template <typename Parser>
void check_truncations(const std::vector<std::byte>& data, Parser parse, std::size_t step = 1) {
    for (std::size_t size = 0; size < data.size(); size += step) {
        const std::vector<std::byte> prefix(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(size));
        CHECK_THROWS(parse(prefix));
    }
}

void test_shapes() {
    Bytes table;
    table.u8(1).zeros(8).u8(2).u16(4); // one shape, 2 bits per pixel, map-cell table
    for (unsigned i = 0; i < 4; ++i) {
        table.u8(0).u8(0).u8(0x40 + i).u8(0);
    }
    table.u8(2).u8(2).u8(0).u8(0).u8(1).u8(2).u8(3);
    Bytes file;
    for (std::size_t i = 0; i < 128; ++i) {
        file.u32(i == 5 ? 768 : 0);
    }
    for (std::size_t i = 0; i < 128; ++i) {
        file.u16(i == 5 ? static_cast<unsigned>(table.data.size()) : 0);
    }
    CHECK(file.data.size() == 768);
    file.append(table);

    const jill::ShapeFile shapes = jill::parse_shapes(file.data);
    CHECK(shapes.tables[4].shapes.empty());
    CHECK(shapes.tables[5].flags == jill::ShapeTable::kTile);
    CHECK(shapes.tables[5].shapes.size() == 1);
    CHECK(shapes.tables[5].shapes[0].width == 2);
    CHECK((shapes.tables[5].shapes[0].pixels == std::vector<std::uint8_t>{0x40, 0x41, 0x42, 0x43}));
    CHECK(shapes.tables[5].tail.empty());
    check_truncations(file.data, [](const auto& data) { return jill::parse_shapes(data); });

    auto encoded = file.data;
    encoded[768 + 12 + 16 + 2] = std::byte{1};
    CHECK_THROWS(jill::parse_shapes(encoded));
}

void test_tiles() {
    Bytes file;
    file.u16(7).u16(0x4501).u16(3).u8(4).text("WALL");
    file.u16(8).u16(0x4502).u16(0).u8(0);
    const auto tiles = jill::parse_tiles(file.data);
    CHECK(tiles.size() == 2);
    CHECK(tiles[0].code == 7 && tiles[0].shape == 0x4501 && tiles[0].flags == 3 && tiles[0].name == "WALL");
    CHECK(tiles[1].name.empty());
    CHECK(jill::parse_tiles({}).empty());
    file.data.pop_back();
    CHECK_THROWS(jill::parse_tiles(file.data));
}

void test_board() {
    jill::Board board;
    board.cells[1] = 0xC123;
    board.objects.resize(2);
    board.objects[0].x = -5;
    board.objects[1].kind = 20;
    board.objects[1].flags = 0xBEEF;
    board.objects[1].inside_pointer = 0x12345678;
    board.objects[1].inside = "HELLO";
    board.player.level = 100;
    board.player.score = -70000;
    board.player.inventory[15] = 9;
    const auto bytes = jill::serialize_board(board);
    CHECK(bytes.size() == 16384 + 2 + 2 * 31 + 70 + 2 + 5 + 1);
    const jill::Board copy = jill::parse_board(bytes);
    CHECK(copy.cells == board.cells);
    CHECK(copy.objects[0].x == -5);
    CHECK(copy.objects[1].inside == "HELLO");
    CHECK(copy.player.score == -70000);
    CHECK(jill::serialize_board(copy) == bytes);
    check_truncations(bytes, [](const auto& data) { return jill::parse_board(data); }, 97);
    for (std::size_t cut = 1; cut < 140; ++cut) {
        CHECK_THROWS(jill::parse_board(std::span(bytes).first(bytes.size() - cut)));
    }
    auto invalid = bytes;
    invalid[16384] = invalid[16385] = std::byte{0xFF};
    CHECK_THROWS(jill::parse_board(invalid));
    invalid[16384] = invalid[16385] = std::byte{0};
    CHECK_THROWS(jill::parse_board(invalid));
}

void test_sounds() {
    constexpr std::uint32_t kPayload = 50 * 8 + 40 * 6 + 128 * 2 + 2;
    Bytes file;
    for (int i = 0; i < 50; ++i) file.u32(i == 1 ? kPayload : 0);
    for (int i = 0; i < 50; ++i) file.u16(i == 1 ? 3 : 0);
    for (int i = 0; i < 50; ++i) file.u16(6000);
    for (int i = 0; i < 40; ++i) file.u32(i == 2 ? kPayload + 3 : 0);
    for (int i = 0; i < 40; ++i) file.u16(i == 2 ? 2 : 0);
    for (int i = 0; i < 128; ++i) {
        file.u16(i == 3 ? 2 : 0);
        if (i == 3) file.u16(0xAABB);
    }
    CHECK(file.data.size() == kPayload);
    file.u8(1).u8(2).u8(255).text("OK");
    const auto sounds = jill::parse_sounds(file.data);
    CHECK((sounds.sounds[1] == std::vector<std::uint8_t>{1, 2, 255}));
    CHECK(sounds.rates[1] == 6000);
    CHECK(sounds.texts[2] == "OK");
    CHECK(sounds.sequences[3].size() == 2);
    check_truncations(file.data, [](const auto& data) { return jill::parse_sounds(data); });
}

void test_configuration() {
    jill::Configuration configuration;
    configuration.score_names[0] = "ALICE";
    configuration.scores[0] = 123456;
    configuration.slot_names[5] = "A VERY LONG NAME";
    configuration.settings[10] = -2;
    const auto bytes = jill::serialize_configuration(configuration);
    CHECK(bytes.size() == jill::Configuration::kSize);
    const auto copy = jill::parse_configuration(bytes);
    CHECK(copy.score_names[0] == "ALICE");
    CHECK(copy.scores[0] == 123456);
    CHECK(copy.slot_names[5] == "A VERY LONG");
    CHECK(copy.settings[10] == -2);
    CHECK(jill::serialize_configuration(copy) == bytes);
    check_truncations(bytes, [](const auto& data) { return jill::parse_configuration(data); });
}

// A minimal MZ file: 32-byte header, 32-byte image, then a TDINFO block with two symbols.
std::vector<std::byte> make_executable() {
    Bytes image;
    image.u16(static_cast<unsigned>(-3)).u16(0x1234).text("HELLO").u8(0).zeros(2);
    image.u16(4).u16(0).u32(0); // far pointers: 0000:0004, then null
    image.zeros(32 - image.data.size());
    const std::string pool = std::string("_word\0_table\0", 13);
    Bytes file;
    file.u16(0x5A4D).u16(64).u16(1).u16(0).u16(2).zeros(22);
    file.append(image);
    file.u16(0x52FB).u16(0x0208).u32(static_cast<std::uint32_t>(pool.size())).u16(2).u16(0).u16(0).u16(2);
    file.zeros(0x30 - 16);
    file.u16(1).u16(0).u16(0).u16(0).u8(0);
    file.u16(2).u16(0).u16(12).u16(0).u8(0);
    file.text(pool);
    return file.data;
}

void test_executable() {
    const auto file = make_executable();
    const jill::ExeImage exe(file);
    CHECK(exe.symbol_count() == 2);
    CHECK(exe.has_symbol("_word") && !exe.has_symbol("_other"));
    CHECK(exe.word("_word") == -3);
    CHECK(exe.word("_word", 1) == 0x1234);
    CHECK(exe.byte("_word", 2) == 0x34);
    CHECK(exe.far_text("_table") == "HELLO");
    CHECK(exe.far_text("_table", 1).empty());
    CHECK_THROWS(exe.word("_other"));
    CHECK_THROWS(exe.bytes("_word", 0, 33));
    CHECK_THROWS(exe.bytes("_word", 1000, 1));
    // A cut inside the name pool only shifts names, so it may parse; anything shorter must be rejected.
    constexpr std::size_t kPool = 13;
    check_truncations({file.begin(), file.end() - kPool}, [](const auto& data) { return jill::ExeImage(data); });
    for (std::size_t cut = 1; cut < kPool; ++cut) {
        try {
            const jill::ExeImage shifted({file.begin(), file.end() - static_cast<std::ptrdiff_t>(cut)});
            CHECK(shifted.symbol_count() <= 2);
        } catch (const std::exception&) {
        }
    }
}

} // namespace

int main() {
    test_shapes();
    test_tiles();
    test_board();
    test_sounds();
    test_configuration();
    test_executable();
    std::cout << "Format tests passed\n";
    return 0;
}
