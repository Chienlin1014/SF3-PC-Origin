// SF3-PC-Origin - keeps the sound under full scale without cutting its tops off. The game's spells add up to 2.4 times
// what 16 bits hold; the Saturn cuts there, which crackles. This looks 5 ms ahead and turns the sound down in time, both
// sides alike, and slowly up again. What stays under the limit goes through as it is, 5 ms later.
#pragma once
#include <algorithm>
#include <cmath>
class Limiter {
public:
    explicit Limiter(float top) : top_(top) { std::fill(need_, need_ + kAhead, 1.f); std::fill(gain_, gain_ + kAhead, 1.f); }
    void run(float& l, float& r) {
        float g = std::min(1.f, (float)(sum_ / kAhead));            // of the sample that goes out now: all of these knew of it
        float peak = std::max(std::fabs(l), std::fabs(r));
        need_[at_] = peak > top_ ? top_ / peak : 1.f;
        float low = *std::min_element(need_, need_ + kAhead);       // what the loudest of the next 5 ms needs
        held_ = std::min(low, held_ + (1.f - held_) * kRelease);
        sum_ += held_ - gain_[at_];
        gain_[at_] = held_;
        std::swap(l, ahead_[at_][0]); std::swap(r, ahead_[at_][1]);
        if (++at_ == kAhead) { at_ = 0; sum_ = 0; for (float g : gain_) sum_ += g; }     // no error piles up
        l = std::clamp(l * g, -1.f, 1.f); r = std::clamp(r * g, -1.f, 1.f);
        least_ = std::min(least_, g);
    }
    float least() const { return least_; }          // the most it has turned down
private:
    static const int kAhead = 220;                  // samples at 44 100 Hz
    static constexpr float kRelease = 1.f / (44100 * .25f);
    float top_, held_ = 1, least_ = 1, need_[kAhead], gain_[kAhead], ahead_[kAhead][2] = {};
    double sum_ = kAhead;
    int at_ = 0;
};
