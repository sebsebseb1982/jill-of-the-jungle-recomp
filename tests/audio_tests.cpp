#include "audio/cmf.h"
#include "audio/mixer.h"
#include "check.h"
#include "core/binary_reader.h"
#include "core/data.h"
#include "game/episode.h"
#include "game/speaker_macro.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <map>
#include <utility>
#include <vector>

namespace {

using jill::CmfPlayer;
using Writes = std::vector<std::pair<int, int>>;

// Two instruments whose bytes tell where they come from.
std::vector<std::byte> make_song(const std::vector<int>& events, int count = 2) {
    std::vector<std::byte> file(0x28);
    const auto put = [&](std::size_t at, int value) { file[at] = static_cast<std::byte>(value); };
    put(0, 'C');
    put(1, 'T');
    put(2, 'M');
    put(3, 'F');
    put(4, 1);
    put(5, 1);
    put(6, 0x28);
    put(8, 0x28 + count * 16);
    put(0x0C, 96);
    put(0x24, count);
    for (int i = 0; i < count; ++i) {
        for (int j = 0; j < 16; ++j) {
            file.push_back(static_cast<std::byte>(j == 2 ? 0x45 : j == 3 ? 0x80 | i : i * 16 + j));
        }
    }
    for (const int value : events) {
        file.push_back(static_cast<std::byte>(value));
    }
    return file;
}

struct Session {
    explicit Session(const std::vector<int>& events)
        : song(jill::parse_cmf(make_song(events))), player([this](std::uint8_t reg, std::uint8_t value) { writes.emplace_back(reg, value); }) {
        player.play(song);
        writes.clear();
    }
    Writes tick() {
        writes.clear();
        player.tick();
        return writes;
    }
    Writes writes;
    jill::CmfSong song;
    CmfPlayer player;
};

bool wrote(const Writes& writes, int reg, int value) {
    return std::find(writes.begin(), writes.end(), std::pair(reg, value)) != writes.end();
}

void test_parse() {
    const auto file = make_song({0, 0xFF, 0x2F, 0});
    const auto song = jill::parse_cmf(file);
    CHECK(song.ticks_per_second == 96);
    CHECK(song.instrument_count() == 2);
    CHECK(song.instruments[16 + 5] == 16 + 5);
    CHECK(song.events.size() == 4);
    for (std::size_t size = 0; size < file.size() - 3; ++size) {
        CHECK_THROWS(jill::parse_cmf(std::span(file).first(size)));
    }
    auto broken = file;
    broken[0] = std::byte{'X'};
    CHECK_THROWS(jill::parse_cmf(broken));
}

void test_notes() {
    // Program 1 on channel 0, A4 at velocity 127, two ticks, off; then the end.
    Session session({0, 0xC0, 1, 0, 0x90, 69, 127, 2, 0x80, 69, 0, 1, 0xFF, 0x2F, 0});
    const auto on = session.tick();
    CHECK(wrote(on, 0x20, 16));
    CHECK(wrote(on, 0x40, 0x45));
    CHECK(wrote(on, 0xC0, 26));
    // Level 62 of 63 scaled by 255/256 and truncated, with the scaling bits kept.
    CHECK(wrote(on, 0x43, 0x80 | (0x3F - (62 * 255 >> 8))));
    // Octave 4, ninth semitone: 577 is 440 Hz on the chip.
    const int frequency = 577 | 4 << 10;
    CHECK(wrote(on, 0xA0, frequency & 0xFF));
    CHECK(on.back() == std::pair(0xB0, frequency >> 8 | 0x20));
    CHECK(session.tick().empty());
    CHECK(session.tick() == (Writes{{0xA0, frequency & 0xFF}, {0xB0, frequency >> 8}}));
    CHECK(session.player.playing());
    session.tick();
    CHECK(!session.player.playing());
}

void test_voice_stealing() {
    // Ten notes on one channel at successive ticks: the tenth takes the voice of the first.
    std::vector<int> events;
    for (int i = 0; i < 10; ++i) {
        events.insert(events.end(), {i == 0 ? 0 : 1, 0x90, 60 + i, 100});
    }
    events.insert(events.end(), {1, 0xFF, 0x2F, 0});
    Session session(events);
    for (int i = 0; i < 9; ++i) {
        CHECK(session.tick().back().first == 0xB0 + i);
    }
    const auto stolen = session.tick();
    CHECK(stolen.front().first == 0xA0);
    CHECK((stolen[1].second & 0x20) == 0);
    CHECK(stolen.back().first == 0xB0);
    CHECK((stolen.back().second & 0x20) != 0);
}

void test_percussion() {
    // Rhythm mode, snare (channel 12) on then off.
    Session session({0, 0xBB, 0x67, 1, 0, 0xCC, 1, 0, 0x9C, 60, 127, 1, 0x9C, 60, 0, 1, 0xFF, 0x2F, 0});
    const auto on = session.tick();
    CHECK(wrote(on, 0xBD, 0xE0));
    CHECK(wrote(on, 0x34, 16));      // one operator only
    CHECK(!wrote(on, 0x37, 16 + 1));
    CHECK(on.back() == std::pair(0xBD, 0xE8));
    CHECK(session.tick().back() == std::pair(0xBD, 0xE0));
}

void test_bend_and_marker() {
    Session session({0, 0x90, 60, 100, 1, 0xB0, 0x68, 127, 1, 0xB0, 0x66, 0, 1, 0xFF, 0x2F, 0});
    const auto on = session.tick();
    const auto bent = session.tick();
    CHECK(bent.size() == 2);
    CHECK(bent[0].second > on[on.size() - 2].second);
    CHECK((bent[1].second & 0x20) != 0);
    session.tick();
    CHECK(!session.player.playing()); // marker zero is how a song asks to be restarted
}

// Whatever the bytes, playback ends and stays inside the data.
void test_garbage() {
    std::uint32_t seed = 1;
    for (int round = 0; round < 300; ++round) {
        std::vector<int> events;
        for (int i = 0; i < 200; ++i) {
            seed = seed * 0x015A4E35 + 1;
            events.push_back(static_cast<int>(seed >> 16 & 0xFF) & (i % 2 != 0 ? 0x03 | (round & 0xFF) : 0xFF));
        }
        Session session(events);
        for (int i = 0; i < 2000; ++i) {
            session.player.tick();
        }
    }
}

double loudness(const std::vector<std::int16_t>& samples) {
    double sum = 0;
    for (const auto sample : samples) {
        sum += static_cast<double>(sample) * sample;
    }
    return std::sqrt(sum / static_cast<double>(samples.size()));
}

void test_mixer() {
    CHECK(std::abs(jill::Mixer::music_rate(96) - 95.12) < 0.01);
    jill::Mixer mixer(48000);
    std::vector<std::int16_t> buffer(2 * 4800);
    mixer.render(buffer);
    CHECK(loudness(buffer) < 2);

    const std::vector<std::uint8_t> square = [] {
        std::vector<std::uint8_t> samples(609);
        for (std::size_t i = 0; i < samples.size(); ++i) {
            samples[i] = (i / 8) % 2 != 0 ? 228 : 28;
        }
        return samples;
    }();
    mixer.play_sound(square);
    CHECK(mixer.sound_playing());
    mixer.enable_sound(false);
    mixer.render(buffer);
    CHECK(loudness(buffer) < 2);
    CHECK(mixer.sound_playing()); // held, not dropped
    mixer.enable_sound(true);
    mixer.render(buffer);
    CHECK(loudness(buffer) > 5000);
    mixer.render(std::span(buffer).first(200)); // 609 samples last 100.03 ms
    CHECK(!mixer.sound_playing());

    mixer.play_song({});
    CHECK(!mixer.song_playing());
    mixer.play_song(make_song({0, 0x90, 69, 127, 40, 0x80, 69, 0, 1, 0xFF, 0x2F, 0}));
    for (int i = 0; i < 20; ++i) { // the song lasts 0.43 s and repeats
        mixer.render(buffer);
        CHECK(mixer.song_playing());
    }
}

void test_speaker() {
    using jill::AudioDevice;
    CHECK(std::abs(jill::Mixer::music_rate(96, AudioDevice::kSpeaker) - 97.10) < 0.01);
    jill::Mixer mixer(48000);
    std::vector<std::int16_t> buffer(2 * 4800); // 100 ms
    const auto crossings = [&] {
        int count = 0;
        for (std::size_t i = 2; i < buffer.size(); i += 2) {
            count += buffer[i - 2] <= 0 && buffer[i] > 0;
        }
        return count;
    };
    // 1 kHz for 0.2 s, then silence for 0.1 s.
    const std::vector<jill::SpeakerStep> steps = {{1000, 233}, {jill::SpeakerStep::kSilence, 117}};
    mixer.play_speaker(steps);
    mixer.render(buffer);
    CHECK(std::abs(crossings() - 100) <= 1);
    mixer.enable_sound(false);
    mixer.render(buffer);
    CHECK(loudness(buffer) < 2);
    mixer.enable_sound(true);
    mixer.render(buffer);
    CHECK(mixer.sound_playing());
    mixer.render(std::span(buffer).first(1000));
    mixer.render(std::span(buffer).first(7000));
    CHECK(loudness({buffer.begin(), buffer.begin() + 7000}) < 2);
    mixer.render(buffer);
    CHECK(!mixer.sound_playing());

    // The same song on each device.
    auto song = make_song({0, 0x90, 69, 127, 40, 0x80, 69, 0, 1, 0xFF, 0x2F, 0});
    song[0x28 + 1] = std::byte{0x21}; // a carrier that attacks at once and holds
    song[0x28 + 5] = std::byte{0xF0};
    song[0x28 + 7] = std::byte{0x0F};
    mixer.play_song(song);
    mixer.set_devices({AudioDevice::kSpeaker, AudioDevice::kSoundBlaster});
    mixer.render(buffer); // the first note waits for a music tick
    mixer.render(buffer);
    // The instrument multiplies the frequency by its carrier factor, 1; 440 Hz here.
    CHECK(std::abs(crossings() - 44) <= 2);
    mixer.set_devices({AudioDevice::kNone, AudioDevice::kSpeaker});
    mixer.render(buffer);
    CHECK(loudness(buffer) < 2);
    CHECK(mixer.song_playing());
    mixer.set_devices({});
    mixer.render(buffer);
    mixer.render(buffer);
    CHECK(loudness(buffer) > 100);
}

// Each volume only acts on its own half of the mix, whatever the device.
void test_volumes() {
    using jill::AudioDevice;
    using jill::AudioSettings;
    auto song = make_song({0, 0x90, 69, 127, 127, 0x80, 69, 0, 1, 0xFF, 0x2F, 0});
    song[0x28 + 1] = std::byte{0x21}; // a carrier that attacks at once and holds
    song[0x28 + 5] = std::byte{0xF0};
    song[0x28 + 7] = std::byte{0x0F};
    const auto level = [&](const AudioSettings& settings, bool music, bool sound) {
        jill::Mixer mixer(48000);
        std::vector<std::int16_t> buffer(2 * 4800);
        mixer.set_devices(settings);
        if (music) {
            mixer.play_song(song);
        }
        mixer.render(buffer);
        if (sound && settings.sounds == AudioDevice::kSpeaker) {
            mixer.play_speaker(std::vector<jill::SpeakerStep>{{1000, 1000}});
        } else if (sound) {
            std::vector<std::uint8_t> samples(2000);
            for (std::size_t i = 0; i < samples.size(); ++i) {
                samples[i] = (i / 8) % 2 != 0 ? 228 : 28;
            }
            mixer.play_sound(samples);
        }
        mixer.render(buffer);
        return loudness(buffer);
    };
    for (const auto device : {AudioDevice::kSoundBlaster, AudioDevice::kSpeaker}) {
        const double music = level({device, device}, true, false);
        const double sound = level({device, device}, false, true);
        CHECK(music > 100 && sound > 100);
        CHECK(std::abs(level({device, device, 50, 100}, true, false) / music - 0.25) < 0.01);
        CHECK(std::abs(level({device, device, 100, 50}, false, true) / sound - 0.25) < 0.01);
        CHECK(level({device, device, 0, 100}, true, false) < 2);
        CHECK(level({device, device, 100, 0}, false, true) < 2);
        CHECK(std::abs(level({device, device, 100, 0}, true, false) / music - 1) < 0.01);
        CHECK(std::abs(level({device, device, 0, 100}, false, true) / sound - 1) < 0.01);
        // A silent effect leaves the speaker to the music.
        CHECK(std::abs(level({device, device, 100, 0}, true, true) / music - 1) < 0.01);
    }
}

void test_speaker_macros(const jill::Episode& episode) {
    int macros = 0;
    for (const auto& macro : episode.sounds().sequences) {
        if (macro.empty()) {
            continue;
        }
        const auto steps = jill::expand_speaker_macro(episode.exe(), macro);
        int duration = 0;
        for (const auto& step : steps) {
            duration += step.duration;
        }
        CHECK(!steps.empty() && duration > 0);
        CHECK(duration < 20 * 1166);
        ++macros;
    }
    CHECK(macros > 60);
    // A plain A, then shape 7 (440, 880, 1760, 3520 Hz arpeggio, four interrupts each).
    const std::byte plain[] = {std::byte{0x39}, std::byte{2}, std::byte{0}};
    CHECK(jill::expand_speaker_macro(episode.exe(), plain) == (std::vector<jill::SpeakerStep>{{861, 128}}));
    const std::byte shaped[] = {std::byte{0xF0}, std::byte{7}, std::byte{0x30}, std::byte{1}, std::byte{0}};
    const auto steps = jill::expand_speaker_macro(episode.exe(), shaped);
    CHECK(steps.size() == 16);
    CHECK(steps[0] == (jill::SpeakerStep{439, 4}));
    CHECK(steps[3] == (jill::SpeakerStep{3519, 4}));
}

int test_songs(const std::filesystem::path& root) {
    const auto report = jill::inspect_data_directory(root);
    if (!report.any_ready()) {
        std::cout << "No game data in " << root << ", songs skipped\n";
        return 0;
    }
    const jill::DataDirectory directory(root);
    int songs = 0;
    for (const auto& [name, path] : directory.entries()) {
        if (path.extension() != ".DDT" && path.extension() != ".ddt") {
            continue;
        }
        const auto song = jill::parse_cmf(jill::read_file_bytes(path));
        int notes = 0;
        CmfPlayer player([&](std::uint8_t reg, std::uint8_t value) { notes += reg >= 0xB0 && reg <= 0xB8 && (value & 0x20) != 0; });
        player.play(song);
        int ticks = 0;
        while (player.playing() && ticks < 96 * 3600) {
            player.tick();
            ++ticks;
        }
        std::cout << name << ": " << ticks / jill::Mixer::music_rate(song.ticks_per_second) << " s, " << notes << " notes\n";
        CHECK(!player.playing());
        CHECK(notes > 100);
        ++songs;
    }
    CHECK(songs > 0);
    for (const auto& status : report.episodes) {
        if (status.ready()) {
            test_speaker_macros(jill::Episode(root, status.number));
        }
    }
    return songs;
}

} // namespace

int main(int argc, char** argv) {
    test_parse();
    test_notes();
    test_voice_stealing();
    test_percussion();
    test_bend_and_marker();
    test_garbage();
    test_mixer();
    test_speaker();
    test_volumes();
    test_songs(argc > 1 ? argv[1] : "data");
    return 0;
}
