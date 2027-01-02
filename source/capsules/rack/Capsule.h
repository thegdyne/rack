#pragma once

#include "Changes.h"
#include "Parameters.h"
#include "Rack.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <random>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

// Rack: a small instrument to build and play. One source, three effects and two movers, each picked from several, and a Drift that is always there, wired through a 4 x 4 matrix and small
// knobs, in time with the host. The sound is Rack.h. It opens on Gareth's start patch.
namespace capsule
{
// The editor's size. The page is 2540 by 1369, and is shown at 0.6 of that, or as big as the window is made.
inline constexpr int editorWidth = 1524;
inline constexpr int editorHeight = 822;

using Settings = Controls;

class Capsule
{
public:
    static constexpr double tailSeconds = 60.0;
    static constexpr const char* keeps = "racks.json";   // the four racks and his init, as the page writes them
    // The red buttons are held, not set.
    static constexpr std::array notSaved { param::buttons[0].id, param::buttons[1].id, param::buttons[2].id, param::buttons[3].id, param::buttons[4].id, param::buttons[5].id };

    template <typename Get>
    static Settings read (Get&& get) noexcept
    {
        const auto step = [&] (const auto& p) { return static_cast<int> (std::lround (get (p))); };
        Settings s;
        s.volume = static_cast<double> (get (param::volume));
        s.driftSpeed = static_cast<double> (get (param::driftSpeed));
        s.inKey = step (param::inKey) == 1;
        s.key = step (param::key);
        s.scale = step (param::scale);
        for (std::size_t q = 0; q < param::boxes; ++q)
        {
            for (std::size_t k = 0; k < param::dialsInBox; ++k)
            {
                const auto i = q * param::dialsInBox + k;
                s.dial[q][k] = static_cast<double> (get (param::dials[i]));
                s.amount[q][k] = static_cast<double> (get (param::amounts[i]));
                s.by[q][k] = step (param::movedBy[i]);
                s.at[q][k] = step (param::placesOfDials[i]);
            }
            s.part[q] = step (param::parts[q]);
            s.way[q] = step (param::switches[q]);
            s.held[q] = get (param::buttons[q]) >= 0.5f;
        }
        for (std::size_t row = 0; row < param::lines; ++row)
        {
            for (std::size_t col = 0; col < param::lines; ++col)
            {
                const auto i = row * param::lines + col;
                s.send[row][col] = static_cast<double> (get (param::sends[i]));
                s.sendAmount[row][col] = static_cast<double> (get (param::sendAmounts[i]));
                s.sendBy[row][col] = step (param::sendMovedBy[i]);
                s.sendAt[row][col] = step (param::placesOfSends[i]);
            }
            s.source[row] = step (param::sources[row]);
            s.columnAt[row] = step (param::placesOfColumns[row]);
            s.target[row] = step (param::targets[row]);
        }
        for (std::size_t m = 0; m < param::riffs.size(); ++m)
        {
            s.inTime[4 + m] = step (param::timings[m]) == 1;
            s.riff[4 + m] = static_cast<std::uint32_t> (std::max (0L, std::lround (get (param::riffs[m]))));
        }
        return s;
    }

    void prepare (double sampleRate, const Settings& settings)
    {
        rack.prepare (sampleRate);
        changes.start (settings);
        thrower = rumination::hooks::Thrower { std::random_device {}() };
        wasHeld = settings.held;
        asked = given = settings;
    }

    void setHostTime (const engine::HostTime& at) noexcept { rack.time (at); }

    void process (float* left, float* right, int samples, const Settings& settings) noexcept
    {
        asked = settings;
        given = changes.settle (settings);
        // Dice: another riff.
        for (const std::size_t q : { 4u, 5u })
            if (given.held[q] && ! wasHeld[q] && specOf (q, given.part[q]).plays)
                given.riff[q] = thrower.next();
        wasHeld = given.held;
        rack.process (left, right, samples, given);
        show();
    }

    // The controls that had to move with another.
    template <typename Out>
    void takeMoves (Out&& out) noexcept
    {
        const auto number = [&] (const auto& p, double is, double was) {
            if (is < was || was < is)
                out (p, static_cast<float> (is));
        };
        const auto step = [&] (const auto& p, int is, int was) {
            if (is != was)
                out (p, static_cast<float> (is));
        };
        for (std::size_t q = 0; q < param::boxes; ++q)
        {
            for (std::size_t k = 0; k < param::dialsInBox; ++k)
            {
                const auto i = q * param::dialsInBox + k;
                number (param::dials[i], given.dial[q][k], asked.dial[q][k]);
                number (param::amounts[i], given.amount[q][k], asked.amount[q][k]);
                step (param::movedBy[i], given.by[q][k], asked.by[q][k]);
                step (param::placesOfDials[i], given.at[q][k], asked.at[q][k]);
            }
            step (param::switches[q], given.way[q], asked.way[q]);
        }
        for (std::size_t row = 0; row < param::lines; ++row)
        {
            for (std::size_t col = 0; col < param::lines; ++col)
            {
                const auto i = row * param::lines + col;
                number (param::sends[i], given.send[row][col], asked.send[row][col]);
                number (param::sendAmounts[i], given.sendAmount[row][col], asked.sendAmount[row][col]);
                step (param::sendMovedBy[i], given.sendBy[row][col], asked.sendBy[row][col]);
                step (param::placesOfSends[i], given.sendAt[row][col], asked.sendAt[row][col]);
            }
            step (param::targets[row], given.target[row], asked.target[row]);
            step (param::placesOfColumns[row], given.columnAt[row], asked.columnAt[row]);
        }
        for (std::size_t m = 0; m < param::riffs.size(); ++m)
        {
            step (param::timings[m], given.inTime[4 + m] ? 1 : 0, asked.inTime[4 + m] ? 1 : 0);
            number (param::riffs[m], given.riff[4 + m], asked.riff[4 + m]);
        }
        asked = given;
    }

    // A project from before 31 Dec 2026, 21:00, whose matrix had no small knobs. An LFO's Rate went up to 20 Hz then, or stepped through 8 note lengths, and
    // goes to 100 Hz and through 12 now: it is given the place on the dial with the speed it had, as the page does for its racks. saved (id) is a value it
    // holds, if it does.
    template <typename Saved, typename Put>
    static void bringUpToDate (Saved&& saved, Put&& put)
    {
        if (saved (param::sendAmounts[0].id))
            return;
        for (std::size_t m = 0; m < param::timings.size(); ++m)
        {
            const auto& rate = param::dials[(4 + m) * param::dialsInBox];
            const auto part = saved (param::parts[4 + m].id), inTime = saved (param::timings[m].id), was = saved (rate.id);
            if (! part || ! was || std::lround (*part) != 0)
                continue;
            put (rate.id, inTime && *inTime >= 0.5f ? (std::min (7.0f, std::floor (8.0f * *was)) + 0.5f) / 12.0f
                                                    : *was * static_cast<float> (std::log (20.0 / 0.01) / std::log (100.0 / 0.01)));
        }
    }

    // Nothing of its own is saved: this is how it hears that a project has opened, and brought every setting with it.
    void saveData (std::vector<std::uint8_t>&) const {}
    void loadData (std::span<const std::uint8_t>) noexcept { changes.loaded(); }
    // The page is loading a rack: every setting comes with it.
    void tell (std::string_view name, double value) noexcept
    {
        if (name == "loading")
            changes.loading (value > 0.5);
    }

    // What the page shows: how loud the four sounds and the output are, the three movers (-1 to 1), and what goes into boxes 2 to 4; where each dial has been moved to, and
    // each of the matrix's knobs; what each thing with a mover is given by it, at its own place in the round; and
    // whether the host plays, and its tempo.
    template <typename Out>
    void live (Out&& send) const
    {
        list (send, "lamps", lamps);
        list (send, "places", places);
        list (send, "sends", sends);
        list (send, "felt", felt);
        list (send, "song", song);
    }

private:
    template <typename Value>
    static void put (std::atomic<float>& to, Value value) noexcept { to.store (static_cast<float> (value), std::memory_order_relaxed); }
    // In fiftieths, so what hardly moves isn't sent to the page again.
    static double coarse (double x) noexcept { return std::round (50.0 * x) / 50.0; }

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
        for (std::size_t i = 0; i < sends.size(); ++i)
            put (sends[i], coarse (rack.sending()[i]));
        for (std::size_t i = 0; i < felt.size(); ++i)
            put (felt[i], coarse (rack.given()[i]));
        put (song[0], rack.playing());
        put (song[1], std::round (10.0 * rack.tempo()) / 10.0);
    }

    Rack rack;
    Changes changes;
    Settings asked, given;
    rumination::hooks::Thrower thrower { 1 };
    std::array<bool, param::boxes> wasHeld {};
    std::array<std::atomic<float>, 11> lamps {};
    std::array<std::atomic<float>, 24> places {};
    std::array<std::atomic<float>, 16> sends {};
    std::array<std::atomic<float>, 44> felt {};
    std::array<std::atomic<float>, 2> song {};
};
}
