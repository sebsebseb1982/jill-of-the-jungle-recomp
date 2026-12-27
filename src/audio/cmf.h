#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace jill {

// A Creative Music File, as stored in the *.DDT songs.
struct CmfSong {
    static constexpr std::size_t kInstrumentSize = 16;

    int ticks_per_second = 0;
    std::vector<std::uint8_t> instruments; // kInstrumentSize bytes each
    std::vector<std::uint8_t> events;      // MIDI-like stream

    int instrument_count() const noexcept { return static_cast<int>(instruments.size() / kInstrumentSize); }
};

CmfSong parse_cmf(std::span<const std::byte> data); // throws std::runtime_error

// Plays a song on an OPL2, following the driver embedded in the executables (SBFM_CMF_DRV): same
// voice allocation, same volume and frequency arithmetic, same register writes.
class CmfPlayer {
public:
    using WriteRegister = std::function<void(std::uint8_t reg, std::uint8_t value)>;

    explicit CmfPlayer(WriteRegister write);

    void play(const CmfSong& song); // the song must outlive its playback
    void stop();
    void tick(); // one music interrupt
    bool playing() const noexcept { return song_ != nullptr && marker_ != 0; }
    std::vector<int> pitches() const; // Hz, of the melodic notes being held, highest first

private:
    static constexpr int kVoices = 9;
    static constexpr int kSlots = 11; // melodic voices, or 6 of them and 5 percussions
    static constexpr int kChannels = 16;
    static constexpr int kFirstPercussion = 11;
    static constexpr std::uint8_t kFree = 0xFF;
    static constexpr std::uint8_t kReleased = 0x80;

    struct Voice {
        std::uint8_t owner = kFree; // channel, with kReleased once its key is off
        std::uint8_t note = 0;
        std::uint8_t pitch = 0; // octave << 4 | semitone
        std::uint8_t scaling = 0;
        std::uint8_t volume = 0;
        std::uint8_t multiple = 0; // of the operator that is heard
        std::uint16_t frequency = 0;
        std::uint16_t age = 0;
    };

    std::uint8_t next();
    std::uint32_t next_length();
    void skip(std::uint32_t count);
    void event();
    void note_on(int note, int velocity);
    void note_off(int note);
    void control(int number, int value);
    void change_program(int program);

    void reset_chip();
    void set_mode(bool percussion);
    int allocate();
    void load_instrument(int slot, int program);
    void set_pitch(int slot);
    void write_frequency(int channel, std::uint16_t frequency, bool key_on);
    bool percussion_channel() const noexcept { return percussion_ && channel_ >= kFirstPercussion; }

    WriteRegister write_;
    const CmfSong* song_ = nullptr;
    std::size_t position_ = 0;
    std::int64_t wait_ = 0;
    std::uint8_t marker_ = 0; // status byte that songs may set with controller 0x66
    std::uint16_t clock_ = 0;
    int kind_ = 0;
    int channel_ = 0;
    bool percussion_ = false;
    int voices_ = kVoices;
    std::uint8_t rhythm_register_ = 0;
    std::array<Voice, kSlots> slots_{};
    std::array<std::uint8_t, kChannels> programs_{};
    std::array<int, kChannels> bends_{}; // 1/64 of a semitone
};

} // namespace jill
