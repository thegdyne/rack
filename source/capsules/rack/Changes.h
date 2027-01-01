#pragma once

#include "Rack.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <optional>

// What else has to move when a part or a switch does, as on the page. Here and not on the panel, so it is the same from the mouse, a controller or the host.
//
//   Another part in a box starts with its own settings, or those it had when it was last in that box. A matrix row on one of the old part's dials is unplugged.
//   A switch that makes a dial something else (Echo's Time in seconds, or as a note length) gives it a setting of its own for each.
//
//   Something given to another mover takes the first free place in that one's round, and keeps it.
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
        {
            for (std::size_t q = 0; q < Controls::boxes; ++q)
            {
                if (c.part[q] != known.part[q])
                    exchange (q, c);
                else
                    turn (q, c);
            }
            place (c);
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
    static std::size_t at (int part, std::size_t of = mostParts) noexcept { return static_cast<std::size_t> (std::clamp (part, 0, static_cast<int> (of) - 1)); }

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

    // Everything a mover can be given to: which mover has it, 0 to 2, or -1, and its place. The 24 dials, the matrix's 16 knobs, its 4 columns.
    static constexpr std::size_t users = 44;
    static int moverOf (const Controls& c, std::size_t user) noexcept
    {
        return user < 24 ? c.by[user / 4][user % 4] - 1 : user < 40 ? c.sendBy[(user - 24) / 4][user % 4] - 1 : std::max (-1, c.source[user - 40] - 4);
    }
    template <typename C>
    static auto& placeIn (C& c, std::size_t user) noexcept
    {
        return user < 24 ? c.at[user / 4][user % 4] : user < 40 ? c.sendAt[(user - 24) / 4][user % 4] : c.columnAt[user - 40];
    }
    void place (Controls& c) noexcept
    {
        // Those of a box with another part in it are new to their movers, even if they have the same as the old part's.
        const auto isNew = [&] (std::size_t user) { return moverOf (c, user) != moverOf (known, user) || (user < 24 && c.part[user / 4] != known.part[user / 4]); };
        std::array<bool, users> placed {};
        for (std::size_t user = 0; user < users; ++user)
            placed[user] = ! isNew (user);
        for (std::size_t user = 0; user < users; ++user)
        {
            if (placed[user])
                continue;
            placed[user] = true;
            const auto mover = moverOf (c, user);
            std::array<int, 16> taken {};
            auto others = 0;
            for (std::size_t other = 0; mover >= 0 && other < users; ++other)
                if (other != user && placed[other] && moverOf (c, other) == mover)
                {
                    ++others;
                    ++taken[at (placeIn (c, other), 16)];
                }
            const auto free = std::find (taken.begin(), taken.end(), 0);
            placeIn (c, user) = mover < 0 ? 0 : free == taken.end() ? others % 16 : static_cast<int> (free - taken.begin());
        }
    }

    Controls known;
    std::array<std::array<std::optional<Kept>, mostParts>, Controls::boxes> parts {};
    std::array<std::array<std::array<std::array<std::optional<double>, 8>, 4>, mostParts>, Controls::boxes> dials {};
    std::atomic<bool> isLoaded { false }, isLoading { false };
};
}
