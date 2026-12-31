#pragma once

#include "../../engine/HostTime.h"
#include "../../library/rumination-lab/sound/Clock.h"
#include "../../library/rumination-lab/sound/Division.h"
#include "../../library/rumination-lab/sound/Echo.h"
#include "../../library/rumination-lab/sound/Frame.h"
#include "../../library/rumination-lab/sound/Glide.h"
#include "../../library/rumination-lab/sound/Melody.h"
#include "../../library/rumination-lab/sound/Random.h"
#include "../../library/rumination-lab/sound/SynthVoice.h"
#include "../../library/rumination-lab/sound/Wash.h"
#include "../../library/rumination-lab/sound/Whalesong.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>

// Rack's sound: what the page (sketch/rack.html, beside this) does in JavaScript, in C++, with the parts of Gareth's start patch: Voice, Wash, Whalesong,
// Echo, Melody and Envelope. tools/rack/check.mjs plays the page and this and compares them.
//
// Frames. The page works in blocks of 128 samples: movement and settings are worked out once for each, and a sound sent back round the matrix
// is exactly 128 samples old. So does this, whatever block the host uses, with nothing added to the delay: a frame can start in one of the
// host's blocks and end in another. When the song starts, stops or jumps, a new frame starts there, so the first note is never late.
//
// Two things differ from the page on purpose. A note starts on its own sample, not at the start of its frame (notesOnFrames puts that back,
// for the check). And Melody plays only while the host does.
//
// process never allocates, locks or throws.
namespace capsule
{
using rumination::Frame;

struct Controls
{
    static constexpr std::size_t boxes = 6, four = 4;
    template <typename T>
    using Dials = std::array<std::array<T, four>, boxes>;

    double volume = 0.8;
    Dials<double> dial {}, amount {};     // 0 to 1, -1 to 1
    Dials<int> by {};                     // 0 for nothing, or a mover: 1 is box 5, 2 is box 6
    std::array<std::array<double, four>, four> send {};   // [row][column]
    std::array<int, four> source { 0, 1, 2, 3 };          // a box, for each column
    std::array<int, four> target { 0, 1, 2, 3 };          // for each row: the output, the way in of box 2, 3 or 4, then every dial
    std::array<int, boxes> way {};        // the switches
    std::array<bool, boxes> held {};      // the red buttons
    std::uint32_t riff = 247;
};

class Rack
{
public:
    static constexpr int frame = 128;
    static constexpr std::size_t sounds = 4, movers = 2, places = 28;

    // Not on the audio thread: it asks for memory.
    void prepare (double newRate, bool notesOnFrames = false)
    {
        rate = newRate;
        onFrames = notesOnFrames;
        ticks = {};
        clock.prepare (rate);
        voice.prepare (rate, rumination::Random { 1 }.stream ("voice"));
        wash.prepare (rate, rumination::Random { 1 }.stream ("wash"));
        whalesong.prepare (rate);
        echo.prepare (rate);
        melody.prepare (rumination::Random { 1 }.stream ("melody"));
        melody.play (true);
        riffSet = {};
        boxes = {};
        gains.fill (0.0f);
        wanted.fill (0.0);
        waits.fill (0.0f);
        waitsTo.fill (0.0);
        gate.fill (1.0f);
        gateTo.fill (1.0);
        push.fill (0.0);
        place.fill (1.0);
        moved.fill (0.0);
        level.fill (0.0);
        entering.fill (0.0);
        hearsInput = 0.0;
        ear.prepare (rate);
        notes = {};
        voiceWay = -1;
        voiceLoud = 1.0;
        fed = 1.0;
        noteUp = envelopeAt = 0.0;
        envelopeUp = false;
        armed = true;
        master = 0.0;
        loud = 0.8;
        now = done = 0;
        loudestIn = loudestOut = 0.0f;
        wasPlaying = false;
        expected = 0.0;
        waiting = true;
    }

    // What the host says about time at the first sample of the next process.
    void time (const engine::HostTime& given) noexcept { host = given; }

    // In place, stereo. What comes in is only heard by Envelope, on Input.
    void process (float* left, float* right, int samples, const Controls& c) noexcept
    {
        follow (samples);
        for (int at = 0; at < samples;)
        {
            if (waiting)
                begin (c, at);
            const auto some = std::min (frame - done, samples - at);
            render (left + at, right + at, some);
            at += some;
            done += some;
            if (done == frame)
                finish();
        }
    }

    // For the page. 0 to 1: how loud each sound and the output are; the movers, 0 to 1; where movement has taken each dial.
    [[nodiscard]] const std::array<double, 5>& levels() const noexcept { return level; }
    [[nodiscard]] const std::array<double, movers>& movement() const noexcept { return moved; }
    [[nodiscard]] const std::array<double, places>& reached() const noexcept { return place; }
    [[nodiscard]] const std::array<double, 3>& waysIn() const noexcept { return entering; }
    [[nodiscard]] double tempo() const noexcept { return ticks[0].bpm; }
    [[nodiscard]] bool playing() const noexcept { return host.playing; }

private:
    using Clock = rumination::Clock;
    using SynthVoice = rumination::SynthVoice;
    static constexpr auto tick = rumination::tickSamples;
    static constexpr std::size_t kept = 1024;
    static constexpr double ownTempo = 117.0;   // where the host gives none
    static constexpr double ceilingFrom = 0.7;

    struct Box
    {
        double fade = 0.0, awake = 10.0, offL = 0.0, offR = 0.0;
        float top = 0.0f;
        bool isAwake = true, wasHeld = false, pressed = false;
        std::array<double, 4> value {}, pushed {};
        std::array<float, kept> left {}, right {};   // what it made, by sample: a sound that waits, or comes back round, is read from here
    };

    // How loud a sound is against its own loudest lately, over 18 dB, 0 to 1.
    struct Ear
    {
        void prepare (double newRate) noexcept { *this = {}; rate = newRate; }
        void hear (float l, float r) noexcept
        {
            const auto a = static_cast<double> (std::max (std::abs (l), std::abs (r)));
            at += (a - at) * (a > at ? 0.02 : 0.0007);
        }
        double heard (int n) noexcept
        {
            loudest = std::max ({ at, loudest * std::pow (10.0, -3.0 / 20.0 * n / rate), 0.0079 });
            return unit (1.0 + 20.0 * std::log10 ((at + 1e-9) / loudest) / 18.0);
        }
        double at = 0.0, loudest = 0.0079, rate = 48000.0;
    };

    static double unit (double x) noexcept { return std::clamp (x, 0.0, 1.0); }
    static double ceiling (double x) noexcept
    {
        const auto a = std::abs (x);
        return a <= ceilingFrom ? x : std::copysign (ceilingFrom + 0.28 * std::tanh ((a - ceilingFrom) / 0.28), x);
    }
    static double loudness (double v) noexcept { return 1.5 * v * v; }
    static double times (double low, double high, double x) noexcept { return low * std::pow (high / low, x); }
    static double midiOf (double hz) noexcept { return 69.0 + 12.0 * std::log2 (hz / 440.0); }
    static std::size_t index (int i) noexcept { return static_cast<std::size_t> (i); }

    // ---- The song.

    // A song that starts, stops or jumps ends the frame it is in.
    void follow (int samples) noexcept
    {
        const auto isPlaying = host.playing && host.beats && host.bpm;
        const auto beat = isPlaying ? *host.beats : 0.0;
        const auto perSample = isPlaying ? *host.bpm / 60.0 / rate : 0.0;
        const auto jumped = isPlaying && wasPlaying && std::abs (beat - expected) > Clock::jumpSeconds * *host.bpm / 60.0;
        if (! waiting && (isPlaying != wasPlaying || jumped))
        {
            // Notes still to come belonged to where the song was. One let go still is.
            for (; notes.next < notes.count; ++notes.next)
                if (! notes.list[notes.next].isOn)
                    voice.release();
            finish();
        }
        wasPlaying = isPlaying;
        expected = wrapped (beat + samples * perSample);
    }
    double wrapped (double beat) const noexcept
    {
        if (host.cycle && host.cycle->to - host.cycle->from > 0.01 && beat >= host.cycle->to - 1e-9 && host.beats && *host.beats < host.cycle->to)
            return host.cycle->from + std::fmod (beat - host.cycle->to, host.cycle->to - host.cycle->from);
        return beat;
    }

    // The song for this frame, `at` samples into the host's block. Its bars are given in pairs, so a two bar riff starts on the first of a pair.
    void count (int at) noexcept
    {
        auto told = host;
        told.barStart.reset();
        told.meter = engine::HostTime::Meter { 8, 4 };
        if (told.beats && told.bpm)
            told.beats = wrapped (*told.beats + at * *told.bpm / 60.0 / rate);
        clock.alone (ownTempo);
        clock.block (told, true);
        for (auto& t : ticks)
            t = clock.tick (tick);
        // A host that starts a hair past a bar line still means the bar's first note.
        auto& first = ticks[0];
        const auto past = first.beat - 4.0 * std::floor (first.beat / 4.0);
        if (first.started && ! first.own && past < 0.5 * Clock::jumpSeconds * first.bpm / 60.0)
            first.beat -= past;
    }

    // ---- A frame: what is worked out once, at its start.
    void begin (const Controls& c, int at) noexcept
    {
        waiting = false;
        done = 0;
        count (at);

        // The matrix. Sound into a way in is a send. Movement into one opens and closes it. Anything into a dial pushes it. Both movers rest at 0.
        wanted.fill (0.0);
        push.fill (0.0);
        gateTo.fill (1.0);
        for (std::size_t row = 0; row < 4; ++row)
            for (std::size_t col = 0; col < 4; ++col)
            {
                const auto k = c.send[row][col];
                const auto a = index (std::clamp (c.source[col], 0, 5)), b = index (std::clamp (c.target[row], 0, 27));
                if (k <= 0.0)
                    continue;
                if (b < 4 && a < 4)
                    wanted[4 * b + a] += loudness (k);
                else if (b < 4)
                    gateTo[b] *= 1.0 - k * (1.0 - moved[a - 4]);
                else
                    push[b] += k * (a < 4 ? level[a] : moved[a - 4]);
            }
        for (std::size_t q = 0; q < 6; ++q)
            for (std::size_t k = 0; k < 4; ++k)
                if (const auto who = std::clamp (c.by[q][k], 0, 2); who > 0)
                    push[4 + 4 * q + k] += c.amount[q][k] * moved[index (who - 1)];

        // When each box's sound gets there, and how long the others that meet it have to wait.
        std::array<double, 4> arrives {};
        for (const std::size_t b : { 1u, 2u, 3u, 0u })
        {
            const auto before = b == 0 ? std::size_t { 4 } : b;
            auto latest = 0.0;
            for (std::size_t a = 0; a < before; ++a)
                if (wanted[4 * b + a] > 0.0)
                    latest = std::max (latest, arrives[a]);
            for (std::size_t a = 0; a < before; ++a)
                waitsTo[4 * b + a] = wanted[4 * b + a] > 0.0 ? latest - arrives[a] : 0.0;
            if (b != 0)
                arrives[b] = latest + (b == 2 ? static_cast<double> (whalesongLate) : 0.0);
        }

        for (std::size_t q = 0; q < 6; ++q)
        {
            auto& box = boxes[q];
            for (std::size_t k = 0; k < 4; ++k)
            {
                box.pushed[k] = push[4 + 4 * q + k] * reachOf (q, k);
                box.value[k] = place[4 + 4 * q + k] = unit (c.dial[q][k] + box.pushed[k]);
            }
            box.pressed = c.held[q] && ! box.wasHeld;
            box.wasHeld = c.held[q];
        }

        const auto melodyNow = playMelody (c), envelopeNow = runEnvelope (c);
        for (std::size_t q = 0; q < 4; ++q)
        {
            auto& box = boxes[q];
            auto used = box.pressed;
            for (std::size_t col = 0; col < 4; ++col)
                if (index (c.source[col]) == q)
                    for (std::size_t row = 0; row < 4; ++row)
                        used = used || c.send[row][col] > 0.0;
            // A part that nothing listens to sleeps after ten seconds, so an unplugged box costs nothing.
            box.awake = used ? 10.0 : std::max (0.0, box.awake - frame / rate);
            box.isAwake = box.awake > 0.0;
            box.top = 0.0f;
            if (! box.isAwake)
            {
                box.left.fill (0.0f);
                box.right.fill (0.0f);
            }
        }
        if (boxes[0].isAwake)
            setVoice (c);
        if (boxes[1].isAwake)
            setWash (c);
        if (boxes[2].isAwake)
            setWhalesong (c);
        if (boxes[3].isAwake)
            setEcho (c);
        moved = { melodyNow, envelopeNow };
        volumeTo = loudness (c.volume);
        loudestIn = loudestOut = 0.0f;
    }

    // How far movement pushes a dial at full.
    static double reachOf (std::size_t q, std::size_t k) noexcept
    {
        return k != 0 ? 0.5 : q == 0 ? 0.122 : q == 2 ? 0.3 : q == 3 ? 0.144 : 0.5;
    }

    // Box 5. Its notes go to box 1 by themselves. What it moves things with is up while a note is on, and down for a moment between two.
    double playMelody (const Controls& c) noexcept
    {
        const auto& v = boxes[4].value;
        static constexpr std::array scales { 2, 1, 3, 0 };   // Minor, Dorian, Phrygian, Mixolydian
        const RiffSet next { true, c.riff, c.way[4] % 2, static_cast<int> (std::floor (7.0 * v[2] + 0.5)), scales[index (std::min (3, static_cast<int> (4.0 * v[3])))], static_cast<float> (v[0]), static_cast<float> (v[1]) };
        if (! (next == riffSet))
        {
            riffSet = next;
            melody.set ({ .seed = next.seed, .style = next.way == 0 ? 1 : 0, .part = 0, .key = 0, .scale = next.scale, .octave = 0, .busy = next.busy, .change = next.change, .repeat = true, .bars = 2, .rest = next.rest });
        }
        notes.count = notes.next = 0;
        const auto was = noteUp;
        auto struck = false;
        for (std::size_t t = 0; t < ticks.size(); ++t)
        {
            auto time = ticks[t];
            time.following = time.following && ! time.own;   // it belongs to the song: with none, it is silent
            melody.time (time);
            for (const auto& e : melody.tick (tick))
            {
                if (notes.count < notes.list.size())
                    notes.list[notes.count++] = { e.isOn, onFrames ? 0 : static_cast<int> (t) * tick + e.at, static_cast<double> (e.midi - 48), static_cast<double> (static_cast<float> (e.force)) };
                noteUp = e.isOn ? std::max (0.5, static_cast<double> (static_cast<float> (e.force))) : 0.0;
                struck = struck || e.isOn;
            }
        }
        return struck && was > 0.0 ? 0.0 : noteUp;
    }

    // Box 6. Up, and back down. Cycle goes round by itself, Input is set off by what comes in, Other by the other mover.
    double runEnvelope (const Controls& c) noexcept
    {
        const auto& v = boxes[5].value;
        const auto way = c.way[5] % 3;
        const auto by = way == 1 ? hearsInput - 0.6 : moved[0] - 0.3;
        if (boxes[5].pressed || (way == 0 && envelopeAt <= 0.0))
            envelopeUp = true;
        if (way > 0)
        {
            if (by < 0.0)
                armed = true;
            else if (by > 0.05 && armed)
            {
                armed = false;
                envelopeUp = true;
            }
        }
        envelopeAt += envelopeUp ? frame / rate / times (0.001, 20.0, v[0]) : -frame / rate / times (0.001, 20.0, v[1]);
        if (envelopeAt >= 1.0)
        {
            envelopeAt = 1.0;
            envelopeUp = false;
        }
        else
            envelopeAt = std::max (0.0, envelopeAt);
        const auto bend = 5.0 * (2.0 * v[2] - 1.0);
        return v[3] * (std::abs (bend) < 0.01 ? envelopeAt : std::expm1 (bend * envelopeAt) / std::expm1 (bend));
    }

    // Box 1, Voice: eight of the engine's 24 models, those whose notes die away as Decay says.
    struct Kind
    {
        SynthVoice::Model model;
        double gain;
    };
    static constexpr std::array<Kind, 8> kinds { { { SynthVoice::Model::twoWaves, 1.0 }, { SynthVoice::Model::filtered, 1.7 }, { SynthVoice::Model::folder, 1.25 }, { SynthVoice::Model::fm, 1.15 },
        { SynthVoice::Model::pluckedString, 4.0 }, { SynthVoice::Model::wavetable, 1.3 }, { SynthVoice::Model::harmonics, 0.95 }, { SynthVoice::Model::chords, 1.5 } } };
    void setVoice (const Controls& c) noexcept
    {
        const auto& v = boxes[0].value;
        const auto a = v[1], b = v[2], decay = v[3];
        const auto way = std::clamp (c.way[0], 0, 7);
        if (way != voiceWay)
        {
            voiceLoud = voiceWay < 0 ? 1.0 : 0.0;   // another model is a cut: come up from nothing
            voiceWay = way;
        }
        std::array<double, 3> knobs {};   // harmonics, timbre, morph
        switch (way)
        {
            case 0: knobs = { 2.0 * a - 1.0, 0.5, b }; break;   // as the page has it: the left half of Detune is all one setting
            case 1: knobs = { b, a, 0.5 }; break;
            case 2: knobs = { b, a, 0.5 }; break;
            case 3: knobs = { a, b, 0.5 }; break;
            case 4: knobs = { a, b, 0.75 * decay }; break;
            case 5: knobs = { a, b, 0.5 }; break;
            case 6: knobs = { 0.0, a, b }; break;
            default: knobs = { a, 0.3, b }; break;
        }
        voiceHz = times (32.0, 880.0, v[0]);
        const auto as = [] (double x) { return static_cast<double> (static_cast<float> (x)); };   // the page hands its settings over as floats
        voice.set ({ .model = kinds[index (way)].model, .frequency = as (midiOf (voiceHz)), .harmonics = as (knobs[0]), .timbre = as (knobs[1]), .morph = as (knobs[2]), .decay = as (decay), .colour = 0.0 });
        if (boxes[0].pressed)
            voice.strike (voiceHz, 1.0);
    }
    Frame playVoice (int at) noexcept
    {
        for (; notes.next < notes.count && notes.list[notes.next].at <= at; ++notes.next)
        {
            const auto& e = notes.list[notes.next];
            if (e.isOn)
                voice.strike (voiceHz * std::pow (2.0, e.up / 12.0), e.force);
            else
                voice.release();
        }
        voiceLoud = std::min (1.0, voiceLoud + 0.004);
        const auto out = static_cast<float> (kinds[index (voiceWay)].gain * voiceLoud * static_cast<double> (voice.tick().left));
        return { out, out };
    }

    // Box 2, Wash: Size, Dense, Tone, Regen, and Hold.
    void setWash (const Controls& c) noexcept
    {
        const auto& v = boxes[1].value;
        const auto as = [] (double x) { return static_cast<double> (static_cast<float> (x)); };
        wash.set ({ .size = as (v[0]), .dense = as (v[1]), .regen = as (v[3]), .tone = as (2.0 * v[2] - 1.0), .index = 0.0, .speed = 0.5, .mix = 1.0, .style = c.way[1] % 3, .change = rumination::Wash::glide, .hold = c.held[1] });
    }

    // Box 3, Whalesong: Cutoff, Resonance, Drive, Shape. Shape goes from low to band to high to notch.
    static constexpr int whalesongLate = 48;
    void setWhalesong (const Controls& c) noexcept
    {
        const auto& v = boxes[2].value;
        fedTo = std::pow (4.0, v[2]);
        const auto part = [&] (int k) { return static_cast<float> (std::max (0.0, 1.0 - std::abs (3.0 * v[3] - k))); };
        whalesong.set ({ 0.75f, static_cast<float> (times (20.0, 20000.0, v[0])), static_cast<float> (v[1]), c.way[2] % 2 == 1, part (0), part (1), part (2), part (3) });
    }

    // Box 4, Echo: Time, Tone, Flutter, Feedback. In time, Time is a note length, and movement bends it off the beat.
    void setEcho (const Controls& c) noexcept
    {
        const auto& v = boxes[3].value;
        static constexpr std::array lengths { 11, 10, 9, 8, 7, 6, 5, 4 };   // 1/16 to 1/2, their places in Division.h
        rumination::Echo::Settings s;
        s.feedback = static_cast<float> (1.05 * v[3]);
        s.pingPong = 0.0f;
        s.tone = static_cast<float> (v[1]);
        s.flutter = static_cast<float> (v[2]);
        if (c.way[3] % 2 == 1)
        {
            s.seconds = echoSeconds;
            s.every = lengths[index (std::min (7, static_cast<int> (8.0 * unit (c.dial[3][0]))))];
            s.bend = static_cast<float> (boxes[3].pushed[0] * std::log2 (2.5 / 0.02));
        }
        else
            s.seconds = echoSeconds = static_cast<float> (times (0.02, 2.5, v[0]));
        echo.set (s);
    }

    // ---- The samples.
    void render (float* left, float* right, int samples) noexcept
    {
        for (int i = 0; i < samples; ++i)
        {
            loudestIn = std::max ({ loudestIn, std::abs (left[i]), std::abs (right[i]) });
            ear.hear (left[i], right[i]);
        }
        const auto by = 1.0 / (0.012 * rate);
        for (std::size_t q = 0; q < 4; ++q)
        {
            auto& box = boxes[q];
            const auto gain = q == 1 ? 1.3 : q == 2 ? -1.0 : 1.0;   // Whalesong's circuit turns the sound upside down: turned back, so it adds to the sound it came from
            auto in = 0.0f;
            for (int i = 0; i < samples; ++i)
            {
                Frame x;
                if (q > 0)
                {
                    const auto open = static_cast<double> (gate[q] += static_cast<float> ((gateTo[q] - static_cast<double> (gate[q])) * 0.004));
                    const auto [l, r] = sent (q, q, i);
                    x = { static_cast<float> (ceiling (l * open)), static_cast<float> (ceiling (r * open)) };
                    in = std::max ({ in, std::abs (x.left), std::abs (x.right) });
                }
                if (! box.isAwake)
                    continue;
                const auto made = play (q, x, done + i);
                box.fade = unit (box.fade + by);
                box.offL += (static_cast<double> (made.left) - box.offL) * 0.0007;   // nothing stands still
                box.offR += (static_cast<double> (made.right) - box.offR) * 0.0007;
                const auto a = static_cast<float> (ceiling (gain * box.fade * (static_cast<double> (made.left) - box.offL)));
                const auto b = static_cast<float> (ceiling (gain * box.fade * (static_cast<double> (made.right) - box.offR)));
                box.left[index (now + i) % kept] = a;
                box.right[index (now + i) % kept] = b;
                box.top = std::max ({ box.top, std::abs (a), std::abs (b) });
            }
            if (q > 0)
                entering[q - 1] = std::max (entering[q - 1] * std::pow (0.985, samples / static_cast<double> (frame)), meter (in, 48.0));
        }
        for (int i = 0; i < samples; ++i)
        {
            const auto open = static_cast<double> (gate[0] += static_cast<float> ((gateTo[0] - static_cast<double> (gate[0])) * 0.004));
            const auto [l, r] = sent (0, 4, i);
            master += (1.0 - master) * 0.002;
            loud += (volumeTo - loud) * 0.002;
            left[i] = static_cast<float> (ceiling (l * open * loud) * master);
            right[i] = static_cast<float> (ceiling (r * open * loud) * master);
            loudestOut = std::max ({ loudestOut, std::abs (left[i]), std::abs (right[i]) });
        }
        now = (now + samples) % static_cast<int> (kept);
    }
    Frame play (std::size_t q, Frame x, int at) noexcept
    {
        switch (q)
        {
            case 0: return playVoice (at);
            case 1: return wash.tick (x);
            case 2:
                fed += (fedTo - fed) * 0.002;
                return whalesong.tick ({ static_cast<float> (fed * static_cast<double> (x.left)), static_cast<float> (fed * static_cast<double> (x.right)) });
            default:
                if (at % tick == 0)
                    echo.time (ticks[index (at / tick)]);
                return echo.tick (x);
        }
    }

    // Everything sent to one place (b, whose sounds from boxes before `before` are this frame's), at sample i. A path that got here early waits for
    // the latest, or a sound mixed with its own filtered copy would cancel at some pitches. A sound coming back is a frame old, and waits for nothing.
    std::pair<double, double> sent (std::size_t b, std::size_t before, int i) noexcept
    {
        auto l = 0.0, r = 0.0;
        for (std::size_t a = 0; a < 4; ++a)
        {
            const auto at = 4 * b + a;
            const auto& box = boxes[a];
            const auto g = static_cast<double> (gains[at] += static_cast<float> ((wanted[at] - static_cast<double> (gains[at])) * 0.002));
            waits[at] += static_cast<float> ((waitsTo[at] - static_cast<double> (waits[at])) * 0.001);
            if (g < 1e-6)
                continue;
            const auto d = a >= before ? static_cast<double> (frame) : static_cast<double> (waits[at]);
            if (a >= before || d < 0.01)
            {
                const auto from = index (now + i + static_cast<int> (kept) - (a >= before ? frame : 0)) % kept;
                l += g * static_cast<double> (box.left[from]);
                r += g * static_cast<double> (box.right[from]);
                continue;
            }
            const auto from = now + i - d + static_cast<double> (kept);
            const auto k = static_cast<std::size_t> (from);
            const auto f = from - static_cast<double> (k);
            const auto read = [&] (const auto& line) { return static_cast<double> (line[k % kept]) * (1.0 - f) + static_cast<double> (line[(k + 1) % kept]) * f; };
            l += g * read (box.left);
            r += g * read (box.right);
        }
        return { l, r };
    }

    static double meter (float top, double range) noexcept { return unit (1.0 + 20.0 * std::log10 (static_cast<double> (top) + 1e-6) / range); }
    void finish() noexcept
    {
        for (std::size_t q = 0; q < 4; ++q)
            level[q] = boxes[q].isAwake ? std::max (meter (boxes[q].top, 42.0), level[q] - 0.01) : 0.0;
        level[4] = std::max (meter (loudestOut, 42.0), level[4] - 0.01);
        hearsInput = loudestIn > 1e-4f ? ear.heard (frame) : hearsInput * 0.98;
        waiting = true;
    }

    struct Note
    {
        bool isOn = false;
        int at = 0;
        double up = 0.0, force = 0.0;
    };
    struct Notes
    {
        std::array<Note, 32> list {};
        std::size_t count = 0, next = 0;
    };
    struct RiffSet
    {
        bool isSet = false;
        std::uint32_t seed = 0;
        int way = 0, rest = 0, scale = 0;
        float busy = 0.0f, change = 0.0f;
        bool operator== (const RiffSet& o) const noexcept
        {
            return isSet == o.isSet && seed == o.seed && way == o.way && rest == o.rest && scale == o.scale && std::abs (busy - o.busy) <= 0.0f && std::abs (change - o.change) <= 0.0f;
        }
    };

    double rate = 48000.0;
    bool onFrames = false;
    engine::HostTime host;
    Clock clock;
    std::array<Clock::Now, frame / tick> ticks {};
    bool wasPlaying = false, waiting = true;   // waiting: the next sample starts a frame
    double expected = 0.0;
    int now = 0, done = 0;                     // where the boxes' memories have got to, and how much of the frame is done

    SynthVoice voice;
    rumination::Wash wash;
    rumination::Whalesong whalesong;
    rumination::Echo echo;
    rumination::Melody melody;
    RiffSet riffSet;
    Notes notes;
    std::array<Box, 6> boxes {};

    std::array<float, 16> gains {}, waits {};
    std::array<double, 16> wanted {}, waitsTo {};
    std::array<float, 4> gate {};
    std::array<double, 4> gateTo {};
    std::array<double, 28> push {}, place {};
    std::array<double, 2> moved {};
    std::array<double, 5> level {};
    std::array<double, 3> entering {};
    Ear ear;
    double hearsInput = 0.0, voiceHz = 164.81, voiceLoud = 1.0, fed = 1.0, fedTo = 1.0, noteUp = 0.0, envelopeAt = 0.0, master = 0.0, loud = 0.8, volumeTo = 0.0;
    int voiceWay = -1;
    float echoSeconds = 0.34f, loudestIn = 0.0f, loudestOut = 0.0f;
    bool envelopeUp = false, armed = true;
};
}
