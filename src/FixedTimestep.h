#pragma once

#include <algorithm>

// Turns variable frame times into a whole number of fixed-length simulation
// steps, so the game behaves the same at 30 and 144 fps.
class FixedTimestep {
public:
    static constexpr int kStepsPerSecond = 60;
    static constexpr double kStep = 1.0 / kStepsPerSecond;
    // After a long stall, drop time rather than run a burst of catch-up steps.
    static constexpr double kMaxFrame = 0.25;

    // Adds one frame of real time; returns how many steps to simulate now.
    int advance(double frameSeconds) {
        accumulator_ += std::clamp(frameSeconds, 0.0, kMaxFrame);
        int steps = 0;
        while (accumulator_ >= kStep) {
            accumulator_ -= kStep;
            ++steps;
        }
        return steps;
    }

    // How far we are into the next step, 0..1. Used to smooth drawing.
    float alpha() const { return static_cast<float>(accumulator_ / kStep); }

private:
    double accumulator_ = 0.0;
};
