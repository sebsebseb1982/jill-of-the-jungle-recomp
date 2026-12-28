#include "audio/mixer.h"

extern "C" {
#include "opl3.h"
}

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace jill {
namespace {

constexpr int kSoundCenter = 128;
constexpr double kSoundGain = 160; // 8-bit samples against the output of the FM emulator
constexpr double kEffectGain = 6000;
constexpr double kMelodyGain = 3500;

// Squared, so that equal steps of the volume sound about equal.
double volume_gain(int percent) {
    const double level = std::clamp(percent, 0, AudioSettings::kFullVolume) / static_cast<double>(AudioSettings::kFullVolume);
    return level * level;
}

} // namespace

Mixer::Mixer(int rate)
    : rate_(rate), chip_(std::make_unique<opl3_chip>()), effect_speaker_(rate), music_speaker_(rate) {
    if (rate <= 0) {
        throw std::invalid_argument("Mixer: invalid sampling rate");
    }
    OPL3_Reset(chip_.get(), static_cast<std::uint32_t>(rate));
    // Buffered writes are spaced in time: a key released then pressed again must restart its envelope.
    player_ = std::make_unique<CmfPlayer>(
        [chip = chip_.get()](std::uint8_t reg, std::uint8_t value) { OPL3_WriteRegBuffered(chip, reg, value); });
}

Mixer::~Mixer() = default;

double Mixer::music_rate(int ticks_per_second, AudioDevice sounds) {
    const bool digital = sounds == AudioDevice::kSoundBlaster;
    const int system_period = digital ? 196 * 16 : 1024 * 4; // timer clocks between two checks
    int period = static_cast<std::uint16_t>(0x1234DC / ticks_per_second);
    if (!digital) {
        period -= period / 4;
    }
    return kClock / system_period / (period / system_period + 1);
}

void Mixer::set_devices(const AudioSettings& settings) {
    const AudioSettings previous = std::exchange(devices_, settings);
    music_gain_ = volume_gain(settings.music_volume);
    sound_gain_ = volume_gain(settings.sound_volume);
    if (previous.sounds != settings.sounds) {
        sound_.clear();
        sound_position_ = 0;
        effect_playing_ = false;
        effect_speaker_.off();
    }
    if (!song_) {
        return;
    }
    if (previous.music != settings.music) {
        music_speaker_.off();
        start_song();
    } else {
        music_step_ = music_rate(song_->ticks_per_second, devices_.sounds) / rate_;
    }
}

void Mixer::start_song() {
    music_step_ = music_rate(song_->ticks_per_second, devices_.sounds) / rate_;
    music_phase_ = 0;
    player_->play(*song_);
}

void Mixer::play_song(std::span<const std::byte> data) {
    player_->stop();
    song_.reset();
    music_speaker_.off();
    try {
        song_ = parse_cmf(data);
    } catch (const std::runtime_error&) {
        return;
    }
    start_song();
}

void Mixer::play_sound(std::span<const std::uint8_t> samples) {
    sound_.assign(samples.begin(), samples.end());
    sound_position_ = 0;
    effect_playing_ = false;
}

void Mixer::play_speaker(std::span<const SpeakerStep> steps) {
    sound_.clear();
    effect_.assign(steps.begin(), steps.end());
    effect_position_ = 0;
    effect_wait_ = 0;
    effect_playing_ = !effect_.empty();
}

// our_pc_sound, called by the timer interrupt.
void Mixer::effect_tick() {
    if (--effect_wait_ > 0) {
        return;
    }
    if (effect_position_ >= effect_.size()) {
        effect_playing_ = false;
        effect_speaker_.off();
        return;
    }
    const SpeakerStep step = effect_[effect_position_++];
    if (step.frequency == SpeakerStep::kSilence) {
        effect_speaker_.off();
    } else if (step.frequency != effect_frequency_) {
        effect_speaker_.tone(step.frequency);
    }
    effect_frequency_ = step.frequency;
    effect_wait_ = static_cast<std::int16_t>(step.duration);
}

void Mixer::music_tick() {
    if (!player_->playing()) { // the game starts a finished song again
        player_->play(*song_);
    }
    player_->tick();
    if (devices_.music != AudioDevice::kSpeaker) {
        return;
    }
    // One voice for a whole song: go around the held notes fast enough to hear them as a chord.
    constexpr unsigned kTicksPerNote = 2;
    if (const auto pitches = player_->pitches(); pitches.empty()) {
        music_speaker_.off();
    } else {
        music_speaker_.tone(pitches[music_ticks_ / kTicksPerNote % pitches.size()]);
    }
    ++music_ticks_;
}

double Mixer::next_speaker() {
    if (effect_playing_ && sound_enabled_) {
        effect_phase_ += kSpeakerRate / rate_;
        while (effect_phase_ >= 1) {
            effect_phase_ -= 1;
            if (effect_playing_) {
                effect_tick();
            }
        }
        if (sound_gain_ > 0) {
            return effect_speaker_.next() * kEffectGain * sound_gain_; // an effect takes the speaker from the music
        }
    }
    return devices_.music == AudioDevice::kSpeaker ? music_speaker_.next() * kMelodyGain * music_gain_ : 0;
}

double Mixer::next_sample() {
    const auto index = static_cast<std::size_t>(sound_position_);
    if (!sound_enabled_ || index >= sound_.size()) {
        return 0;
    }
    const double fraction = sound_position_ - static_cast<double>(index);
    const double here = sound_[index] - kSoundCenter;
    const double next = index + 1 < sound_.size() ? sound_[index + 1] - kSoundCenter : 0;
    sound_position_ += kSoundRate / rate_;
    return (here + (next - here) * fraction) * kSoundGain * sound_gain_;
}

void Mixer::render(std::span<std::int16_t> interleaved) {
    for (std::size_t i = 0; i + 1 < interleaved.size(); i += 2) {
        if (song_) {
            music_phase_ += music_step_;
            while (music_phase_ >= 1) {
                music_phase_ -= 1;
                music_tick();
            }
        }
        std::int16_t music[2] = {};
        OPL3_GenerateResampled(chip_.get(), music);
        if (devices_.music != AudioDevice::kSoundBlaster) {
            music[0] = music[1] = 0;
        }
        const double sound = next_sample() + next_speaker();
        for (std::size_t side = 0; side < 2; ++side) {
            interleaved[i + side] = static_cast<std::int16_t>(std::clamp(std::lround(music[side] * music_gain_ + sound), -32768L, 32767L));
        }
    }
}

} // namespace jill
