#include "audio/speaker.h"

#include <algorithm>
#include <cmath>

namespace jill {

void Speaker::tone(int frequency) {
    constexpr int kClock = 0x1234DD;
    if (frequency > 0x12) {
        step_ = static_cast<double>(kClock) / (kClock / frequency) / rate_;
    }
}

double Speaker::next() {
    if (step_ == 0) {
        return 0;
    }
    // Time spent in the high half between 0 and x periods.
    const auto high = [](double x) {
        const double whole = std::floor(x);
        return whole / 2 + std::min(x - whole, 0.5);
    };
    const double end = phase_ + step_;
    const double level = (high(end) - high(phase_)) / step_ * 2 - 1;
    phase_ = end - std::floor(end);
    return level;
}

} // namespace jill
