#include "audio/cmf.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace jill {
namespace {

constexpr std::array<std::uint8_t, 9> kOperators = {0x00, 0x01, 0x02, 0x08, 0x09, 0x0A, 0x10, 0x11, 0x12};
// Bass drum, snare, tom, cymbal, hi-hat: slots 6 to 10.
constexpr std::array<std::uint8_t, 5> kDrumOperators = {0x10, 0x14, 0x12, 0x15, 0x11};
constexpr std::array<std::uint8_t, 5> kDrumBits = {0x10, 0x08, 0x04, 0x02, 0x01};
constexpr std::array<std::uint8_t, 5> kDrumChannels = {6, 7, 8, 8, 7};
constexpr int kFirstDrumSlot = 6;
constexpr int kCarrier = 3;
constexpr std::array<std::uint8_t, 10> kSilentPatch = {0x01, 0x11, 0x4F, 0x00, 0xF1, 0xF2, 0x53, 0x74, 0x00, 0x00};

constexpr int kStepsPerOctave = 768;
constexpr std::uint8_t kKeyOn = 0x20;

// Equal to the 768 words of the driver's table.
const std::array<std::uint16_t, kStepsPerOctave>& frequencies() {
    static const auto table = [] {
        std::array<std::uint16_t, kStepsPerOctave> values{};
        for (int i = 0; i < kStepsPerOctave; ++i) {
            values[static_cast<std::size_t>(i)] = static_cast<std::uint16_t>(std::lround(342.92 * std::exp2(i / 768.0)));
        }
        return values;
    }();
    return table;
}

std::uint8_t pitch_of(int note) {
    if (note >= 120) {
        return 0x7B;
    }
    return static_cast<std::uint8_t>(std::clamp(note / 12 - 1, 0, 7) << 4 | note % 12);
}

std::uint8_t reg(int base, int offset) { return static_cast<std::uint8_t>(base + offset); }

} // namespace

CmfSong parse_cmf(std::span<const std::byte> data) {
    constexpr std::size_t kHeader = 0x28;
    if (data.size() < kHeader) {
        throw std::runtime_error("CMF: truncated header");
    }
    const auto byte = [&](std::size_t at) { return std::to_integer<std::uint8_t>(data[at]); };
    const auto word = [&](std::size_t at) { return static_cast<std::size_t>(byte(at) | byte(at + 1) << 8); };
    if (byte(0) != 'C' || byte(1) != 'T' || byte(2) != 'M' || byte(3) != 'F') {
        throw std::runtime_error("CMF: bad signature");
    }
    const std::size_t instruments = word(6);
    const std::size_t music = word(8);
    const std::size_t instruments_size = byte(0x24) * CmfSong::kInstrumentSize;
    CmfSong song;
    song.ticks_per_second = static_cast<int>(word(0x0C));
    if (song.ticks_per_second == 0 || instruments_size == 0) {
        throw std::runtime_error("CMF: empty tempo or instrument table");
    }
    if (instruments > data.size() || data.size() - instruments < instruments_size || music >= data.size()) {
        throw std::runtime_error("CMF: section outside the file");
    }
    const auto copy = [&](std::size_t from, std::size_t size) {
        std::vector<std::uint8_t> bytes(size);
        std::transform(data.begin() + static_cast<std::ptrdiff_t>(from), data.begin() + static_cast<std::ptrdiff_t>(from + size),
                       bytes.begin(), [](std::byte value) { return std::to_integer<std::uint8_t>(value); });
        return bytes;
    };
    song.instruments = copy(instruments, instruments_size);
    song.events = copy(music, data.size() - music);
    return song;
}

CmfPlayer::CmfPlayer(WriteRegister write) : write_(std::move(write)) {
    write_(0x01, 0x20); // enable the waveform registers
    write_(0x08, 0x00);
    reset_chip();
}

void CmfPlayer::play(const CmfSong& song) {
    stop();
    reset_chip();
    bends_.fill(0);
    clock_ = 0;
    kind_ = 0;
    channel_ = 0;
    song_ = &song;
    position_ = 0;
    marker_ = 0xFF;
    wait_ = next_length();
}

void CmfPlayer::stop() {
    if (song_ == nullptr) {
        return;
    }
    song_ = nullptr;
    marker_ = 0;
    write_(0x83, 0x13); // the driver means every voice but always writes this register
    for (int i = kVoices - 1; i >= 0; --i) {
        const Voice& voice = slots_[static_cast<std::size_t>(i)];
        if (voice.owner < kReleased) {
            write_frequency(i, voice.frequency, false);
        }
    }
    if (percussion_) {
        rhythm_register_ &= 0xE0;
        write_(0xBD, rhythm_register_);
    }
}

void CmfPlayer::tick() {
    if (song_ == nullptr || --wait_ >= 0) {
        return;
    }
    ++clock_;
    while (song_ != nullptr) {
        event();
        if (song_ == nullptr) {
            return;
        }
        if (const std::uint32_t length = next_length(); length != 0) {
            wait_ = static_cast<std::int64_t>(length) - 1;
            return;
        }
    }
}

std::vector<int> CmfPlayer::pitches() const {
    constexpr double kChipRate = 49716;
    constexpr std::array<double, 16> kMultiples = {0.5, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 10, 12, 12, 15, 15};
    std::vector<int> result;
    for (int i = 0; song_ != nullptr && i < voices_; ++i) {
        const Voice& voice = slots_[static_cast<std::size_t>(i)];
        if (voice.owner < kReleased) {
            const double hertz = std::ldexp((voice.frequency & 0x3FF) * kChipRate, (voice.frequency >> 10) - 20);
            result.push_back(static_cast<int>(std::lround(hertz * kMultiples[voice.multiple])));
        }
    }
    std::sort(result.rbegin(), result.rend());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

// ---- Event stream ------------------------------------------------------------------------------

// The driver trusts its input; here the end of the data ends the song.
std::uint8_t CmfPlayer::next() {
    if (song_ == nullptr || position_ >= song_->events.size()) {
        stop();
        return 0;
    }
    return song_->events[position_++];
}

std::uint32_t CmfPlayer::next_length() {
    std::uint32_t value = 0;
    while (true) {
        const std::uint8_t byte = next();
        value += byte & 0x7FU;
        if ((byte & 0x80) == 0) {
            return value;
        }
        value <<= 7;
    }
}

void CmfPlayer::skip(std::uint32_t count) {
    if (song_ == nullptr) {
        return;
    }
    position_ = std::min(song_->events.size(), position_ + static_cast<std::size_t>(count));
}

void CmfPlayer::event() {
    int first = next();
    if (song_ == nullptr) {
        return;
    }
    if ((first & 0x80) != 0) {
        kind_ = first >> 4;
        channel_ = first & 0x0F;
    } else { // running status
        --position_;
    }
    switch (kind_) {
    case 0x8:
    case 0x9: {
        const int note = next();
        const int velocity = next();
        if (song_ == nullptr) {
            return;
        }
        if (kind_ == 0x8 || velocity == 0) {
            note_off(note & 0x7F);
        } else {
            note_on(note & 0x7F, velocity);
        }
        break;
    }
    case 0xB: {
        const int number = next();
        const int value = next();
        if (song_ != nullptr) {
            control(number, value);
        }
        break;
    }
    case 0xC: {
        const int program = next();
        if (song_ != nullptr) {
            change_program(program);
        }
        break;
    }
    case 0xD: skip(1); break; // channel pressure, ignored
    case 0xA:                 // key pressure and pitch wheel, ignored
    case 0xE: skip(2); break;
    case 0xF:
        switch (channel_) {
        case 0x0:
        case 0x7: skip(next_length()); break;
        case 0x2: skip(2); break;
        case 0x3: skip(1); break;
        case 0xC: stop(); break;
        case 0xF:
            if (next() == 0x2F) {
                stop();
            } else {
                skip(next_length());
            }
            break;
        default: break;
        }
        break;
    default: // a data byte before any status
        next();
        break;
    }
}

void CmfPlayer::note_on(int note, int velocity) {
    const bool drum = percussion_channel();
    const int slot = drum ? channel_ - kFirstPercussion + kFirstDrumSlot : allocate();
    Voice& voice = slots_[static_cast<std::size_t>(slot)];
    if (!drum) {
        const int previous = voice.owner & 0x7F;
        voice.owner = static_cast<std::uint8_t>(channel_);
        if (previous != channel_) {
            load_instrument(slot, programs_[static_cast<std::size_t>(channel_)]);
        }
    }
    voice.note = static_cast<std::uint8_t>(note);
    voice.pitch = pitch_of(note);

    const int level = voice.volume * (velocity | 0x80) >> 8;
    const auto attenuation = static_cast<std::uint8_t>((0x3F - level) | voice.scaling);
    if (!drum) {
        write_(reg(0x40 + kCarrier, kOperators[static_cast<std::size_t>(slot)]), attenuation);
        set_pitch(slot);
        write_frequency(slot, voice.frequency, true);
        return;
    }
    const auto index = static_cast<std::size_t>(slot - kFirstDrumSlot);
    rhythm_register_ |= kDrumBits[index];
    write_(reg(0x40 + (index == 0 ? kCarrier : 0), kDrumOperators[index]), attenuation);
    set_pitch(slot);
    write_frequency(kDrumChannels[index], voice.frequency, false);
    write_(0xBD, rhythm_register_);
}

void CmfPlayer::note_off(int note) {
    if (percussion_channel()) {
        rhythm_register_ &= static_cast<std::uint8_t>(~kDrumBits[static_cast<std::size_t>(channel_ - kFirstPercussion)]);
        write_(0xBD, rhythm_register_);
        return;
    }
    for (int i = 0; i < voices_; ++i) {
        Voice& voice = slots_[static_cast<std::size_t>(i)];
        if (voice.note == note && voice.owner == channel_) {
            voice.owner |= kReleased;
            write_frequency(i, voice.frequency, false);
            return;
        }
    }
}

void CmfPlayer::control(int number, int value) {
    switch (number) {
    case 0x66: // marker: zero makes the game believe that the song has ended
        marker_ = static_cast<std::uint8_t>(value);
        break;
    case 0x67:
        reset_chip();
        set_mode(value != 0);
        break;
    case 0x68:
    case 0x69: {
        const int amount = static_cast<std::int8_t>(number == 0x68 ? value : -value);
        bends_[static_cast<std::size_t>(channel_)] = amount >> 2;
        for (int i = 0; i < voices_; ++i) {
            if (slots_[static_cast<std::size_t>(i)].owner == channel_) {
                set_pitch(i);
                write_frequency(i, slots_[static_cast<std::size_t>(i)].frequency, true);
            }
        }
        break;
    }
    default: break;
    }
}

void CmfPlayer::change_program(int program) {
    program %= song_->instrument_count();
    programs_[static_cast<std::size_t>(channel_)] = static_cast<std::uint8_t>(program);
    if (percussion_channel()) {
        load_instrument(channel_ - kFirstPercussion + kFirstDrumSlot, program);
        return;
    }
    for (int i = 0; i < voices_; ++i) {
        Voice& voice = slots_[static_cast<std::size_t>(i)];
        if (voice.owner == (channel_ | kReleased)) {
            voice.owner = kFree;
        } else if (voice.owner == channel_) {
            load_instrument(i, program);
        }
    }
}

// ---- Voices ------------------------------------------------------------------------------------

void CmfPlayer::reset_chip() {
    programs_.fill(0);
    for (Voice& voice : slots_) {
        voice.owner = kFree;
    }
    set_mode(false);
    for (const std::uint8_t op : kOperators) {
        std::size_t next_value = 0;
        for (const int base : {0x20, 0x40, 0x60, 0x80, 0xE0}) {
            write_(reg(base, op), kSilentPatch[next_value++]);
            write_(reg(base + kCarrier, op), kSilentPatch[next_value++]);
        }
    }
}

void CmfPlayer::set_mode(bool percussion) {
    percussion_ = percussion;
    voices_ = percussion ? kFirstDrumSlot : kVoices;
    rhythm_register_ = percussion ? 0xE0 : 0xC0;
    write_(0xBD, rhythm_register_);
}

// A released voice of the same channel, else a free one, else a released one, else the oldest.
int CmfPlayer::allocate() {
    const auto first = slots_.begin();
    const auto last = first + voices_;
    const auto index = [&](auto found) { return static_cast<int>(found - first); };
    const auto owned_by = [&](int owner) {
        return std::find_if(first, last, [owner](const Voice& voice) { return voice.owner == owner; });
    };
    if (const auto found = owned_by(channel_ | kReleased); found != last) {
        return index(found);
    }
    if (const auto found = owned_by(kFree); found != last) {
        return index(found);
    }
    if (const auto found = std::find_if(first, last, [](const Voice& voice) { return voice.owner >= kReleased; }); found != last) {
        return index(found);
    }
    const auto age = [&](const Voice& voice) { return static_cast<std::uint16_t>(clock_ - voice.age); };
    const auto oldest = std::max_element(first, last, [&](const Voice& a, const Voice& b) { return age(a) < age(b); });
    write_frequency(index(oldest), oldest->frequency, false);
    return index(oldest);
}

void CmfPlayer::load_instrument(int slot, int program) {
    const std::uint8_t* patch = &song_->instruments[static_cast<std::size_t>(program) * CmfSong::kInstrumentSize];
    Voice& voice = slots_[static_cast<std::size_t>(slot)];
    const bool single = percussion_ && slot > kFirstDrumSlot; // drums that use one operator
    const std::uint8_t level = patch[single ? 2 : 3];
    voice.scaling = level & 0xC0;
    voice.volume = static_cast<std::uint8_t>(0x3F - (level & 0x3F));
    if (single) {
        const auto index = static_cast<std::size_t>(slot - kFirstDrumSlot);
        const int op = kDrumOperators[index];
        write_(reg(0x20, op), patch[0]);
        write_(reg(0x60, op), patch[4]);
        write_(reg(0x80, op), patch[6]);
        write_(reg(0xE0, op), patch[8]);
        write_(reg(0xC0, kDrumChannels[index]), patch[10]);
        return;
    }
    voice.multiple = patch[1] & 0x0F;
    const int op = kOperators[static_cast<std::size_t>(slot)];
    write_(reg(0x20, op), patch[0]);
    write_(reg(0x20 + kCarrier, op), patch[1]);
    write_(reg(0x40, op), patch[2]); // the carrier level comes with each note
    write_(reg(0x60, op), patch[4]);
    write_(reg(0x60 + kCarrier, op), patch[5]);
    write_(reg(0x80, op), patch[6]);
    write_(reg(0x80 + kCarrier, op), patch[7]);
    write_(reg(0xE0, op), patch[8]);
    write_(reg(0xE0 + kCarrier, op), patch[9]);
    write_(reg(0xC0, slot), patch[10]);
}

void CmfPlayer::set_pitch(int slot) {
    Voice& voice = slots_[static_cast<std::size_t>(slot)];
    int octave = voice.pitch >> 4;
    int step = (voice.pitch & 0x0F) * 64 + bends_[static_cast<std::size_t>(channel_)];
    if (step < 0) {
        step += kStepsPerOctave;
        if (--octave < 0) {
            octave = 0;
            step = 0;
        }
    } else if (step >= kStepsPerOctave) {
        step -= kStepsPerOctave;
        if (++octave > 7) {
            octave = 7;
            step = kStepsPerOctave - 1;
        }
    }
    voice.frequency = static_cast<std::uint16_t>(frequencies()[static_cast<std::size_t>(step)] | octave << 10);
    voice.age = clock_;
}

void CmfPlayer::write_frequency(int channel, std::uint16_t frequency, bool key_on) {
    write_(reg(0xA0, channel), static_cast<std::uint8_t>(frequency));
    write_(reg(0xB0, channel), static_cast<std::uint8_t>(frequency >> 8 | (key_on ? kKeyOn : 0)));
}

} // namespace jill
