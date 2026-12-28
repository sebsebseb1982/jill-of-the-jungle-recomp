#pragma once

#include <cstdint>

namespace jill {

enum class AudioDevice : std::uint8_t { kSoundBlaster, kSpeaker, kNone };

// The original used the Sound Blaster for both, or the speaker for sounds only. Music on the speaker
// is an addition of this port.
struct AudioSettings {
    static constexpr int kFullVolume = 100; // percent; the balance of the original
    AudioDevice music = AudioDevice::kSoundBlaster;
    AudioDevice sounds = AudioDevice::kSoundBlaster; // never kNone: N turns sounds off
    int music_volume = kFullVolume; // these too are an addition
    int sound_volume = kFullVolume;
    bool operator==(const AudioSettings&) const = default;
};

// One step of a PC speaker effect.
struct SpeakerStep {
    static constexpr std::uint16_t kSilence = 0xFFFF;
    std::uint16_t frequency = kSilence; // Hz
    std::uint16_t duration = 0;         // in interrupts, see Mixer::kSpeakerRate
    bool operator==(const SpeakerStep&) const = default;
};

} // namespace jill
