#include "Sounds.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <random>

namespace {

enum class Kind { Tone, Noise };

// A sound is one or more notes, one after another or on top of each other. A note holds its
// pitch or slides to another. It gets louder during its rise and then fades out.
struct Note {
    Kind kind;
    float start;    // seconds, like the next two
    float seconds;
    float rise;
    float fromHz;
    float toHz;
    float volume;   // 0..1
};

std::vector<Note> notesOf(Event event) {
    using enum Kind;
    switch (event) {     // kind, start, seconds, rise, fromHz, toHz, volume
        case Event::PlayerSwing: return {{Noise, 0.00f, 0.16f, 0.050f, 1000, 3200, 0.36f}};
        case Event::SlimeSwing:  return {{Noise, 0.00f, 0.20f, 0.050f,  600, 1700, 0.40f}};
        case Event::SlimeHit:    return {{Tone,  0.00f, 0.11f, 0.003f,  360,  140, 0.24f},
                                         {Noise, 0.00f, 0.06f, 0.002f, 2600,  900, 0.22f}};
        case Event::SlimeKilled: return {{Tone,  0.00f, 0.24f, 0.003f,  620,  120, 0.18f},
                                         {Noise, 0.00f, 0.18f, 0.002f, 1500,  300, 0.18f},
                                         {Tone,  0.07f, 0.16f, 0.005f, 1760, 1760, 0.10f}};
        // Two tones that are almost the same rub against each other, which sounds like pain.
        case Event::PlayerHurt:  return {{Tone,  0.00f, 0.30f, 0.003f,  330,  120, 0.36f},
                                         {Tone,  0.00f, 0.30f, 0.003f,  352,  128, 0.26f},
                                         {Noise, 0.00f, 0.12f, 0.002f, 1600,  500, 0.26f}};
        case Event::Warning:     return {{Tone,  0.00f, 0.14f, 0.010f,  900, 1900, 0.18f}};
        case Event::Dash:        return {{Noise, 0.00f, 0.42f, 0.060f,  500, 2000, 0.42f},
                                         {Tone,  0.00f, 0.42f, 0.040f,  130,  300, 0.20f}};
        case Event::Spit:        return {{Tone,  0.00f, 0.13f, 0.004f,  700,  240, 0.20f},
                                         {Noise, 0.00f, 0.07f, 0.002f, 2400, 1000, 0.20f}};
        case Event::Tick:        return {{Tone,  0.00f, 0.04f, 0.002f, 2400, 2400, 0.28f}};
        // This one and GameWon start a little late, or the last kill would drown the first note.
        case Event::LevelCleared: return {{Tone, 0.12f, 0.18f, 0.005f,  523,  523, 0.22f},
                                          {Tone, 0.23f, 0.18f, 0.005f,  659,  659, 0.22f},
                                          {Tone, 0.34f, 0.18f, 0.005f,  784,  784, 0.22f},
                                          {Tone, 0.45f, 0.50f, 0.005f, 1047, 1047, 0.22f}};
        case Event::LevelLost:   return {{Tone,  0.00f, 0.28f, 0.005f,  392,  392, 0.32f},
                                         {Tone,  0.20f, 0.28f, 0.005f,  330,  330, 0.32f},
                                         {Tone,  0.40f, 0.80f, 0.005f,  262,  196, 0.36f}};
        case Event::GameWon:     return {{Tone,  0.12f, 0.18f, 0.005f,  523,  523, 0.20f},
                                         {Tone,  0.24f, 0.18f, 0.005f,  659,  659, 0.20f},
                                         {Tone,  0.36f, 0.18f, 0.005f,  784,  784, 0.20f},
                                         {Tone,  0.48f, 0.30f, 0.005f, 1047, 1047, 0.20f},
                                         {Tone,  0.72f, 0.18f, 0.005f,  784,  784, 0.20f},
                                         {Tone,  0.86f, 1.10f, 0.005f, 1047, 1047, 0.17f},
                                         {Tone,  0.86f, 1.10f, 0.005f,  659,  659, 0.12f},
                                         {Tone,  0.86f, 1.10f, 0.005f,  784,  784, 0.12f}};
        case Event::ScreenChanged: return {{Tone, 0.00f, 0.06f, 0.003f,  587,  587, 0.18f},
                                           {Tone, 0.05f, 0.10f, 0.003f,  880,  880, 0.18f}};
    }
    return {};
}

std::size_t samplesIn(float seconds) {
    return static_cast<std::size_t>(seconds * static_cast<float>(kSampleRate));
}

// One wave, for a phase of 0..1. The two overtones make it brighter than a pure sine, which
// small speakers can hardly play when it is low. Divided by 1.3 to stay within -1..1.
float wave(float phase) {
    const float angle = phase * 2.0f * std::numbers::pi_v<float>;
    return (std::sin(angle) + 0.4f * std::sin(2 * angle) + 0.2f * std::sin(3 * angle)) / 1.3f;
}

void addNote(std::vector<float>& sound, const Note& note) {
    std::minstd_rand random;  // without a seed, so the sound is the same every time
    std::uniform_real_distribution<float> randomHeight(-1.0f, 1.0f);

    const std::size_t first = samplesIn(note.start);
    const std::size_t count = samplesIn(note.seconds);
    float phase = 0.0f;
    float height = 1.0f;
    for (std::size_t i = 0; i < count; ++i) {
        const float time = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float progress = time / note.seconds;  // 0..1
        const float fade = (1.0f - progress) * (1.0f - progress);
        const float loudness = std::min(1.0f, time / note.rise) * fade;
        sound[first + i] += note.volume * loudness * height * wave(phase);

        phase += std::lerp(note.fromHz, note.toHz, progress) / static_cast<float>(kSampleRate);
        if (phase >= 1.0f) {
            phase -= 1.0f;
            // Noise is a tone whose every wave has a random height.
            if (note.kind == Kind::Noise) height = randomHeight(random);
        }
    }
}

}  // namespace

std::vector<float> makeSound(Event event) {
    const std::vector<Note> notes = notesOf(event);
    std::size_t length = 0;
    for (const Note& note : notes) {
        length = std::max(length, samplesIn(note.start) + samplesIn(note.seconds));
    }
    std::vector<float> sound(length);
    for (const Note& note : notes) addNote(sound, note);
    return sound;
}
