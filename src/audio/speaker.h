#pragma once

namespace jill {

// The PC speaker: a square wave whose period is a whole number of timer clocks, or silence.
class Speaker {
public:
    explicit Speaker(int rate) : rate_(rate) {}

    void tone(int frequency); // below 19 Hz the original leaves the speaker as it is
    void off() { step_ = 0; }
    double next(); // -1 to 1, averaged over one output sample to limit aliasing

private:
    int rate_;
    double step_ = 0; // periods per output sample
    double phase_ = 0;
};

} // namespace jill
