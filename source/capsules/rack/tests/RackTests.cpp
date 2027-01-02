// Rack's own: its notes against the host's beats, starts, jumps and loops, any block size, and nothing that breaks. How it sounds against the
// page it was made from is tools/rack/check.mjs, which plays the two hidden tests at the end.

#include "Script.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string_view>
#include <random>
#include <thread>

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
            return id.ends_with ("_seed") ? capsule::param::riffs[0].maximum : 1.0f;
        };
        for (int n = 0; n < 200; ++n)
        {
            p.values["volume"] = 1.0f;
            for (int k = 0; k < 6; ++k)
            {
                const auto& id = ids[static_cast<std::size_t> (dice()) % ids.size()];
                p.values[id] = id.ends_with ("_amt") ? 2.0f * part (dice) - 1.0f : part (dice) * most (id);
            }
            // The dice can unplug the output and leave it so, which is silence but not a fault: now and then a voice is put back there, so there is always something to hear.
            if (n % 10 == 0)
                for (const auto& [id, value] : { std::pair { "s1_part", 2.0f }, { "col1_source", 0.0f }, { "row1_target", 0.0f }, { "col1_row1", 0.5f } })
                    p.values[id] = value;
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
    CHECK (thrown[0] <= capsule::param::riffs[0].maximum);
}

TEST_CASE ("Rack: swapping parts while it plays doesn't click, and a part comes back as new", "[rack][swap]")
{
    // A low drone, straight out and through box 2, while box 2 is swapped ten times a second. Heat, Whalesong and Grains change the tone itself, so they aren't in this.
    Player p;
    for (const auto& [id, value] : std::map<std::string, float> { { "s1_part", 1.0f }, { "s1_d1", 0.2f }, { "s5_part", 0.0f }, { "col1_row2", 0.6f }, { "col2_row1", 0.6f }, { "s2_d4", 0.1f } })
        p.values[id] = value;
    p.play (0.0, 1.0);
    const auto step = [&] (std::size_t from) {
        auto most = 0.0f;
        for (auto i = from + 1; i < p.out.size(); ++i)
            most = std::max (most, std::abs (p.out[i] - p.out[i - 1]));
        return most;
    };
    const auto calm = step (24000);
    const auto start = p.out.size();
    for (int n = 0; n < 40; ++n)
    {
        p.values["s2_part"] = std::array { 6.0f, 0.0f, 1.0f, 4.0f }[static_cast<std::size_t> (n % 4)];
        p.play (2.0 + n * 0.2, 0.1);
        while (! p.rack.isStocked())
            std::this_thread::yield();
    }
    // A new reverb or echo hears the drone begin, and repeats that softly, as on the page. A part cut off or dropped in would step by as much as the drone is loud.
    const auto loud = std::abs (*std::max_element (p.out.begin() + 24000, p.out.end(), [] (float a, float b) { return std::abs (a) < std::abs (b); }));
    INFO ("the drone's own largest step " << calm << ", its peak " << loud << ", the largest step in swapping " << step (start));
    CHECK (step (start) < 0.05f * loud);
    CHECK (p.firstSound (start, 0.05f) >= 0);
}

namespace
{
struct Whole
{
    Whole() { capsule.prepare (rate, read()); }
    capsule::Settings read() const
    {
        return capsule::Capsule::read ([this] (const auto& p) { return values.at (p.id); });
    }
    // Some blocks, as the host gives them, with what the capsule moves moved. How many controls that was.
    int run (int blocks = 3)
    {
        auto moves = 0;
        std::vector<float> left (128), right (128);
        for (int i = 0; i < blocks; ++i)
        {
            capsule.process (left.data(), right.data(), 128, read());
            capsule.takeMoves ([&] (const auto& p, float value) {
                values.at (p.id) = value;
                ++moves;
            });
        }
        return moves;
    }
    std::map<std::string, float> values = script::defaults();
    capsule::Capsule capsule;
};
bool near (float a, double b) { return std::abs (static_cast<double> (a) - b) < 1.0e-5; }
}

TEST_CASE ("Rack: another part starts with its own settings, and gets its old ones back", "[rack][swap]")
{
    Whole w;
    CHECK (w.run() == 0);   // nothing moves by itself
    w.values["s2_d1"] = 0.9f;
    w.values["s2_d1_amt"] = 0.5f;
    w.values["s2_d1_by"] = 1.0f;
    w.values["row3_target"] = 8.0f;   // box 2's first dial
    w.values["col1_row3"] = 0.7f;
    w.run();
    w.values["s2_part"] = 4.0f;   // Echo
    w.run();
    CHECK (near (w.values["s2_d1"], capsule::parts::effects[4].dial[0][0].start));
    CHECK (near (w.values["s2_d4"], 0.35));
    CHECK (near (w.values["s2_d1_amt"], 0.0));
    CHECK (near (w.values["s2_d1_by"], 0.0));
    CHECK (near (w.values["row3_target"], 2.0));   // unplugged, and turned down
    CHECK (near (w.values["col1_row3"], 0.0));
    w.values["s2_part"] = 0.0f;
    w.run();
    CHECK (near (w.values["s2_d1"], 0.9));
    CHECK (near (w.values["s2_d1_amt"], 0.5));
    CHECK (near (w.values["s2_d1_by"], 1.0));
}

TEST_CASE ("Rack: a dial that is something else on another setting of the switch keeps a place for each", "[rack][swap]")
{
    Whole w;
    w.values["s4_d1"] = 0.3f;
    w.run();
    w.values["s4_sw"] = 1.0f;   // Echo, In time
    w.run();
    CHECK (near (w.values["s4_d1"], 0.6875));   // 1/4
    w.values["s4_d1"] = 0.2f;
    w.run();
    w.values["s4_sw"] = 0.0f;
    w.run();
    CHECK (near (w.values["s4_d1"], 0.3));
    w.values["s4_sw"] = 1.0f;
    w.run();
    CHECK (near (w.values["s4_d1"], 0.2));
}

TEST_CASE ("Rack: a project that opens, or a rack that loads, is left as it is", "[rack][swap]")
{
    const std::map<std::string, float> other { { "s1_part", 0.0f }, { "s1_sw", 2.0f }, { "s1_d3", 0.9f }, { "s2_part", 5.0f }, { "s2_d1", 0.77f }, { "s6_part", 0.0f }, { "s6_sync", 1.0f }, { "s6_d1", 0.11f }, { "row2_target", 9.0f }, { "col1_row2", 0.4f } };
    Whole project;
    project.run();
    for (const auto& [id, value] : other)
        project.values[id] = value;
    project.capsule.loadData ({});
    CHECK (project.run() == 0);

    // From the page they come one at a time, with blocks in between.
    Whole rack;
    rack.run();
    rack.capsule.tell ("loading", 1.0);
    for (const auto& [id, value] : other)
    {
        rack.values[id] = value;
        CHECK (rack.run (1) == 0);
    }
    rack.capsule.tell ("loading", 0.0);
    CHECK (rack.run() == 0);
    for (const auto& [id, value] : other)
        CHECK (near (rack.values[id], value));
}

TEST_CASE ("Rack: a mover opens and closes a send by its small knob", "[rack][sends]")
{
    // A steady drone, and a square LFO round once a second: up for the first half, down for the second.
    const auto heard = [] (float knob, float amount) {
        Player p;
        for (const auto& [id, value] : std::map<std::string, float> { { "s1_part", 1.0f }, { "s1_d3", 1.0f }, { "s5_part", 0.0f }, { "s5_sw", 2.0f }, { "s5_d1", 0.5f }, { "s5_d2", 0.5f }, { "s5_d3", 0.5f }, { "s5_d4", 1.0f }, { "s6_part", 2.0f }, { "col1_row1", knob }, { "col1_row1_amt", amount }, { "col1_row1_by", 1.0f } })
            p.values[id] = value;
        p.play (0.0, 4.0);
        const auto most = [&] (double from, double to) {
            auto x = 0.0f;
            for (auto i = static_cast<std::size_t> (from * rate); i < static_cast<std::size_t> (to * rate); ++i)
                x = std::max (x, std::abs (p.out[i]));
            return x;
        };
        return std::pair { most (2.1, 2.45), most (2.6, 2.95) };
    };
    const auto opened = heard (0.0f, 1.0f), closed = heard (0.5f, -1.0f), still = heard (0.5f, 0.0f);
    CHECK (opened.first > 0.05f);
    CHECK (opened.second < 1.0e-4f);
    CHECK (closed.first < 1.0e-4f);
    CHECK (closed.second > 0.05f);
    CHECK (std::abs (still.first - still.second) < 0.1f * still.first);
}

TEST_CASE ("Rack: a send on a dial that has gone lets go of its small knob as well", "[rack][swap][sends]")
{
    Whole w;
    w.values["row3_target"] = 8.0f;   // box 2's first dial
    w.values["col1_row3"] = 0.7f;
    w.values["col1_row3_amt"] = 0.5f;
    w.values["col1_row3_by"] = 2.0f;
    w.values["col1_row2_amt"] = -0.4f;
    w.values["col1_row2_by"] = 1.0f;
    w.run();
    w.values["s2_part"] = 4.0f;
    w.run();
    CHECK (near (w.values["col1_row3_amt"], 0.0));
    CHECK (near (w.values["col1_row3_by"], 0.0));
    CHECK (near (w.values["col1_row2_amt"], -0.4));   // that row still goes where it went
    CHECK (near (w.values["col1_row2_by"], 1.0));
}

TEST_CASE ("Rack: each thing given to a mover takes the first free place in its round, and keeps it", "[rack][spread]")
{
    Whole w;
    w.run();
    const auto give = [&] (const char* user, float mover) {
        w.values[std::string (user) + "_by"] = mover;
        w.values[std::string (user) + "_amt"] = mover > 0.0f ? 0.5f : 0.0f;
        w.run();
    };
    const auto at = [&] (const char* user) { return std::lround (w.values[std::string (user) + "_at"]); };
    give ("s2_d1", 3.0f);
    give ("s3_d1", 3.0f);
    give ("col1_row2", 3.0f);
    give ("s4_d1", 1.0f);   // another mover has a round of its own
    CHECK (at ("s2_d1") == 0);
    CHECK (at ("s3_d1") == 1);
    CHECK (at ("col1_row2") == 2);
    CHECK (at ("s4_d1") == 0);
    w.values["col4_source"] = 6.0f;   // the same Drift, feeding a column
    w.run();
    CHECK (at ("col4_source") == 3);
    give ("s3_d1", 0.0f);
    CHECK (at ("col1_row2") == 2);   // nothing else shifts
    give ("s4_d2", 3.0f);
    CHECK (at ("s4_d2") == 1);   // the place that came free
    // Another part in the box: what it brings back is placed again, clear of what came meanwhile.
    w.values["s2_part"] = 4.0f;
    w.run();
    give ("s3_d2", 3.0f);
    CHECK (at ("s3_d2") == 0);
    w.values["s2_part"] = 0.0f;
    w.run();
    CHECK (near (w.values["s2_d1_by"], 3.0));
    CHECK (at ("s2_d1") == 4);
    // Two in one block, and more than there are places.
    w.values["s5_d1_by"] = w.values["s5_d2_by"] = 3.0f;
    w.run();
    CHECK (at ("s5_d1") == 5);
    CHECK (at ("s5_d2") == 6);
    for (const auto* p : capsule::param::stepped)
        if (std::string_view (p->id).ends_with ("_by"))
            w.values[p->id] = 3.0f;
    w.run();
    std::array<int, 16> used {};
    for (const auto* p : capsule::param::stepped)
        if (std::string_view (p->id).ends_with ("_at"))
            ++used.at (static_cast<std::size_t> (std::lround (w.values[p->id])));
    CHECK (std::none_of (used.begin(), used.end(), [] (int n) { return n == 0; }));
}

TEST_CASE ("Rack: an LFO moves two sends in turn, half a round apart", "[rack][spread]")
{
    const auto together = [] (float place) {
        Player p;
        for (const auto& [id, value] : std::map<std::string, float> { { "s5_part", 0.0f }, { "s5_sw", 0.0f }, { "s5_d1", 0.5f }, { "s5_d2", 0.5f }, { "s5_d3", 0.5f }, { "s5_d4", 1.0f }, { "col1_row2_amt", 1.0f }, { "col1_row2_by", 1.0f }, { "col1_row3_amt", 1.0f }, { "col1_row3_by", 1.0f }, { "col1_row3_at", place } })
            p.values[id] = value;
        auto same = 0.0, size = 0.0;
        for (int i = 0; i < 1500; ++i)
        {
            p.run (i * 128.0 / rate * 2.0);
            const auto a = p.rack.given()[28], b = p.rack.given()[32];
            same += a * b;
            size += a * a;
        }
        return same / size;
    };
    CHECK (together (0.0f) > 0.999);
    CHECK (together (1.0f) < -0.98);
    CHECK (std::abs (together (2.0f)) < 0.05);
}

TEST_CASE ("Rack: an older project's LFO keeps its speed", "[rack]")
{
    const auto brought = [] (std::map<std::string, float> project) {
        capsule::Capsule::bringUpToDate ([&] (const char* id) -> std::optional<float> { return project.contains (id) ? std::optional (project.at (id)) : std::nullopt; },
            [&] (const char* id, float value) { project.at (id) = value; });
        return project;
    };
    // Free, at 7 Hz of 0.01 to 20, and in time on the last of 8 lengths, 1/16. Drift is left alone.
    const auto seven = static_cast<float> (std::log (700.0) / std::log (2000.0));
    auto is = brought ({ { "s5_part", 0.0f }, { "s5_sync", 0.0f }, { "s5_d1", seven }, { "s6_part", 0.0f }, { "s6_sync", 1.0f }, { "s6_d1", 0.94f } });
    CHECK (near (is.at ("s5_d1"), std::log (700.0) / std::log (10000.0)));
    CHECK (static_cast<int> (12.0f * is.at ("s6_d1")) == 7);
    is = brought ({ { "s5_part", 2.0f }, { "s5_sync", 0.0f }, { "s5_d1", 0.5f } });
    CHECK (near (is.at ("s5_d1"), 0.5));
    // One of today's is as it is.
    is = brought ({ { "col1_row1_amt", 0.0f }, { "s5_part", 0.0f }, { "s5_sync", 0.0f }, { "s5_d1", 0.5f } });
    CHECK (near (is.at ("s5_d1"), 0.5));
}

TEST_CASE ("Rack: in key, Pitch picks only the octave, and the note is always the key", "[rack][key]")
{
    for (int key = 0; key < 12; ++key)
        for (int i = 0; i <= 1000; ++i)
        {
            const auto note = 69.0 + 12.0 * std::log2 (capsule::parts::times (32.0, 880.0, capsule::parts::rooted (i / 1000.0, key)) / 440.0);
            REQUIRE (std::abs (note - std::round (note)) < 1.0e-6);
            REQUIRE (std::lround (note) % 12 == key);
            REQUIRE (note > 23.9);
            REQUIRE (note < 81.1);
        }
    // Where it opens, E3, the key goes up from C3 to B3 and never jumps an octave on the way.
    const auto opens = static_cast<double> (script::defaults().at ("s1_d1"));
    for (int key = 0; key < 12; ++key)
        CHECK (std::lround (12.0 * std::log2 (capsule::parts::times (32.0, 880.0, capsule::parts::rooted (opens, key)) / 440.0)) == 48 + key - 69);
}

TEST_CASE ("Rack: in key it plays as it does Free with its own dials put there, and Free takes no notice of the key", "[rack][key]")
{
    const auto heard = [] (const std::map<std::string, float>& with) {
        Player p;
        for (const auto& [id, value] : with)
            p.values.at (id) = value;
        p.play (0.0, 4.0);
        return p.out;
    };
    const auto apart = [] (const std::vector<float>& a, const std::vector<float>& b) {
        auto most = 0.0f;
        for (std::size_t i = 0; i < a.size(); ++i)
            most = std::max (most, std::abs (a[i] - b[i]));
        return most;
    };
    const auto free = heard ({});
    CHECK (apart (free, heard ({ { "key", 7.0f }, { "scale", 0.0f } })) <= 0.0f);
    // E Dorian. Melody's own list of scales is in another order, and its dial is on the second of four.
    const auto there = heard ({ { "s1_d1", static_cast<float> (capsule::parts::rooted (0.5, 4)) }, { "s5_d4", 0.375f } });
    const auto inKey = heard ({ { "in_key", 1.0f }, { "key", 4.0f }, { "scale", 1.0f }, { "s1_d1", 0.5f }, { "s5_d4", 0.9f } });
    CHECK (apart (there, inKey) < 0.01f);
    CHECK (apart (free, heard ({ { "in_key", 1.0f }, { "key", 9.0f } })) > 0.05f);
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
