#include "game/speaker_macro.h"

#include <algorithm>

namespace jill {
namespace {

constexpr std::byte kSelectShape{0xF0};
constexpr int kClockRate = 0x40; // xclockrate without digitised sounds
constexpr int kShapes = 40;
constexpr int kShapeSteps = 128;
constexpr int kNotes = 9 * 16; // twelve notes and four blanks per octave
constexpr int kOctave = 16;
constexpr std::size_t kMaximumSteps = 0x2000;

int note_frequency(const ExeImage& exe, int note) {
    return note >= 0 && note < kNotes ? exe.word("_notetable", static_cast<std::size_t>(note)) : 0;
}

} // namespace

std::vector<SpeakerStep> expand_speaker_macro(const ExeImage& exe, std::span<const std::byte> macro) {
    std::vector<SpeakerStep> steps;
    const auto add = [&](int frequency, int duration) {
        steps.push_back({static_cast<std::uint16_t>(frequency), static_cast<std::uint16_t>(duration)});
    };
    const auto shape = [&](int index, int count, int length, int note) {
        const int base = note_frequency(exe, note + kOctave);
        int i = 0;
        do {
            const int value = exe.word("_SOUNDS", static_cast<std::size_t>(index * kShapeSteps + i));
            add(value == -1 ? SpeakerStep::kSilence : value * base >> 10, length);
            ++i;
        } while (i < count && steps.size() < kMaximumSteps);
    };
    int selected = -1;
    std::size_t at = 0;
    const auto next = [&] { return at < macro.size() ? static_cast<int>(static_cast<signed char>(macro[at++])) : 0; };
    do {
        if (at < macro.size() && macro[at] == kSelectShape) {
            ++at;
            selected = next();
        }
        const int note = next();
        const int duration = next() * kClockRate;
        if (selected < 0 || selected >= kShapes) {
            add(note_frequency(exe, note), duration);
            continue;
        }
        const int length = std::max(1, exe.word("_SOUNDS", static_cast<std::size_t>(kShapes * kShapeSteps + selected)));
        if (const int rest = duration - length * kShapeSteps; rest > 0) {
            shape(selected, kShapeSteps, length, note);
            add(SpeakerStep::kSilence, rest);
        } else {
            shape(selected, std::max(0, duration) / length, length, note);
        }
    } while (at < macro.size() && macro[at] != std::byte{0} && steps.size() < kMaximumSteps);
    return steps;
}

} // namespace jill
