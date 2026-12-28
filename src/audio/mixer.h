#pragma once

#include "audio/cmf.h"
#include "audio/device.h"
#include "audio/speaker.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

struct _opl3_chip;

namespace jill {

// The sound hardware of the original, mixed to 16-bit stereo: a Sound Blaster playing one FM song and
// one digitised sound, and the PC speaker, which has a single voice.
// Not synchronized; the host serializes the calls with its audio callback.
class Mixer {
public:
    static constexpr double kClock = 1193182;
    // The game reprograms the PC timer, faster when it feeds samples to the Sound Blaster.
    static constexpr double kSoundRate = kClock / 196;
    static constexpr double kSpeakerRate = kClock / 1024;

    explicit Mixer(int rate);
    ~Mixer();
    Mixer(const Mixer&) = delete;
    Mixer& operator=(const Mixer&) = delete;

    void set_devices(const AudioSettings& settings);

    void play_song(std::span<const std::byte> data); // repeats; a malformed file plays nothing
    bool song_playing() const noexcept { return devices_.music == AudioDevice::kNone || (song_.has_value() && player_->playing()); }

    // Either replaces the current sound.
    void play_sound(std::span<const std::uint8_t> samples);
    void play_speaker(std::span<const SpeakerStep> steps);
    bool sound_playing() const noexcept { return effect_playing_ || sound_position_ < static_cast<double>(sound_.size()); }
    void enable_sound(bool enabled) noexcept { sound_enabled_ = enabled; } // holds the current one

    void render(std::span<std::int16_t> interleaved);

    // Song ticks actually played per second, after the rounding of playbuffer and digi_intr.
    static double music_rate(int ticks_per_second, AudioDevice sounds = AudioDevice::kSoundBlaster);

private:
    void start_song();
    void music_tick();
    void effect_tick();
    double next_sample();
    double next_speaker();

    int rate_;
    std::unique_ptr<_opl3_chip> chip_;
    std::unique_ptr<CmfPlayer> player_;
    std::optional<CmfSong> song_;
    AudioSettings devices_;
    double music_gain_ = 1;
    double sound_gain_ = 1;
    double music_step_ = 0;
    double music_phase_ = 0;
    std::vector<std::uint8_t> sound_;
    double sound_position_ = 0;
    bool sound_enabled_ = true;

    Speaker effect_speaker_;
    std::vector<SpeakerStep> effect_;
    std::size_t effect_position_ = 0;
    int effect_wait_ = 0;
    int effect_frequency_ = 0; // last one requested, kept from one effect to the next
    bool effect_playing_ = false;
    double effect_phase_ = 0;
    Speaker music_speaker_;
    unsigned music_ticks_ = 0;
};

} // namespace jill
