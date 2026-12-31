#pragma once

#include "Rack.h"
#include <array>
#include <atomic>
#include <optional>

// What else has to move when a part or a switch does, as on the page. Here and not on the panel, so it is the same from the mouse, a controller or the host.
//
//   Another part in a box starts with its own settings, or those it had when it was last in that box. A matrix row on one of the old part's dials is unplugged.
//   A switch that makes a dial something else (Echo's Time in seconds, or as a note length) gives it a setting of its own for each.
//
// A project that opens brings its own settings, so nothing moves then: tell it with loaded(), or with loading() while a rack's settings arrive.
namespace capsule
{
class Changes
{
public:
    void start (const Controls& c) noexcept
    {
        known = c;
        parts = {};
        dials = {};
        isLoaded.store (false);
        isLoading.store (false);
    }
    void loaded() noexcept { isLoaded.store (true); }
    void loading (bool is) noexcept
    {
        isLoading.store (is);
        isLoaded.store (true);   // the last of them can come between two blocks
    }

    // What the settings have to be, given what they are. Once a block, before the sound.
    Controls settle (const Controls& asked) noexcept
    {
        auto c = asked;
        if (! isLoaded.exchange (false) && ! isLoading.load())
            for (std::size_t q = 0; q < Controls::boxes; ++q)
            {
                if (c.part[q] != known.part[q])
                    exchange (q, c);
                else
                    turn (q, c);
            }
        known = c;
        return c;
    }

private:
    static constexpr std::size_t mostParts = 7;
    struct Kept
    {
        std::array<double, 4> dial {}, amount {};
        std::array<int, 4> by {};
        int way = 0;
        bool inTime = false;
    };
    static std::size_t at (int part) noexcept { return static_cast<std::size_t> (std::clamp (part, 0, static_cast<int> (mostParts) - 1)); }

    void exchange (std::size_t q, Controls& c) noexcept
    {
        parts[q][at (known.part[q])] = Kept { known.dial[q], known.amount[q], known.by[q], known.way[q], known.inTime[q] };
        Kept now;
        if (const auto& had = parts[q][at (c.part[q])])
            now = *had;
        else
        {
            const auto& spec = specOf (q, c.part[q]);
            for (std::size_t k = 0; k < static_cast<std::size_t> (spec.dials); ++k)
                now.dial[k] = spec.dial[0][k].start;
        }
        c.dial[q] = now.dial;
        c.amount[q] = now.amount;
        c.by[q] = now.by;
        c.way[q] = now.way;
        c.inTime[q] = now.inTime;
        for (std::size_t row = 0; row < 4; ++row)
            if (const auto to = c.target[row]; to >= 4 && static_cast<std::size_t> (to - 4) / 4 == q)
            {
                c.target[row] = static_cast<int> (row);
                c.send[row].fill (0.0);
                c.sendAmount[row].fill (0.0);
                c.sendBy[row].fill (0);
            }
    }
    void turn (std::size_t q, Controls& c) noexcept
    {
        const auto& spec = specOf (q, c.part[q]);
        const auto &was = dialsOf (spec, known.way[q], known.inTime[q]), &is = dialsOf (spec, c.way[q], c.inTime[q]);
        auto& kept = dials[q][at (c.part[q])];
        for (std::size_t k = 0; k < static_cast<std::size_t> (spec.dials); ++k)
            if (was[k].which != is[k].which)
            {
                kept[k][static_cast<std::size_t> (was[k].which)] = known.dial[q][k];
                c.dial[q][k] = kept[k][static_cast<std::size_t> (is[k].which)].value_or (is[k].start);
            }
    }

    Controls known;
    std::array<std::array<std::optional<Kept>, mostParts>, Controls::boxes> parts {};
    std::array<std::array<std::array<std::array<std::optional<double>, 8>, 4>, mostParts>, Controls::boxes> dials {};
    std::atomic<bool> isLoaded { false }, isLoading { false };
};
}
