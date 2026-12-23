#pragma once

#include "Event.h"

#include <vector>

// The sounds are calculated when the game starts, so there are no sound files. This file knows
// nothing about raylib: a sound is a list of numbers, and Game gives it to raylib.

inline constexpr int kSampleRate = 44100;  // numbers per second

// The sound of one event, each number -1..1.
std::vector<float> makeSound(Event event);
