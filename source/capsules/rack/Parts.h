#pragma once

#include "../../library/rumination-lab/sound/Clock.h"
#include "../../library/rumination-lab/sound/ComplexOscillator.h"
#include "../../library/rumination-lab/sound/Crush.h"
#include "../../library/rumination-lab/sound/Echo.h"
#include "../../library/rumination-lab/sound/Frame.h"
#include "../../library/rumination-lab/sound/Glide.h"
#include "../../library/rumination-lab/sound/Grains.h"
#include "../../library/rumination-lab/sound/Heat.h"
#include "../../library/rumination-lab/sound/Isolator.h"
#include "../../library/rumination-lab/sound/Lorenz.h"
#include "../../library/rumination-lab/sound/Melody.h"
#include "../../library/rumination-lab/sound/Random.h"
#include "../../library/rumination-lab/sound/SpringTank.h"
#include "../../library/rumination-lab/sound/SynthVoice.h"
#include "../../library/rumination-lab/sound/Wander.h"
#include "../../library/rumination-lab/sound/Wash.h"
#include "../../library/rumination-lab/sound/Whalesong.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>
#include <optional>

// What can be in a box. Each is what the page's make() does (sketch/rack.html), with the same block of the library. Its dials, where they start and how far
// movement goes are the page's own, in PartTable.h.
//
// Making one asks for memory and can take several milliseconds, so it is never done on the audio thread (Rack.h, Shelf). Nothing after that allocates.
namespace capsule::parts
{
using rumination::Frame;
inline constexpr int frame = 128;                      // movement and settings are worked out this often
inline constexpr auto tick = rumination::tickSamples;  // and the clock this often
using Ticks = std::array<rumination::Clock::Now, frame / tick>;

inline double unit (double x) noexcept { return std::clamp (x, 0.0, 1.0); }
inline double times (double low, double high, double x) noexcept { return low * std::pow (high / low, x); }
// In key, Pitch only picks the octave: the place on its travel of the key's note in that octave, C to B, as in BassMKR.
inline double rooted (double x, int key) noexcept
{
    const auto note = 69.0 + 12.0 * std::log2 (times (32.0, 880.0, x) / 440.0);
    auto near = key + 12 * std::max (2, static_cast<int> (std::floor (note / 12.0 + 1.0e-4)));
    if (near > 81)   // past the top of the dial
        near -= 12;
    return std::log (440.0 * std::pow (2.0, (near - 69) / 12.0) / 32.0) / std::log (880.0 / 32.0);
}
inline double either (double x) noexcept { return 2.0 * x - 1.0; }
inline double held (double x) noexcept { return std::clamp (x, -1.0, 1.0); }
inline std::size_t index (int i) noexcept { return static_cast<std::size_t> (i); }
// The page hands its settings to a block as floats.
inline float asFloat (double x) noexcept { return static_cast<float> (x); }
inline double rounded (double x) noexcept { return static_cast<double> (static_cast<float> (x)); }

struct Note
{
    bool isOn = false;
    int at = 0;                      // samples into the frame
    double up = 0.0, force = 0.0;    // semitones over the riff's home note
};
struct Notes
{
    std::array<Note, 32> list {};
    std::size_t count = 0;
};
struct Hears
{
    double input = 0.0, source = 0.0, output = 0.0;
};

// What a part is told at the start of each frame.
struct Told
{
    std::array<double, 4> dial {}, pushed {};   // 0 to 1, with what movement has added, and how much that is
    int way = 0;                                // the switch
    bool inTime = false, held = false, pressed = false;
    const Ticks* ticks = nullptr;
    // For the movers.
    Hears hears;
    double other = 0.0;                         // where the other one is
    bool otherRests = false, onFrames = false;
    std::uint32_t riff = 0;
    int scale = -1;                             // for Melody: the key's scale, or -1 to go by its own dial
    double up = 0.0;                            // for a drone that Melody plays: the note it is on
};

class Sound
{
public:
    Sound() = default;
    Sound (const Sound&) = delete;
    Sound& operator= (const Sound&) = delete;
    virtual ~Sound() = default;
    virtual void prepare (double rate) = 0;
    virtual void begin (const Told&) noexcept = 0;
    // `samples` of the frame, from sample `from` of it. What it makes goes in out.
    virtual void run (const Frame* in, Frame* out, int from, int samples) noexcept = 0;
    // A source only. A note, by how far it is over the riff's home note; for one that is a drone, just its pitch.
    virtual void strike (const Note&) noexcept {}
    virtual void release() noexcept {}
    [[nodiscard]] virtual double gain() const noexcept { return 1.0; }
};

// ---- Sources

class Complex final : public Sound
{
public:
    void prepare (double rate) override { voice.prepare (rate); }
    void begin (const Told& t) noexcept override
    {
        hz = times (32.0, 880.0, t.dial[0]);
        ratio = times (0.25, 8.0, t.dial[1]);
        now.fold = asFloat (t.dial[3]);
        now.mod = t.way != 0 ? 0.0f : asFloat (t.dial[2]);
        now.damp = t.way != 0 ? asFloat (t.dial[2]) : 0.0f;
        now.way = static_cast<rumination::ComplexOscillator::Way> (t.way);
        aim (t.up);
    }
    void strike (const Note& note) noexcept override { aim (note.up); }
    void run (const Frame*, Frame* out, int, int samples) noexcept override
    {
        for (int i = 0; i < samples; ++i, ++gone)
        {
            // Its pitches glide over a frame, a tick at a time.
            if (gone % tick == 0)
            {
                const auto far = std::min (1.0f, static_cast<float> (gone + tick) / static_cast<float> (frame));
                now.hzA = fromA * std::pow (toA / fromA, far);
                now.hzB = fromB * std::pow (toB / fromB, far);
                voice.set (now);
            }
            const auto x = static_cast<float> (0.55 * static_cast<double> (voice.tick()));
            out[i] = { x, x };
        }
    }

private:
    void aim (double semitones) noexcept
    {
        const auto to = hz * std::pow (2.0, semitones / 12.0);
        fromA = now.hzA;
        fromB = now.hzB;
        toA = asFloat (to);
        toB = asFloat (to * ratio);
        gone = 0;
    }
    rumination::ComplexOscillator voice;
    rumination::ComplexOscillator::Settings now;
    double hz = 110.0, ratio = 1.5;
    float fromA = 110.0f, fromB = 165.0f, toA = 110.0f, toB = 165.0f;
    int gone = 0;
};

class Tones final : public Sound
{
public:
    void prepare (double rate) override { turn = 2.0 * std::numbers::pi / rate / 2.0; }
    void begin (const Told& t) noexcept override
    {
        hz = times (32.0, 880.0, t.dial[0]);
        to = hz * std::pow (2.0, t.up / 12.0);
        interval = times (1.0, 4.0, t.dial[1]);
        beat = times (0.02, 18.0, t.dial[2]);
        fold = t.dial[3];
        if (pitch <= 0.0)
            pitch = to;
    }
    void strike (const Note& note) noexcept override { to = hz * std::pow (2.0, note.up / 12.0); }
    void run (const Frame*, Frame* out, int, int samples) noexcept override
    {
        constexpr auto round = 2.0 * std::numbers::pi;
        for (int i = 0; i < samples; ++i)
        {
            f += (fold - f) * 0.001;
            pitch += (to - pitch) * 0.002;
            const auto on = std::min (1.0, f * 20.0), deep = 0.25 + 13.2 * std::pow (f, 0.95);
            const auto folded = [&] (double x) { return x + (0.72 * std::sin (x * 1.266 * deep) / std::min (deep, 1.35) - x) * on; };
            auto l = 0.0, r = 0.0;
            for (int o = 0; o < 2; ++o)   // twice over, as the fold makes overtones
            {
                a = std::fmod (a + pitch * turn, round);
                b = std::fmod (b + (pitch + beat) * turn, round);
                d = std::fmod (d + pitch * interval * turn, round);
                const auto x = std::sin (a), y = std::sin (b), z = std::sin (d);
                const auto left = folded (x * 0.3 + y * 0.36 + z * 0.13), right = folded (x * 0.3 + y * 0.24 + z * 0.24);
                l += 0.25 * (left + wasL);
                r += 0.25 * (right + wasR);
                wasL = left;
                wasR = right;
            }
            out[i] = { static_cast<float> (0.8 * l), static_cast<float> (0.8 * r) };
        }
    }

private:
    double turn = 0.0, a = 0.0, b = 1.3, d = 2.1, f = 0.0, pitch = 0.0, hz = 110.0, to = 110.0, interval = 1.5, beat = 0.5, fold = 0.0, wasL = 0.0, wasR = 0.0;
};

// Eight of the engine's 24 models, those whose notes die away as Decay says.
class Voice final : public Sound
{
public:
    void prepare (double rate) override { voice.prepare (rate, rumination::Random { 1 }.stream ("voice")); }
    void begin (const Told& t) noexcept override
    {
        const auto a = t.dial[1], b = t.dial[2], decay = t.dial[3];
        if (t.way != way)
        {
            loud = way < 0 ? 1.0 : 0.0;   // another model is a cut: come up from nothing
            way = t.way;
        }
        std::array<double, 3> knobs {};   // harmonics, timbre, morph
        switch (way)
        {
            case 0: knobs = { either (a), 0.5, b }; break;   // as the page has it: the left half of Detune is all one setting
            case 1: knobs = { b, a, 0.5 }; break;
            case 2: knobs = { b, a, 0.5 }; break;
            case 3: knobs = { a, b, 0.5 }; break;
            case 4: knobs = { a, b, 0.75 * decay }; break;
            case 5: knobs = { a, b, 0.5 }; break;
            case 6: knobs = { 0.0, a, b }; break;
            default: knobs = { a, 0.3, b }; break;
        }
        hz = times (32.0, 880.0, t.dial[0]);
        voice.set ({ .model = kinds[index (way)].model, .frequency = rounded (69.0 + 12.0 * std::log2 (hz / 440.0)), .harmonics = rounded (knobs[0]), .timbre = rounded (knobs[1]), .morph = rounded (knobs[2]), .decay = rounded (decay), .colour = 0.0 });
        if (t.pressed)
            voice.strike (hz, 1.0);
    }
    void strike (const Note& note) noexcept override { voice.strike (hz * std::pow (2.0, note.up / 12.0), note.force); }
    void release() noexcept override { voice.release(); }
    void run (const Frame*, Frame* out, int, int samples) noexcept override
    {
        const auto level = kinds[index (std::max (0, way))].gain;
        for (int i = 0; i < samples; ++i)
        {
            loud = std::min (1.0, loud + 0.004);
            const auto x = static_cast<float> (level * loud * static_cast<double> (voice.tick().left));
            out[i] = { x, x };
        }
    }

private:
    using Engine = rumination::SynthVoice;
    struct Kind
    {
        Engine::Model model;
        double gain;
    };
    static constexpr std::array<Kind, 8> kinds { { { Engine::Model::twoWaves, 1.0 }, { Engine::Model::filtered, 1.7 }, { Engine::Model::folder, 1.25 }, { Engine::Model::fm, 1.15 },
        { Engine::Model::pluckedString, 4.0 }, { Engine::Model::wavetable, 1.3 }, { Engine::Model::harmonics, 0.95 }, { Engine::Model::chords, 1.5 } } };
    Engine voice;
    double hz = 164.81, loud = 1.0;
    int way = -1;
};

// What comes into the plugin, by way of `in`.
class Input final : public Sound
{
public:
    void prepare (double rate) override { block.prepare (rate); }
    void begin (const Told& t) noexcept override
    {
        block.set ({ .low = asFloat (either (t.dial[0])), .mid = asFloat (either (t.dial[1])), .high = asFloat (either (t.dial[2])) });
        level = 4.0 * t.dial[3] * t.dial[3];
    }
    void run (const Frame* in, Frame* out, int, int samples) noexcept override
    {
        for (int i = 0; i < samples; ++i)
        {
            const auto x = block.tick (in[i]);
            now += (level - now) * 0.002;
            out[i] = { static_cast<float> (now * static_cast<double> (x.left)), static_cast<float> (now * static_cast<double> (x.right)) };
        }
    }

private:
    rumination::Isolator block;
    double now = 1.0, level = 1.0;
};

// ---- Effects

class Wash final : public Sound
{
public:
    void prepare (double rate) override { block.prepare (rate, rumination::Random { 1 }.stream ("wash")); }
    void begin (const Told& t) noexcept override
    {
        block.set ({ .size = rounded (t.dial[0]), .dense = rounded (t.dial[1]), .regen = rounded (t.dial[3]), .tone = rounded (either (t.dial[2])), .index = 0.0, .speed = 0.5, .mix = 1.0,
            .style = t.way, .change = rumination::Wash::glide, .hold = t.held });
    }
    void run (const Frame* in, Frame* out, int, int samples) noexcept override
    {
        for (int i = 0; i < samples; ++i)
            out[i] = block.tick (in[i]);
    }
    [[nodiscard]] double gain() const noexcept override { return 1.3; }

private:
    rumination::Wash block;
};

class Spring final : public Sound
{
public:
    void prepare (double rate) override { block.prepare (rate, rumination::Random { 1 }.stream ("spring")); }
    void begin (const Told& t) noexcept override
    {
        if (t.pressed)
            block.kick (asFloat (t.dial[2]));
        block.set ({ .mix = 1.0f, .leak = asFloat (4.0 * t.dial[1] * t.dial[1]), .drive = asFloat (t.dial[0]), .feedback = asFloat (t.dial[3]) });
    }
    void run (const Frame* in, Frame* out, int, int samples) noexcept override
    {
        for (int i = 0; i < samples; ++i)
            out[i] = block.tick (in[i]);
    }

private:
    rumination::SpringTank block;
};

class Whalesong final : public Sound
{
public:
    void prepare (double rate) override { block.prepare (rate); }
    void begin (const Told& t) noexcept override
    {
        fedTo = std::pow (4.0, t.dial[2]);
        const auto part = [&] (int k) { return asFloat (std::max (0.0, 1.0 - std::abs (3.0 * t.dial[3] - k))); };   // Shape goes from low to band to high to notch
        block.set ({ 0.75f, asFloat (times (20.0, 20000.0, t.dial[0])), asFloat (t.dial[1]), t.way == 1, part (0), part (1), part (2), part (3) });
    }
    void run (const Frame* in, Frame* out, int, int samples) noexcept override
    {
        for (int i = 0; i < samples; ++i)
        {
            fed += (fedTo - fed) * 0.002;
            out[i] = block.tick ({ static_cast<float> (fed * static_cast<double> (in[i].left)), static_cast<float> (fed * static_cast<double> (in[i].right)) });
        }
    }
    [[nodiscard]] double gain() const noexcept override { return -1.0; }   // the circuit turns the sound upside down: turned back, so it adds to the sound it came from

private:
    rumination::Whalesong block;
    double fed = 1.0, fedTo = 1.0;
};

class Grains final : public Sound
{
public:
    void prepare (double rate) override { block.prepare (rate, rumination::Random { 1 }.stream ("grains")); }
    void begin (const Told& t) noexcept override
    {
        block.set ({ .density = rounded (t.dial[3]), .time = rounded (t.dial[2]), .size = rounded (t.dial[0]), .shape = rounded (2.0 / 3.0), .pitch = rounded (t.dial[1]), .timeRandom = 0.0, .feedback = 0.0, .mix = 1.0, .frozen = t.way == 1 });
    }
    void run (const Frame* in, Frame* out, int, int samples) noexcept override
    {
        for (int i = 0; i < samples; ++i)
            out[i] = block.tick (in[i]);
    }
    [[nodiscard]] double gain() const noexcept override { return 1.2; }

private:
    rumination::Grains block;
};

class Echo final : public Sound
{
public:
    void prepare (double rate) override { block.prepare (rate); }
    void begin (const Told& t) noexcept override
    {
        static constexpr std::array lengths { 11, 10, 9, 8, 7, 6, 5, 4 };   // 1/16 to 1/2: their places in Division.h
        rumination::Echo::Settings s;
        s.feedback = asFloat (1.05 * t.dial[3]);
        s.pingPong = 0.0f;
        s.tone = asFloat (t.dial[1]);
        s.flutter = asFloat (t.dial[2]);
        if (t.way == 1)
        {
            s.every = lengths[index (std::min (7, static_cast<int> (8.0 * t.dial[0])))];
            s.bend = asFloat (t.pushed[0] * std::log2 (2.5 / 0.02));
        }
        else
            seconds = asFloat (times (0.02, 2.5, t.dial[0]));
        s.seconds = seconds;
        block.set (s);
        ticks = t.ticks;
    }
    void run (const Frame* in, Frame* out, int from, int samples) noexcept override
    {
        for (int i = 0; i < samples; ++i)
        {
            if ((from + i) % tick == 0)
                block.time ((*ticks)[index ((from + i) / tick)]);
            out[i] = block.tick (in[i]);
        }
    }

private:
    rumination::Echo block;
    const Ticks* ticks = nullptr;
    float seconds = 0.34f;
};

class Heat final : public Sound
{
public:
    void prepare (double rate) override
    {
        block.prepare (rate);
        crush.prepare (rate);
    }
    void begin (const Told& t) noexcept override
    {
        block.set ({ t.way, asFloat (t.dial[3]), asFloat (24.0 * t.dial[0] - 12.0), asFloat (24.0 * t.dial[1] - 12.0), 1.0f });
        const auto broken = t.dial[2];
        crush.set ({ asFloat (26000.0 * std::pow (0.07, broken)), asFloat (10.0 - 6.8 * broken), 0.0f, 1.0f, asFloat (std::min (1.0, broken * 25.0)) });
    }
    void run (const Frame* in, Frame* out, int, int samples) noexcept override
    {
        for (int i = 0; i < samples; ++i)
            out[i] = crush.tick (block.tick (in[i]));
    }

private:
    rumination::Heat block;
    rumination::Crush crush;
};

class Empty final : public Sound
{
public:
    void prepare (double) override {}
    void begin (const Told&) noexcept override {}
    void run (const Frame*, Frame* out, int, int samples) noexcept override { std::fill_n (out, samples, Frame {}); }
};

// ---- Movers. One step for each frame: -1 to 1, or 0 to 1 for one that rests at 0.

// Everything one mover moves is spread round its cycle: the first at 0, the next half way round, then the quarters, then the gaps.
inline constexpr std::array<double, 16> roundPlaces { 0.0, 0.5, 0.25, 0.75, 0.125, 0.625, 0.375, 0.875, 0.0625, 0.5625, 0.3125, 0.8125, 0.1875, 0.6875, 0.4375, 0.9375 };

class Mover
{
public:
    Mover() = default;
    Mover (const Mover&) = delete;
    Mover& operator= (const Mover&) = delete;
    virtual ~Mover() = default;
    virtual void prepare (double rate) = 0;
    virtual double run (const Told&) noexcept = 0;
    // Its value at another place in its round, 0 to 15, as run left it. One that has no cycle is the same all round.
    [[nodiscard]] virtual std::optional<double> at (std::size_t) const noexcept { return std::nullopt; }
    [[nodiscard]] virtual const Notes* notes() const noexcept { return nullptr; }
};

class Lfo final : public Mover
{
public:
    void prepare (double newRate) override { rate = newRate; }
    double run (const Told& t) noexcept override
    {
        static constexpr std::array lengths { 16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125, 0.0625, 0.03125 };   // 4 bars to 1/128, in quarter notes
        if (t.inTime)
            turns = (*t.ticks)[0].beat / lengths[index (std::min (11, static_cast<int> (12.0 * t.dial[0])))];
        else
            turns += times (0.01, 100.0, t.dial[0]) * frame / rate;
        way = t.way;
        skew = either (t.dial[1]);
        offset = either (t.dial[2]);
        amount = t.dial[3];
        return held (wave (0) * amount + offset);
    }
    std::optional<double> at (std::size_t place) const noexcept override { return held (wave (place) * amount + offset); }

private:
    double wave (std::size_t place) const noexcept
    {
        // Random steps together everywhere, or it would lose the time, each to a level of its own.
        const auto there = turns - (way == 3 ? 0.0 : roundPlaces[place]), whole = std::floor (there), p = there - whole, mid = 0.5 + 0.48 * skew;
        const auto lean = p < mid ? 0.5 * p / mid : 0.5 + 0.5 * (p - mid) / (1.0 - mid);
        if (way == 3)
        {
            auto x = (static_cast<std::uint32_t> (static_cast<std::int64_t> (whole)) + 77u + 1009u * static_cast<std::uint32_t> (place)) * 0x9e3779b1u;
            x = (x ^ (x >> 16)) * 0x85ebca6bu;
            x = (x ^ (x >> 13)) * 0xc2b2ae35u;
            return static_cast<double> (x ^ (x >> 16)) / 2147483648.0 - 1.0;
        }
        return way == 0 ? std::sin (2.0 * std::numbers::pi * lean) : way == 1 ? 1.0 - 2.0 * std::abs (2.0 * lean - 1.0) : lean < 0.5 ? 1.0 : -1.0;
    }
    double rate = 48000.0, turns = 0.0, skew = 0.0, offset = 0.0, amount = 0.0;
    int way = 0;
};

// Up, and back down. Cycle goes round by itself, Input is set off by what comes in, Other by the other mover.
class Envelope final : public Mover
{
public:
    void prepare (double newRate) override { rate = newRate; }
    double run (const Told& t) noexcept override
    {
        const auto by = t.way == 1 ? t.hears.input - 0.6 : t.other - (t.otherRests ? 0.3 : 0.0);
        if (t.pressed || (t.way == 0 && at <= 0.0))
            up = true;
        if (t.way > 0)
        {
            if (by < 0.0)
                armed = true;
            else if (by > 0.05 && armed)
            {
                armed = false;
                up = true;
            }
        }
        at += up ? frame / rate / times (0.001, 20.0, t.dial[0]) : -frame / rate / times (0.001, 20.0, t.dial[1]);
        if (at >= 1.0)
        {
            at = 1.0;
            up = false;
        }
        else
            at = std::max (0.0, at);
        const auto bend = 5.0 * either (t.dial[2]);
        return t.dial[3] * (std::abs (bend) < 0.01 ? at : std::expm1 (bend * at) / std::expm1 (bend));
    }

private:
    double rate = 48000.0, at = 0.0;
    bool up = false, armed = true;
};

class Drift final : public Mover
{
public:
    void prepare (double newRate) override
    {
        rate = newRate;
        flicker.start (rumination::Random { 7 }.stream ("wander"));
        // It starts close to a still point: let it swing out before anyone listens.
        for (int i = 0; i < 4000; ++i)
            swing (4.0, 28.0);
    }
    double run (const Told& t) noexcept override
    {
        swing (times (0.03, 3.0, t.dial[0]), std::min (48.0, 28.0 + 14.0 * t.dial[1]));
        flicker.set ({ 0.0, 1.0 });
        flicker.advance (frame / rate);
        amount = t.dial[3];
        shaken = t.dial[2] * flicker.now();
        return *at (0);
    }
    // Its two sides are its usual swing, and how high up its wings it is, which has nothing to do with which wing. (Lorenz's x and y go nearly together.)
    std::optional<double> at (std::size_t place) const noexcept override
    {
        const auto now = chaos.sources();
        const auto turn = 2.0 * std::numbers::pi * roundPlaces[place];
        return held (amount * (static_cast<double> (now[0]) * std::cos (turn) + static_cast<double> (now[2]) * std::sin (turn) + shaken));
    }
    // The one that is always there has a Speed and nothing else, and starts well away from one in a box, or at the same Speed they would be the same.
    void prepareAlone (double newRate)
    {
        prepare (newRate);
        for (int i = 0; i < 900; ++i)
            swing (3.7, 28.0);
        amount = 1.0;
    }
    double runAlone (double speed) noexcept
    {
        swing (times (0.03, 3.0, speed), 28.0);
        return *at (0);
    }

private:
    void swing (double speed, double rho) noexcept
    {
        for (int i = 0; i < frame; i += tick)
            chaos.advance (tick / rate, speed, rho);
    }
    double rate = 48000.0;
    rumination::Lorenz chaos;
    rumination::Wander flicker;
    double amount = 0.0, shaken = 0.0;
};

class Follower final : public Mover
{
public:
    void prepare (double newRate) override { rate = newRate; }
    double run (const Told& t) noexcept override
    {
        const auto to = t.way == 0 ? t.hears.input : t.way == 1 ? t.hears.source : t.hears.output;
        at = to > at ? std::min (to, at + frame / rate / times (0.001, 20.0, t.dial[0])) : std::max (to, at - frame / rate / times (0.001, 20.0, t.dial[1]));
        return held (at * t.dial[3] + either (t.dial[2]));
    }

private:
    double rate = 48000.0, at = 0.0;
};

// Its notes go to the source by themselves. What it moves things with is up while a note is on, and down for a moment between two.
class Melody final : public Mover
{
public:
    void prepare (double) override
    {
        player.prepare (rumination::Random { 1 }.stream ("melody"));
        player.play (true);
    }
    double run (const Told& t) noexcept override
    {
        static constexpr std::array scales { 2, 1, 3, 0 };   // Minor, Dorian, Phrygian, Mixolydian
        const Riff next { true, t.riff, t.way, static_cast<int> (std::floor (7.0 * t.dial[2] + 0.5)), t.scale >= 0 ? t.scale : scales[index (std::min (3, static_cast<int> (4.0 * t.dial[3])))], asFloat (t.dial[0]), asFloat (t.dial[1]) };
        if (! next.is (riff))
        {
            riff = next;
            player.set ({ .seed = riff.seed, .style = riff.way == 0 ? 1 : 0, .part = 0, .key = 0, .scale = riff.scale, .octave = 0, .busy = static_cast<double> (riff.busy), .change = static_cast<double> (riff.change), .repeat = true, .bars = 2, .rest = riff.rest });
        }
        played.count = 0;
        const auto was = on;
        auto struck = false;
        for (std::size_t k = 0; k < t.ticks->size(); ++k)
        {
            auto time = (*t.ticks)[k];
            time.following = time.following && ! time.own;   // it belongs to the song: with none, it is silent
            player.time (time);
            for (const auto& e : player.tick (tick))
            {
                const auto force = rounded (e.force);
                if (played.count < played.list.size())
                    played.list[played.count++] = { e.isOn, t.onFrames ? 0 : static_cast<int> (k) * tick + e.at, static_cast<double> (e.midi - 48), force };
                on = e.isOn ? std::max (0.5, force) : 0.0;
                struck = struck || e.isOn;
            }
        }
        return struck && was > 0.0 ? 0.0 : on;
    }
    [[nodiscard]] const Notes* notes() const noexcept override { return &played; }

private:
    struct Riff
    {
        bool isSet = false;
        std::uint32_t seed = 0;
        int way = 0, rest = 0, scale = 0;
        float busy = 0.0f, change = 0.0f;
        [[nodiscard]] bool is (const Riff& o) const noexcept
        {
            return isSet == o.isSet && seed == o.seed && way == o.way && rest == o.rest && scale == o.scale && std::abs (busy - o.busy) <= 0.0f && std::abs (change - o.change) <= 0.0f;
        }
    };
    rumination::Melody player;
    Riff riff;
    Notes played;
    double on = 0.0;
};

// In the order of PartTable.h.
inline std::unique_ptr<Sound> makeSource (int which)
{
    switch (which)
    {
        case 0: return std::make_unique<Complex>();
        case 1: return std::make_unique<Tones>();
        case 2: return std::make_unique<Voice>();
        default: return std::make_unique<Input>();
    }
}
inline std::unique_ptr<Sound> makeEffect (int which)
{
    switch (which)
    {
        case 0: return std::make_unique<Wash>();
        case 1: return std::make_unique<Spring>();
        case 2: return std::make_unique<Whalesong>();
        case 3: return std::make_unique<Grains>();
        case 4: return std::make_unique<Echo>();
        case 5: return std::make_unique<Heat>();
        default: return std::make_unique<Empty>();
    }
}
inline std::unique_ptr<Mover> makeMover (int which)
{
    switch (which)
    {
        case 0: return std::make_unique<Lfo>();
        case 1: return std::make_unique<Envelope>();
        case 2: return std::make_unique<Drift>();
        case 3: return std::make_unique<Follower>();
        default: return std::make_unique<Melody>();
    }
}
}
