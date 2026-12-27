#include "core/formats.h"

#include "core/binary_reader.h"

#include <algorithm>
#include <stdexcept>

namespace jill {
namespace {

std::int16_t i16(BinaryReader& reader) {
    return static_cast<std::int16_t>(reader.read_u16_le());
}

std::string text(std::span<const std::byte> bytes) {
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

std::string fixed_text(BinaryReader& reader, std::size_t size) {
    std::string value = text(reader.read_bytes(size));
    value.resize(std::min(value.find('\0'), value.size()));
    return value;
}

class Writer {
public:
    void u8(unsigned value) { bytes.push_back(static_cast<std::byte>(value & 0xFFU)); }
    void u16(int value) {
        u8(static_cast<unsigned>(value));
        u8(static_cast<unsigned>(value) >> 8U);
    }
    void u32(std::uint32_t value) {
        u16(static_cast<int>(value & 0xFFFFU));
        u16(static_cast<int>(value >> 16U));
    }
    void raw(std::span<const std::byte> value) { bytes.insert(bytes.end(), value.begin(), value.end()); }
    void raw(const std::string& value) { raw(std::as_bytes(std::span(value.data(), value.size()))); }
    void fixed(const std::string& value, std::size_t size) {
        const std::string used = value.substr(0, size - 1);
        raw(used);
        bytes.resize(bytes.size() + size - used.size());
    }
    std::vector<std::byte> bytes;
};

ShapeTable parse_shape_table(std::span<const std::byte> data) {
    BinaryReader reader(data);
    ShapeTable table;
    const int count = reader.read_u8();
    reader.skip(8); // rotations and the CGA, EGA and VGA memory sizes
    const int bits = reader.read_u8();
    table.flags = reader.read_u16_le();
    if (bits > 8) {
        throw std::runtime_error("Unsupported shape color depth");
    }
    std::array<std::uint8_t, 256> colors{};
    for (std::size_t i = 0; i < colors.size(); ++i) {
        colors[i] = static_cast<std::uint8_t>(i);
    }
    if ((table.flags & ShapeTable::kFont) == 0 && bits < 8) {
        for (std::size_t i = 0; i < (std::size_t{1} << bits); ++i) {
            const auto entry = reader.read_bytes(4); // CGA, EGA, VGA, reserved
            colors[i] = std::to_integer<std::uint8_t>(entry[2]);
        }
    }
    for (int i = 0; i < count; ++i) {
        Shape shape;
        shape.width = reader.read_u8();
        shape.height = reader.read_u8();
        if (reader.read_u8() != 0) {
            throw std::runtime_error("Unsupported shape encoding");
        }
        const auto pixels = reader.read_bytes(static_cast<std::size_t>(shape.width) * static_cast<std::size_t>(shape.height));
        shape.pixels.reserve(pixels.size());
        for (const std::byte pixel : pixels) {
            shape.pixels.push_back(colors[std::to_integer<std::size_t>(pixel)]);
        }
        table.shapes.push_back(std::move(shape));
    }
    const auto tail = reader.read_bytes(reader.remaining());
    table.tail.assign(tail.begin(), tail.end());
    return table;
}

std::span<const std::byte> payload(std::span<const std::byte> data, std::uint32_t offset, std::size_t size) {
    if (offset > data.size() || size > data.size() - offset) {
        throw std::out_of_range("Entry outside the file");
    }
    return data.subspan(offset, size);
}

} // namespace

ShapeFile parse_shapes(std::span<const std::byte> data) {
    BinaryReader reader(data);
    std::array<std::uint32_t, ShapeFile::kTables> offsets{};
    for (auto& offset : offsets) {
        offset = reader.read_u32_le();
    }
    ShapeFile file;
    for (std::size_t i = 0; i < ShapeFile::kTables; ++i) {
        if (const std::size_t size = reader.read_u16_le(); size != 0) {
            file.tables[i] = parse_shape_table(payload(data, offsets[i], size));
        }
    }
    return file;
}

std::vector<TileRecord> parse_tiles(std::span<const std::byte> data) {
    BinaryReader reader(data);
    std::vector<TileRecord> tiles;
    while (!reader.empty()) {
        TileRecord tile;
        tile.code = reader.read_u16_le();
        tile.shape = reader.read_u16_le();
        tile.flags = reader.read_u16_le();
        tile.name = text(reader.read_bytes(reader.read_u8()));
        tiles.push_back(std::move(tile));
    }
    return tiles;
}

Board parse_board(std::span<const std::byte> data) {
    BinaryReader reader(data);
    Board board;
    for (auto& cell : board.cells) {
        cell = reader.read_u16_le();
    }
    const std::size_t count = reader.read_u16_le();
    if (count == 0 || count > Board::kMaximumObjects) {
        throw std::runtime_error("Invalid object count");
    }
    board.objects.resize(count);
    for (Object& object : board.objects) {
        object.kind = static_cast<std::int8_t>(reader.read_u8());
        for (Word* field : {&object.x, &object.y, &object.xd, &object.yd, &object.xl, &object.yl, &object.state,
                                    &object.substate, &object.statecount, &object.counter}) {
            *field = i16(reader);
        }
        object.flags = reader.read_u16_le();
        object.inside_pointer = reader.read_u32_le();
        object.info1 = i16(reader);
        object.zaphold = i16(reader);
    }
    PlayerRecord& player = board.player;
    player.level = i16(reader);
    player.health = i16(reader);
    player.inventory_count = i16(reader);
    for (auto& item : player.inventory) {
        item = i16(reader);
    }
    player.score = static_cast<std::int32_t>(reader.read_u32_le());
    player.ouched = i16(reader);
    player.old_score = static_cast<std::int32_t>(reader.read_u32_le());
    const auto padding = reader.read_bytes(player.padding.size());
    std::copy(padding.begin(), padding.end(), player.padding.begin());
    for (Object& object : board.objects) {
        if (object.inside_pointer != 0) {
            object.inside = text(reader.read_bytes(reader.read_u16_le()));
            object.inside.resize(std::min(object.inside.find('\0'), object.inside.size()));
            reader.skip(1);
        }
    }
    return board;
}

std::vector<std::byte> serialize_board(const Board& board) {
    Writer writer;
    for (const std::uint16_t cell : board.cells) {
        writer.u16(cell);
    }
    writer.u16(static_cast<int>(board.objects.size()));
    for (const Object& object : board.objects) {
        writer.u8(static_cast<std::uint8_t>(object.kind));
        for (const Word field : {object.x, object.y, object.xd, object.yd, object.xl, object.yl, object.state,
                                object.substate, object.statecount, object.counter}) {
            writer.u16(field);
        }
        writer.u16(object.flags);
        writer.u32(object.inside_pointer);
        writer.u16(object.info1);
        writer.u16(object.zaphold);
    }
    const PlayerRecord& player = board.player;
    writer.u16(player.level);
    writer.u16(player.health);
    writer.u16(player.inventory_count);
    for (const int item : player.inventory) {
        writer.u16(item);
    }
    writer.u32(static_cast<std::uint32_t>(player.score));
    writer.u16(player.ouched);
    writer.u32(static_cast<std::uint32_t>(player.old_score));
    writer.raw(player.padding);
    for (const Object& object : board.objects) {
        if (object.inside_pointer != 0) {
            writer.u16(static_cast<int>(object.inside.size()));
            writer.raw(object.inside);
            writer.u8(0);
        }
    }
    return writer.bytes;
}

SoundFile parse_sounds(std::span<const std::byte> data) {
    BinaryReader reader(data);
    SoundFile file;
    std::array<std::uint32_t, SoundFile::kSounds> sound_offsets{};
    std::array<std::uint16_t, SoundFile::kSounds> sound_sizes{};
    std::array<std::uint32_t, SoundFile::kTexts> text_offsets{};
    std::array<std::uint16_t, SoundFile::kTexts> text_sizes{};
    const auto read = [&reader](auto& table) {
        for (auto& value : table) {
            if constexpr (sizeof(value) == 4) {
                value = reader.read_u32_le();
            } else {
                value = reader.read_u16_le();
            }
        }
    };
    read(sound_offsets);
    read(sound_sizes);
    read(file.rates);
    read(text_offsets);
    read(text_sizes);
    for (auto& sequence : file.sequences) {
        const auto bytes = reader.read_bytes(reader.read_u16_le());
        sequence.assign(bytes.begin(), bytes.end());
    }
    for (std::size_t i = 0; i < SoundFile::kSounds; ++i) {
        if (sound_sizes[i] != 0) {
            for (const std::byte sample : payload(data, sound_offsets[i], sound_sizes[i])) {
                file.sounds[i].push_back(std::to_integer<std::uint8_t>(sample));
            }
        }
    }
    for (std::size_t i = 0; i < SoundFile::kTexts; ++i) {
        if (text_sizes[i] != 0) {
            file.texts[i] = text(payload(data, text_offsets[i], text_sizes[i]));
        }
    }
    return file;
}

Configuration parse_configuration(std::span<const std::byte> data) {
    BinaryReader reader(data);
    Configuration result;
    for (auto& name : result.score_names) {
        name = fixed_text(reader, 10);
    }
    const auto opaque = reader.read_bytes(result.opaque.size());
    std::copy(opaque.begin(), opaque.end(), result.opaque.begin());
    for (auto& score : result.scores) {
        score = static_cast<std::int32_t>(reader.read_u32_le());
    }
    for (auto& name : result.slot_names) {
        name = fixed_text(reader, 12);
    }
    for (auto& setting : result.settings) {
        setting = i16(reader);
    }
    return result;
}

std::vector<std::byte> serialize_configuration(const Configuration& configuration) {
    Writer writer;
    for (const auto& name : configuration.score_names) {
        writer.fixed(name, 10);
    }
    writer.raw(configuration.opaque);
    for (const auto score : configuration.scores) {
        writer.u32(static_cast<std::uint32_t>(score));
    }
    for (const auto& name : configuration.slot_names) {
        writer.fixed(name, 12);
    }
    for (const int setting : configuration.settings) {
        writer.u16(setting);
    }
    return writer.bytes;
}

} // namespace jill
