#pragma once

#include "Parameters.h"
#include "Rack.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <optional>
#include <random>
#include <span>

// Rack: a small instrument to build and play. So far it is Gareth's start patch: a plucked voice played by a riff, into Wash, Whalesong and
// Echo, with an envelope, all wired through a 4 x 4 matrix and small knobs, in time with the host. The sound is Rack.h.
namespace capsule
{
// The editor's size: the page is drawn at this size.
inline constexpr int editorWidth = 1400;
inline constexpr int editorHeight = 820;

using Settings = Controls;

class Capsule
{
public:
    static constexpr double tailSeconds = 60.0;
    // The red buttons are held, not set.
    static constexpr std::array notSaved { param::strike.id, param::hold.id, param::dice.id, param::fire.id };

    template <typename Get>
    static Settings read (Get&& get) noexcept
    {
        const auto step = [&] (const auto& p) { return static_cast<int> (std::lround (get (p))); };
        Settings s;
        s.volume = static_cast<double> (get (param::volume));
        for (std::size_t q = 0; q < param::boxes; ++q)
        {
            for (std::size_t k = 0; k < param::dialsInBox; ++k)
            {
                const auto i = q * param::dialsInBox + k;
                s.dial[q][k] = static_cast<double> (get (param::dials[i]));
                s.amount[q][k] = static_cast<double> (get (param::amounts[i]));
                s.by[q][k] = step (param::movedBy[i]);
            }
            s.way[q] = step (param::switches[q]);
        }
        for (std::size_t row = 0; row < param::lines; ++row)
        {
            for (std::size_t col = 0; col < param::lines; ++col)
                s.send[row][col] = static_cast<double> (get (param::sends[row * param::lines + col]));
            s.source[row] = step (param::sources[row]);
            s.target[row] = step (param::targets[row]);
        }
        const auto on = [&] (const auto& p) { return get (p) >= 0.5f; };
        s.held = { on (param::strike), on (param::hold), false, false, on (param::dice), on (param::fire) };
        s.riff = static_cast<std::uint32_t> (std::max (0L, std::lround (get (param::riff))));
        return s;
    }

    void prepare (double sampleRate, const Settings& settings)
    {
        rack.prepare (sampleRate);
        thrower = rumination::hooks::Thrower { std::random_device {}() };
        diceHeld = settings.held[4];
        thrown.reset();
    }

    void setHostTime (const engine::HostTime& given) noexcept { rack.time (given); }

    void process (float* left, float* right, int samples, const Settings& settings) noexcept
    {
        rack.process (left, right, samples, settings);
        if (settings.held[4] && ! diceHeld)
            thrown = static_cast<float> (thrower.next());
        diceHeld = settings.held[4];
        show();
    }

    // Dice: another riff.
    template <typename Out>
    void takeMoves (Out&& out) noexcept
    {
        if (thrown)
            out (param::riff, *thrown);
        thrown.reset();
    }

    // What the page shows: how loud the four sounds and the output are, the two movers, and what goes into boxes 2 to 4; where each dial has been moved to; and
    // whether the host plays, and its tempo.
    template <typename Out>
    void live (Out&& send) const
    {
        list (send, "lamps", lamps);
        list (send, "places", places);
        list (send, "song", song);
    }

private:
    template <typename Value>
    static void put (std::atomic<float>& to, Value value) noexcept { to.store (static_cast<float> (value), std::memory_order_relaxed); }
    // In hundredths, so what hardly moves isn't sent to the page again.
    static double coarse (double x) noexcept { return std::round (100.0 * x) / 100.0; }

    template <typename Out, std::size_t n>
    static void list (Out&& send, const char* name, const std::array<std::atomic<float>, n>& from)
    {
        std::array<float, n> values {};
        std::transform (from.begin(), from.end(), values.begin(), [] (const auto& v) { return v.load (std::memory_order_relaxed); });
        send (name, std::span<const float> (values));
    }

    void show() noexcept
    {
        std::size_t at = 0;
        for (const auto v : rack.levels())
            put (lamps[at++], coarse (v));
        for (const auto v : rack.movement())
            put (lamps[at++], coarse (v));
        for (const auto v : rack.waysIn())
            put (lamps[at++], coarse (v));
        for (std::size_t i = 0; i < places.size(); ++i)
            put (places[i], coarse (rack.reached()[i + 4]));
        put (song[0], rack.playing());
        put (song[1], std::round (10.0 * rack.tempo()) / 10.0);
    }

    Rack rack;
    rumination::hooks::Thrower thrower { 1 };
    std::optional<float> thrown;
    bool diceHeld = false;
    std::array<std::atomic<float>, 10> lamps {};
    std::array<std::atomic<float>, 24> places {};
    std::array<std::atomic<float>, 2> song {};
};
}
