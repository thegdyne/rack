// Rack's own: its notes against the host's beats, starts, jumps and loops, any block size, and nothing that breaks. How it sounds against the
// page it was made from is tools/rack/check.mjs, which plays the two hidden tests at the end.

#include "Script.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <random>

namespace
{
constexpr double rate = 48000.0;

struct Player
{
    explicit Player (int blockSize = 128) : block (blockSize)
    {
        values["s1_d4"] = 0.0f;   // the shortest notes, so each can be told from the next
        rack.prepare (rate);
    }

    // One block of the host's. Nothing in `beat` is a host that has stopped.
    void run (std::optional<double> beat, std::optional<engine::HostTime::Cycle> cycle = std::nullopt)
    {
        std::vector<float> left (static_cast<std::size_t> (block)), right (left.size());
        engine::HostTime time;
        time.playing = beat.has_value();
        time.bpm = bpm;
        time.beats = beat.value_or (0.0);
        time.cycle = cycle;
        rack.time (time);
        rack.process (left.data(), right.data(), block, capsule::Capsule::read ([&] (const auto& p) { return values.at (p.id); }));
        out.insert (out.end(), left.begin(), left.end());
    }
    void play (double from, double seconds)
    {
        for (long at = 0; static_cast<double> (at) < seconds * rate; at += block)
            run (from + static_cast<double> (at) / rate * bpm / 60.0);
    }
    void rest (double seconds)
    {
        for (long at = 0; static_cast<double> (at) < seconds * rate; at += block)
            run (std::nullopt);
    }

    // The first sample past `from` with anything in it, or -1.
    [[nodiscard]] long firstSound (std::size_t from, float over = 2.0e-4f) const
    {
        for (auto i = from; i < out.size(); ++i)
            if (std::abs (out[i]) > over)
                return static_cast<long> (i - from);
        return -1;
    }

    int block;
    double bpm = 120.0;
    std::map<std::string, float> values = script::defaults();
    capsule::Rack rack;
    std::vector<float> out;
};
}

TEST_CASE ("Rack: the first note of bar 1 is there at every start, in the same place, wherever a start falls", "[rack][time]")
{
    // The voice waits about 1 ms of its own before a note, the same for all of them.
    auto earliest = 1L << 30, latest = -1L;
    for (const auto block : { 32, 64, 100, 128, 256, 441, 512, 1024 })
        for (int start = 0; start < 40; ++start)
        {
            Player p (block);
            p.rest (0.1 + 0.001 * start);
            p.run (std::nullopt);
            const auto from = p.out.size();
            // Every third a hair past the line, as a host's own rounding can put it.
            p.play (start % 3 == 2 ? 1.0e-4 : 0.0, 0.1);
            const auto heard = p.firstSound (from);
            INFO ("blocks of " << block << ", start " << start);
            REQUIRE (heard >= 0);
            earliest = std::min (earliest, heard);
            latest = std::max (latest, heard);
        }
    INFO (earliest << " to " << latest << " samples after the line");
    CHECK (static_cast<double> (latest) < 0.004 * rate);
    CHECK (latest - earliest <= 14);   // the voice looks for a note every 12 samples
}

TEST_CASE ("Rack: every note is on its own beat, not at the start of a block of 128", "[rack][time]")
{
    for (const auto block : { 64, 128, 441 })
    {
        Player p (block);
        p.bpm = 31.37;   // slow, so each note has died away before the next
        p.play (0.0, 40.0);
        const auto eighth = 30.0 / p.bpm * rate;
        std::vector<double> late;
        for (std::size_t i = 1000, next = 0; i < p.out.size(); ++i)
        {
            if (i < next || std::abs (p.out[i]) < 2.0e-4f)
                continue;
            auto before = 0.0f;
            for (std::size_t k = i - 960; k < i - 24; ++k)
                before = std::max (before, std::abs (p.out[k]));
            if (before > 1.0e-4f)
                continue;
            late.push_back (static_cast<double> (i) - eighth * std::floor (static_cast<double> (i) / eighth));
            next = i + 4000;
        }
        INFO ("blocks of " << block << ", " << late.size() << " notes");
        REQUIRE (late.size() > 15);
        const auto [low, high] = std::minmax_element (late.begin(), late.end());
        INFO (*low << " to " << *high << " samples late");
        CHECK (*high < 0.004 * rate);
        CHECK (*high - *low < 24.0);
    }
}

TEST_CASE ("Rack: moved to another bar, or round a loop, the note there is played", "[rack][time]")
{
    for (const auto block : { 64, 100, 128, 512 })
    {
        Player p (block);
        p.play (0.0, 1.13);
        auto from = p.out.size();
        p.play (32.0, 0.1);
        INFO ("blocks of " << block);
        CHECK (p.firstSound (from) >= 0);

        // A loop of two bars, five times round, given as Bitwig gives it: the place goes back by itself.
        Player loop (block);
        const engine::HostTime::Cycle cycle { 8.0, 16.0 };
        const auto round = 8.0 * 60.0 / loop.bpm * rate;
        for (long at = 0; static_cast<double> (at) < 5.0 * round; at += block)
            loop.run (8.0 + 8.0 * (static_cast<double> (at) / round - std::floor (static_cast<double> (at) / round)), cycle);
        for (int n = 1; n < 5; ++n)
        {
            from = static_cast<std::size_t> (std::lround (n * round));
            const auto heard = loop.firstSound (from);
            INFO ("round " << n + 1);
            CHECK (heard >= 0);
            CHECK (static_cast<double> (heard) < 0.006 * rate);
        }
    }
}

TEST_CASE ("Rack: it is silent until the host plays, and the riff stops with it", "[rack][time]")
{
    Player p;
    p.rest (1.0);
    CHECK (p.firstSound (0, 1.0e-5f) == -1);
    p.play (0.0, 2.0);
    CHECK (p.firstSound (48000) >= 0);
    p.rest (3.0);
    const auto end = p.out.size() - 48000;
    CHECK (p.firstSound (end, 1.0e-4f) == -1);
}

TEST_CASE ("Rack: thrown about at random it never breaks or goes over full", "[rack]")
{
    std::mt19937 dice (247);
    std::uniform_real_distribution<float> part (0.0f, 1.0f);
    for (const auto block : { 17, 128, 700 })
    {
        Player p (block);
        std::vector<std::string> ids;
        for (const auto& [id, value] : p.values)
            ids.push_back (id);
        const auto most = [] (const std::string& id) {
            for (const auto* s : capsule::param::stepped)
                if (id == s->id)
                    return static_cast<float> (s->count - 1);
            return id == capsule::param::riff.id ? capsule::param::riff.maximum : 1.0f;
        };
        for (int n = 0; n < 200; ++n)
        {
            p.values["volume"] = 1.0f;
            for (int k = 0; k < 6; ++k)
            {
                const auto& id = ids[static_cast<std::size_t> (dice()) % ids.size()];
                p.values[id] = id.ends_with ("_amt") ? 2.0f * part (dice) - 1.0f : part (dice) * most (id);
            }
            if (n % 23 == 22)
                p.rest (0.05);
            p.play (part (dice) * 64.0, 0.1);
        }
        auto loudest = 0.0f;
        for (const auto x : p.out)
        {
            REQUIRE ((std::bit_cast<std::uint32_t> (x) & 0x7f800000u) != 0x7f800000u);
            loudest = std::max (loudest, std::abs (x));
        }
        CHECK (loudest > 0.01f);
        CHECK (loudest <= 0.981f);
    }
}

TEST_CASE ("Rack: Dice throws one riff for each press", "[rack]")
{
    capsule::Capsule c;
    auto values = script::defaults();
    const auto get = [&] (const auto& p) { return values.at (p.id); };
    c.prepare (rate, capsule::Capsule::read (get));
    std::vector<float> left (128), right (128), thrown;
    const auto run = [&] {
        c.process (left.data(), right.data(), 128, capsule::Capsule::read (get));
        c.takeMoves ([&] (const auto& p, float value) { if (std::string (p.id) == "s5_seed") thrown.push_back (value); });
    };
    run();
    values["s5_hit"] = 1.0f;
    run();
    run();
    values["s5_hit"] = 0.0f;
    run();
    REQUIRE (thrown.size() == 1);
    CHECK (thrown[0] >= 0.0f);
    CHECK (thrown[0] <= capsule::param::riff.maximum);
}

// For tools/rack/check.mjs.
TEST_CASE ("Rack: play a list of settings to a file", "[.rack-file]")
{
    const auto *from = std::getenv ("RACK_ASKS"), *to = std::getenv ("RACK_OUT");
    REQUIRE (from != nullptr);
    REQUIRE (to != nullptr);
    CHECK (script::play (from, to));
}

TEST_CASE ("Rack: write what it opens with to a file", "[.rack-defaults]")
{
    const auto* to = std::getenv ("RACK_OUT");
    REQUIRE (to != nullptr);
    std::ofstream out (to);
    out.precision (9);
    for (const auto& [id, value] : script::defaults())
        out << id << ' ' << value << '\n';
    CHECK (out.good());
}
