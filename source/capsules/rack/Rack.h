#pragma once

#include "../../engine/HostTime.h"
#include "PartTable.h"
#include "Parts.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <semaphore>
#include <thread>
#include <utility>

// Rack's sound: what the page (sketch/rack.html, beside this) does in JavaScript, in C++. The parts are in Parts.h. tools/rack/check.mjs plays the page and
// this and compares them.
//
// Frames. The page works in blocks of 128 samples: movement and settings are worked out once for each, and a sound sent back round the matrix
// is exactly 128 samples old. So does this, whatever block the host uses, with nothing added to the delay: a frame can start in one of the
// host's blocks and end in another. When the song starts, stops or jumps, a new frame starts there, so the first note is never late.
//
// Swapping. Every box has one of each part it can hold on a shelf, made before the sound starts. A swap fades the old one out over 12 ms and takes the new
// one off the shelf, which costs the audio thread nothing. The old one is made again from new by a thread of its own, and is back on the shelf in a few milliseconds.
//
// Two things differ from the page on purpose. A note starts on its own sample, not at the start of its frame (notesOnFrames puts that back,
// for the check). And Melody plays only while the host does. What comes in is listened to a frame late, as a frame can start before all of it is here.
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
    std::array<int, boxes> part { 2, 0, 2, 4, 4, 1 };     // what is in each box, in the order of PartTable.h
    Dials<double> dial {}, amount {};     // 0 to 1, -1 to 1
    Dials<int> by {};                     // 0 for nothing, or a mover: 1 is box 5, 2 is box 6, 3 is the Drift that is always there
    Dials<int> at {};                     // its place in that mover's round, 0 to 15 (Parts.h, roundPlaces)
    double driftSpeed = 0.5;
    bool inKey = false;                   // if not, the next two aren't used
    int key = 0, scale = 2;               // C to B, and Scale.h's
    std::array<std::array<double, four>, four> send {};   // [row][column]
    std::array<std::array<double, four>, four> sendAmount {};   // -1 to 1: its small knob
    std::array<std::array<int, four>, four> sendBy {}, sendAt {};    // as by and at
    // Whether a mover has this send.
    [[nodiscard]] bool isMoved (std::size_t row, std::size_t col) const noexcept { return sendBy[row][col] > 0 && std::abs (sendAmount[row][col]) > 0.0; }
    std::array<int, four> source { 0, 1, 2, 3 };          // a box, for each column, or 6 for the Drift
    std::array<int, four> columnAt {};    // as at, for a column that a mover feeds
    std::array<int, four> target { 0, 1, 2, 3 };          // for each row: the output, the way in of box 2, 3 or 4, then every dial
    std::array<int, boxes> way {};        // the switches, 0 to 7
    std::array<bool, boxes> inTime {};    // the movers' other switch
    std::array<bool, boxes> held {};      // the red buttons
    std::array<std::uint32_t, boxes> riff { 247, 247, 247, 247, 247, 247 };
};

// What is in box q, and which of its sets of dials its switches give it.
inline const parts::PartSpec& specOf (std::size_t q, int part) noexcept
{
    const auto pick = [&] (const auto& list) -> const parts::PartSpec& { return list[static_cast<std::size_t> (std::clamp (part, 0, static_cast<int> (list.size()) - 1))]; };
    return q == 0 ? pick (parts::sources) : q < 4 ? pick (parts::effects) : pick (parts::movers);
}
inline int wayOf (const parts::PartSpec& spec, int way, bool inTime) noexcept { return spec.timed ? (inTime ? 1 : 0) : way % spec.switches; }
inline const std::array<parts::DialSpec, 4>& dialsOf (const parts::PartSpec& spec, int way, bool inTime) noexcept
{
    return spec.dial[static_cast<std::size_t> (std::min (spec.ways - 1, wayOf (spec, way, inTime)))];
}

class Rack
{
public:
    static constexpr int frame = parts::frame;
    static constexpr std::size_t movers = 3, places = 28;   // movers: box 5, box 6, and the Drift that is always there

    Rack() = default;
    Rack (const Rack&) = delete;
    Rack& operator= (const Rack&) = delete;
    ~Rack() { rest(); }

    // Not on the audio thread: it makes every part.
    void prepare (double newRate, bool notesOnFrames = false)
    {
        rest();
        rate = newRate;
        onFrames = notesOnFrames;
        each ([this] (auto& shelf) { shelf.make (rate); });
        always = std::make_unique<parts::Drift>();
        always->prepareAlone (rate);
        ticks = {};
        clock.prepare (rate);
        boxes = {};
        notes = {};
        nextNote = 0;
        gains.fill (0.0f);
        wanted.fill (0.0);
        isOpen.fill (false);
        follows.fill (0.002);
        sendNow.fill (0.0);
        waits.fill (0.0f);
        waitsTo.fill (0.0);
        gate.fill (1.0f);
        gateTo.fill (1.0);
        push.fill (0.0);
        place.fill (1.0);
        moved = { 0.0, 0.0, *always->at (0) };
        felt.fill (0.0);
        level.fill (0.0);
        entering.fill (0.0);
        hears = {};
        for (auto* e : { &earIn, &earSource, &earOut })
            e->prepare (rate);
        drone = {};
        master = 0.0;
        loud = 0.8;
        now = done = 0;
        loudestIn = loudestOut = 0.0f;
        wasPlaying = false;
        expected = 0.0;
        waiting = true;
        holds = std::exp (-1.0 / (0.45 * rate));
        lets = std::exp (-1.0 / (0.09 * rate));
        working = true;
        maker = std::thread ([this] { restock(); });
    }

    // What the host says about time at the first sample of the next process.
    void time (const engine::HostTime& given) noexcept { host = given; }

    // In place, stereo.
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
    // What each thing with a mover is given by it, -1 to 1, at its own place in the round: the 24 dials, the matrix's 16 knobs, its 4 columns.
    [[nodiscard]] const std::array<double, 44>& given() const noexcept { return felt; }
    // Where the matrix's knobs are, with what a mover has done to them: columns 1 to 4 of row 1, then row 2.
    [[nodiscard]] const std::array<double, 16>& sending() const noexcept { return sendNow; }
    [[nodiscard]] const std::array<double, 3>& waysIn() const noexcept { return entering; }
    // Whether every part is on its shelf or in its box. For tests, which play faster than the parts are made again.
    [[nodiscard]] bool isStocked() const noexcept
    {
        const auto all = [] (const auto& shelves) { return std::none_of (shelves.begin(), shelves.end(), [] (const auto& s) { return s.state.load (std::memory_order_acquire) == s.used; }); };
        return all (sourceShelf) && std::all_of (effectShelf.begin(), effectShelf.end(), all) && std::all_of (moverShelf.begin(), moverShelf.end(), all);
    }
    [[nodiscard]] double tempo() const noexcept { return ticks[0].bpm; }
    [[nodiscard]] bool playing() const noexcept { return host.playing; }

private:
    using Clock = rumination::Clock;
    static constexpr auto tick = parts::tick;
    static constexpr std::size_t kept = 1024;
    static constexpr double ownTempo = 117.0;   // where the host gives none
    static constexpr double ceilingFrom = 0.7;

    struct Box
    {
        int part = -1;                 // what is in it. None before the first frame
        bool isSame = false;           // that is what is asked for
        double fade = 0.0, awake = 10.0, offL = 0.0, offR = 0.0;
        float top = 0.0f;
        bool isAwake = true, wasHeld = false;
        parts::Told told;
        std::array<float, kept> left {}, right {};   // what it made, by sample: a sound that waits, or comes back round, is read from here
    };

    // One part for one box: ready, in the box, or used and waiting to be made again.
    template <typename Part>
    struct Shelf
    {
        enum { ready, inBox, used };
        void make (double newRate)
        {
            part.reset();
            part = maker();
            part->prepare (newRate);
            state.store (ready, std::memory_order_release);
        }
        std::unique_ptr<Part> (*makerOf) (int) = nullptr;
        int which = 0;
        std::unique_ptr<Part> maker() const { return makerOf (which); }
        std::unique_ptr<Part> part;
        std::atomic<int> state { used };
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

    static double unit (double x) noexcept { return parts::unit (x); }
    static double ceiling (double x) noexcept
    {
        const auto a = std::abs (x);
        return a <= ceilingFrom ? x : std::copysign (ceilingFrom + 0.28 * std::tanh ((a - ceilingFrom) / 0.28), x);
    }
    static double loudness (double v) noexcept { return 1.5 * v * v; }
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
            for (; nextNote < notes.count; ++nextNote)
                if (! notes.list[nextNote].isOn)
                    play (notes.list[nextNote]);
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

        // The matrix. Sound into a way in is a send. Movement into one opens and closes it. Anything into a dial pushes it.
        wanted.fill (0.0);
        isOpen.fill (false);
        follows.fill (0.002);
        push.fill (0.0);
        gateTo.fill (1.0);
        const auto rests = [&] (std::size_t k) { return k < 2 && specOf (4 + k, c.part[4 + k]).rests; };
        felt.fill (0.0);
        for (std::size_t col = 0; col < 4; ++col)
            if (const auto a = std::clamp (c.source[col], 0, 6); a > 3)
                felt[40 + col] = moverAt (index (a - 4), c.columnAt[col]);
        for (std::size_t row = 0; row < 4; ++row)
            for (std::size_t col = 0; col < 4; ++col)
            {
                // Its small knob: a mover opens or closes the send from where its knob is set. One that is moved counts as open all the time, even while it is
                // shut, or the paths kept in step with it would shift each time it came and went. And it keeps up with its mover: smoothed as for a hand, a
                // fast LFO is lost.
                const auto isMoved = c.isMoved (row, col);
                if (isMoved)
                    felt[24 + 4 * row + col] = moverAt (index (std::min (c.sendBy[row][col], 3) - 1), c.sendAt[row][col]);
                const auto k = sendNow[4 * row + col] = isMoved ? unit (c.send[row][col] + c.sendAmount[row][col] * felt[24 + 4 * row + col]) : c.send[row][col];
                const auto a = index (std::clamp (c.source[col], 0, 6)), b = index (std::clamp (c.target[row], 0, 27));
                if (b < 4 && a < 4 && (isMoved || k > 0.0))
                {
                    isOpen[4 * b + a] = true;
                    if (isMoved)
                        follows[4 * b + a] = 0.01;
                }
                if (k <= 0.0)
                    continue;
                if (b < 4 && a < 4)
                    wanted[4 * b + a] += loudness (k);
                else if (b < 4)
                    gateTo[b] *= 1.0 - k * (1.0 - (rests (a - 4) ? felt[40 + col] : 0.5 + 0.5 * felt[40 + col]));
                else
                    push[b] += k * (a < 4 ? level[a] : felt[40 + col]);
            }
        for (std::size_t q = 0; q < 6; ++q)
            for (std::size_t k = 0; k < 4; ++k)
                if (const auto who = std::clamp (c.by[q][k], 0, 3); who > 0 && std::abs (c.amount[q][k]) > 0.0)
                    push[4 + 4 * q + k] += c.amount[q][k] * (felt[4 * q + k] = moverAt (index (who - 1), c.at[q][k]));

        // When each box's sound gets there, and how long the others that meet it have to wait.
        std::array<double, 4> arrives {};
        for (const std::size_t b : { 1u, 2u, 3u, 0u })
        {
            const auto before = b == 0 ? std::size_t { 4 } : b;
            auto latest = 0.0;
            for (std::size_t a = 0; a < before; ++a)
                if (isOpen[4 * b + a])
                    latest = std::max (latest, arrives[a]);
            for (std::size_t a = 0; a < before; ++a)
                waitsTo[4 * b + a] = isOpen[4 * b + a] ? latest - arrives[a] : 0.0;
            if (b != 0)
                arrives[b] = latest + specOf (b, boxes[b].part < 0 ? c.part[b] : boxes[b].part).late;
        }

        // The movers, then the sounds. Both movers go by where they were a frame ago.
        const auto were = moved;
        for (const std::size_t q : { 4u, 5u })
        {
            swap (q, c.part[q], moverShelf[q - 4]);
            tell (q, c);
            auto& told = boxes[q].told;
            told.other = were[5 - q];
            told.otherRests = rests (5 - q);
            moved[q - 4] = moverShelf[q - 4][index (boxes[q].part)].part->run (told);
        }
        moved[2] = always->runAlone (c.driftSpeed);
        // The first Melody there is plays the source.
        const parts::Notes* playing = nullptr;
        for (const std::size_t q : { 5u, 4u })
            if (const auto* own = moverShelf[q - 4][index (boxes[q].part)].part->notes())
                playing = own;
        notes = playing != nullptr ? *playing : parts::Notes {};
        nextNote = 0;

        for (std::size_t q = 0; q < 4; ++q)
        {
            auto& box = boxes[q];
            if (q == 0)
                swap (q, c.part[q], sourceShelf);
            else
                swap (q, c.part[q], effectShelf[q - 1]);
            if (q == 0)
            {
                drone.isPlayed = playing != nullptr && specOf (0, box.part).pitched;
                box.told.up = drone.isPlayed ? drone.up : 0.0;
            }
            tell (q, c);
            auto used = box.told.pressed;
            for (std::size_t col = 0; col < 4; ++col)
                if (index (c.source[col]) == q)
                    for (std::size_t row = 0; row < 4; ++row)
                        used = used || c.send[row][col] > 0.0 || c.isMoved (row, col);
            // A part that nothing listens to sleeps after ten seconds, so an unplugged box costs nothing.
            box.awake = used ? 10.0 : std::max (0.0, box.awake - frame / rate);
            box.isAwake = box.awake > 0.0;
            box.top = 0.0f;
            if (box.isAwake)
                sound (q).begin (box.told);
            else
            {
                box.left.fill (0.0f);
                box.right.fill (0.0f);
                if (! box.isSame)
                    box.fade = 0.0;   // nobody hears it, so it needn't fade out first
            }
        }
        volumeTo = loudness (c.volume);
        loudestIn = loudestOut = 0.0f;
    }

    // A mover's value for what is at this place in its round, as the last frame left it.
    [[nodiscard]] double moverAt (std::size_t which, int where) const noexcept
    {
        const auto turn = index (std::clamp (where, 0, 15));
        if (turn == 0 || (which < 2 && boxes[4 + which].part < 0))
            return moved[which];
        const auto there = which < 2 ? moverShelf[which][index (boxes[4 + which].part)].part->at (turn) : always->at (turn);
        return there.value_or (moved[which]);
    }

    // What is in the box, if that has changed: once the old one has faded out, the new one comes off the shelf. If it was in this box a moment ago and isn't made
    // again yet, the box is silent till it is.
    template <typename Shelves>
    void swap (std::size_t q, int wants, Shelves& shelves) noexcept
    {
        auto& box = boxes[q];
        wants = std::clamp (wants, 0, static_cast<int> (shelves.size()) - 1);
        using Place = typename Shelves::value_type;
        if (box.part != wants && (box.fade <= 0.0 || box.part < 0) && shelves[index (wants)].state.load (std::memory_order_acquire) == Place::ready)
        {
            shelves[index (wants)].state.store (Place::inBox, std::memory_order_relaxed);
            if (box.part >= 0)
            {
                shelves[index (box.part)].state.store (Place::used, std::memory_order_release);
                toMake.release();
            }
            box.part = wants;
            box.fade = 0.0;
        }
        box.isSame = box.part == wants;
    }

    // The settings for a box's part. One that is on its way out keeps the last it had.
    void tell (std::size_t q, const Controls& c) noexcept
    {
        auto& box = boxes[q];
        auto& told = box.told;
        if (box.isSame)
        {
            const auto& spec = specOf (q, box.part);
            told.way = c.way[q] % spec.switches;
            told.inTime = c.inTime[q];
            const auto& dials = dialsOf (spec, c.way[q], c.inTime[q]);
            for (std::size_t k = 0; k < index (spec.dials); ++k)
            {
                told.pushed[k] = push[4 + 4 * q + k] * dials[k].reach;
                place[4 + 4 * q + k] = unit (c.dial[q][k] + told.pushed[k]);
                told.dial[k] = dials[k].steps ? unit (c.dial[q][k])
                               : dials[k].root && c.inKey ? unit (parts::rooted (c.dial[q][k], c.key) + told.pushed[k])   // moved from the key's note, so movement still bends it
                                                          : place[4 + 4 * q + k];
            }
        }
        told.pressed = c.held[q] && ! box.wasHeld;
        told.held = box.wasHeld = c.held[q];
        told.riff = c.riff[q];
        told.scale = c.inKey ? c.scale : -1;
        told.ticks = &ticks;
        told.hears = hears;
        told.onFrames = onFrames;
    }
    parts::Sound& sound (std::size_t q) noexcept { return q == 0 ? *sourceShelf[index (boxes[0].part)].part : *effectShelf[q - 1][index (boxes[q].part)].part; }

    // A note from Melody. A voice is struck. A drone changes pitch, and comes up and dies away.
    void play (const parts::Note& note) noexcept
    {
        if (drone.isPlayed)
        {
            drone.isHeld = note.isOn;
            if (note.isOn)
            {
                drone.up = note.up;
                drone.strike = 0.6 + 0.4 * note.force;
                sound (0).strike (note);
            }
        }
        else if (note.isOn)
            sound (0).strike (note);
        else
            sound (0).release();
    }

    // ---- The samples.
    void render (float* left, float* right, int samples) noexcept
    {
        std::array<Frame, static_cast<std::size_t> (frame)> in, made;
        for (int i = 0; i < samples; ++i)
        {
            loudestIn = std::max ({ loudestIn, std::abs (left[i]), std::abs (right[i]) });
            earIn.hear (left[i], right[i]);
            in[index (i)] = { left[i], right[i] };
        }
        for (std::size_t q = 0; q < 4; ++q)
        {
            auto& box = boxes[q];
            auto top = 0.0f;
            for (int i = 0; q > 0 && i < samples; ++i)
            {
                const auto open = static_cast<double> (gate[q] += static_cast<float> ((gateTo[q] - static_cast<double> (gate[q])) * 0.004));
                const auto [l, r] = sent (q, q, i);
                in[index (i)] = { static_cast<float> (ceiling (l * open)), static_cast<float> (ceiling (r * open)) };
                top = std::max ({ top, std::abs (in[index (i)].left), std::abs (in[index (i)].right) });
            }
            if (q > 0)
                entering[q - 1] = std::max (entering[q - 1] * std::pow (0.985, samples / static_cast<double> (frame)), meter (top, 48.0));
            if (! box.isAwake)
                continue;
            auto& part = sound (q);
            for (int from = 0; from < samples;)
            {
                // The source stops at each note, so it starts on its own sample.
                auto until = samples;
                if (q == 0)
                {
                    for (; nextNote < notes.count && notes.list[nextNote].at <= done + from; ++nextNote)
                        play (notes.list[nextNote]);
                    if (nextNote < notes.count)
                        until = std::min (samples, notes.list[nextNote].at - done);
                }
                part.run (in.data() + from, made.data() + from, done + from, until - from);
                keep (q, made.data(), from, until, part.gain());
                from = until;
            }
        }
        for (int i = 0; i < samples; ++i)
        {
            const auto open = static_cast<double> (gate[0] += static_cast<float> ((gateTo[0] - static_cast<double> (gate[0])) * 0.004));
            const auto [l, r] = sent (0, 4, i);
            earOut.hear (static_cast<float> (l * open), static_cast<float> (r * open));
            master += (1.0 - master) * 0.002;
            loud += (volumeTo - loud) * 0.002;
            left[i] = static_cast<float> (ceiling (l * open * loud) * master);
            right[i] = static_cast<float> (ceiling (r * open * loud) * master);
            loudestOut = std::max ({ loudestOut, std::abs (left[i]), std::abs (right[i]) });
        }
        now = (now + samples) % static_cast<int> (kept);
    }
    // What a part made, faded in or out, into its box's memory.
    void keep (std::size_t q, const Frame* made, int from, int until, double gain) noexcept
    {
        auto& box = boxes[q];
        const auto by = (box.isSame ? 1.0 : -1.0) / (0.012 * rate);
        for (int i = from; i < until; ++i)
        {
            box.fade = unit (box.fade + by);
            auto l = static_cast<double> (made[i].left), r = static_cast<double> (made[i].right);
            if (q == 0)
            {
                const auto note = drone.step (rate, holds, lets);
                l *= note;
                r *= note;
            }
            box.offL += (l - box.offL) * 0.0007;   // nothing stands still
            box.offR += (r - box.offR) * 0.0007;
            const auto a = static_cast<float> (ceiling (gain * box.fade * (l - box.offL)));
            const auto b = static_cast<float> (ceiling (gain * box.fade * (r - box.offR)));
            box.left[index (now + i) % kept] = a;
            box.right[index (now + i) % kept] = b;
            box.top = std::max ({ box.top, std::abs (a), std::abs (b) });
            if (q == 0)
                earSource.hear (a, b);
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
            const auto g = static_cast<double> (gains[at] += static_cast<float> ((wanted[at] - static_cast<double> (gains[at])) * follows[at]));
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
        hears.input = loudestIn > 1e-4f ? earIn.heard (frame) : hears.input * 0.98;
        if (boxes[0].isAwake)
            hears.source = earSource.heard (frame);
        hears.output = earOut.heard (frame);
        waiting = true;
    }

    // Complex and Tones sound all the time. Played by Melody, each note comes up quickly and dies away, sooner once it is let go. With no Melody they are drones again.
    struct Drone
    {
        double step (double perSecond, double holding, double letting) noexcept
        {
            if (! isPlayed)
                level += (1.0 - level) * 0.001;
            else if (strike > 0.0)
            {
                level += 1.0 / (0.004 * perSecond);
                if (level >= strike)
                {
                    level = strike;
                    strike = 0.0;
                }
            }
            else
                level *= isHeld ? holding : letting;
            return level;
        }
        double level = 1.0, up = 0.0, strike = 0.0;
        bool isPlayed = false, isHeld = false;
    };

    // ---- The shelves.
    template <typename Do>
    void each (Do&& apply)
    {
        const auto all = [&] (auto& shelves, auto* makerOf) {
            for (std::size_t i = 0; i < shelves.size(); ++i)
            {
                shelves[i].makerOf = makerOf;
                shelves[i].which = static_cast<int> (i);
                apply (shelves[i]);
            }
        };
        all (sourceShelf, &parts::makeSource);
        for (auto& shelves : effectShelf)
            all (shelves, &parts::makeEffect);
        for (auto& shelves : moverShelf)
            all (shelves, &parts::makeMover);
    }
    // The thread that makes used parts again.
    void restock()
    {
        for (;;)
        {
            toMake.acquire();
            if (! working)
                return;
            each ([this] (auto& shelf) {
                if (shelf.state.load (std::memory_order_acquire) == shelf.used)
                    shelf.make (rate);
            });
        }
    }
    void rest()
    {
        if (! maker.joinable())
            return;
        working = false;
        toMake.release();
        maker.join();
    }

    double rate = 48000.0;
    bool onFrames = false;
    engine::HostTime host;
    Clock clock;
    parts::Ticks ticks {};
    bool wasPlaying = false, waiting = true;   // waiting: the next sample starts a frame
    double expected = 0.0;
    int now = 0, done = 0;                     // where the boxes' memories have got to, and how much of the frame is done

    std::array<Shelf<parts::Sound>, parts::sources.size()> sourceShelf;
    std::array<std::array<Shelf<parts::Sound>, parts::effects.size()>, 3> effectShelf;
    std::array<std::array<Shelf<parts::Mover>, parts::movers.size()>, 2> moverShelf;
    std::counting_semaphore<> toMake { 0 };
    std::atomic<bool> working { false };
    std::thread maker;

    std::array<Box, 6> boxes {};
    parts::Notes notes;
    std::size_t nextNote = 0;
    Drone drone;
    std::array<float, 16> gains {}, waits {};
    std::array<bool, 16> isOpen {};
    std::array<double, 16> follows {}, sendNow {};   // follows: how quickly each send goes where it is wanted
    std::array<double, 16> wanted {}, waitsTo {};
    std::array<float, 4> gate {};
    std::array<double, 4> gateTo {};
    std::array<double, 28> push {}, place {};
    std::array<double, movers> moved {};
    std::array<double, 44> felt {};
    std::unique_ptr<parts::Drift> always;
    std::array<double, 5> level {};
    std::array<double, 3> entering {};
    Ear earIn, earSource, earOut;
    parts::Hears hears;
    double master = 0.0, loud = 0.8, volumeTo = 0.0, holds = 0.0, lets = 0.0;
    float loudestIn = 0.0f, loudestOut = 0.0f;
};
}
