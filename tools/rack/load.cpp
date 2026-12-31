// How much of a processor core Rack's sound takes, on the machine it is run on. No host and no window: the sound alone, in blocks as a host gives them.
// tools/rack/load.sh builds it. A block at 48 kHz and 128 samples has 2.67 ms; what matters on stage is the slowest one, so it is given beside the average.
#include <Capsule.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <string>
#include <thread>
#include <vector>
#if defined(__linux__)
 #include <pthread.h>
 #include <sched.h>
#endif

namespace
{
using Values = std::map<std::string, float>;
constexpr double rate = 48000.0;

Values start()
{
    Values all;
    for (const auto* p : capsule::param::floats)
        all[p->id] = p->defaultValue;
    for (const auto* p : capsule::param::stepped)
        all[p->id] = static_cast<float> (p->defaultIndex);
    for (const auto* p : capsule::param::bools)
        all[p->id] = 0.0f;
    return all;
}
Values with (Values all, const Values& more)
{
    for (const auto& [id, v] : more)
        all.at (id) = v;
    return all;
}
Values matrix (Values all, float amount)
{
    for (auto& [id, v] : all)
        if (id.starts_with ("col") && id.size() == 9)   // colN_rowN: not its small knob
            v = amount;
    return all;
}

struct Reading
{
    double average = 0.0, most = 0.0, nearly = 0.0;   // of a block's time. nearly: all but one block in a thousand are under it
};
Reading weigh (Values values, int block, double seconds, bool swapping = false)
{
    static capsule::Capsule c;
    const auto read = [&] { return capsule::Capsule::read ([&] (const auto& p) { return values.at (p.id); }); };
    c.prepare (rate, read());
    const auto allowed = std::chrono::duration<double> (block / rate);
    std::vector<float> left (static_cast<std::size_t> (block)), right (left.size());
    std::vector<double> took;
    const auto blocks = static_cast<int> (seconds * rate / block);
    auto due = std::chrono::steady_clock::now();
    auto seed = 1u;
    for (int i = 0; i < blocks; ++i)
    {
        if (swapping && i % std::max (1, static_cast<int> (0.1 * rate / block)) == 0)
        {
            seed = seed * 48271u % 2147483647u;
            const auto q = seed % 6u;
            const auto id = "s" + std::to_string (q + 1u) + "_part";
            values[id] = static_cast<float> (seed / 7u % (q == 0 ? 4u : q < 4 ? 7u : 5u));
        }
        engine::HostTime time;
        time.playing = true;
        time.bpm = 128.57;
        time.beats = i * block / rate * 128.57 / 60.0;
        c.setHostTime (time);
        std::fill (left.begin(), left.end(), 0.0f);
        std::fill (right.begin(), right.end(), 0.0f);
        // In real time, as a host calls it, so the processor is as awake as it would be and no more.
        due += std::chrono::duration_cast<std::chrono::steady_clock::duration> (allowed);
        std::this_thread::sleep_until (due);
        const auto from = std::chrono::steady_clock::now();
        c.process (left.data(), right.data(), block, read());
        c.takeMoves ([&] (const auto& p, float v) { values.at (p.id) = v; });
        took.push_back (std::chrono::duration<double> (std::chrono::steady_clock::now() - from).count() / allowed.count());
    }
    took.erase (took.begin(), took.begin() + std::min<std::ptrdiff_t> (100, static_cast<std::ptrdiff_t> (took.size()) / 4));
    Reading r;
    for (const auto t : took)
        r.average += t / static_cast<double> (took.size());
    std::sort (took.begin(), took.end());
    r.most = took.back();
    r.nearly = took[took.size() - 1 - took.size() / 1000];
    return r;
}
}

int main (int count, char** words)
{
    const auto seconds = count > 1 ? std::atof (words[1]) : 5.0;
#if defined(__linux__)
    sched_param how {};
    how.sched_priority = 70;
    std::printf ("%s\n", pthread_setschedparam (pthread_self(), SCHED_FIFO, &how) == 0 ? "at a sound thread's priority" : "at ordinary priority, so the slowest blocks can be other programs'");
#endif
    std::printf ("%-46s %8s %12s %8s\n", "% of the time a block has", "average", "999 in 1000", "slowest");
    const auto say = [] (const std::string& name, const Reading& r) {
        std::printf ("%-46s %7.1f%% %11.1f%% %7.1f%%\n", name.c_str(), 100.0 * r.average, 100.0 * r.nearly, 100.0 * r.most);
        std::fflush (stdout);
    };
    const auto plain = start(), wired = matrix (plain, 0.35f);
    say ("his start patch", weigh (plain, 128, seconds));
    say ("his start patch, the whole matrix on", weigh (wired, 128, seconds));
    static constexpr std::array effects { "Wash", "Spring", "Whalesong", "Grains", "Echo", "Heat", "Empty" };
    static constexpr std::array sources { "Complex", "Tones", "Voice", "Input" };
    const auto quiet = with (wired, { { "s2_part", 6.0f }, { "s3_part", 6.0f }, { "s4_part", 6.0f }, { "s6_part", 0.0f } });
    for (std::size_t i = 0; i < sources.size(); ++i)
        say (std::string ("only ") + sources[i], weigh (with (quiet, { { "s1_part", static_cast<float> (i) }, { "s1_d3", 0.5f }, { "s1_d4", 0.5f }, { "s1_sw", 0.0f } }), 128, seconds));
    auto heaviest = std::pair { 0.0, 0.0f };
    for (std::size_t i = 0; i + 1 < effects.size(); ++i)
    {
        const auto r = weigh (with (quiet, { { "s2_part", static_cast<float> (i) }, { "s2_d3", 0.5f }, { "s2_d4", 0.5f } }), 128, seconds);
        say (std::string ("Voice and ") + effects[i], r);
        heaviest = std::max (heaviest, { r.average, static_cast<float> (i) });
    }
    auto worst = with (wired, { { "s1_part", 0.0f }, { "s1_d3", 0.6f }, { "s1_d4", 0.6f }, { "s1_sw", 2.0f }, { "s5_part", 4.0f }, { "s6_part", 2.0f } });
    for (const auto* box : { "s2", "s3", "s4" })
        worst = with (worst, { { std::string (box) + "_part", heaviest.second }, { std::string (box) + "_d3", 0.5f }, { std::string (box) + "_d4", 0.4f } });
    for (int q = 1; q <= 4; ++q)
        for (int k = 1; k <= 4; ++k)
            worst = with (worst, { { "s" + std::to_string (q) + "_d" + std::to_string (k) + "_amt", 0.2f }, { "s" + std::to_string (q) + "_d" + std::to_string (k) + "_by", 1.0f + static_cast<float> (k % 2) } });
    for (int col = 1; col <= 4; ++col)
        for (int row = 1; row <= 4; ++row)
            worst = with (worst, { { "col" + std::to_string (col) + "_row" + std::to_string (row) + "_amt", 0.2f }, { "col" + std::to_string (col) + "_row" + std::to_string (row) + "_by", 1.0f + static_cast<float> (row % 2) } });
    say (std::string ("the heaviest: Complex, three of ") + effects[static_cast<std::size_t> (heaviest.second)] + ", all moving", weigh (worst, 128, 2.0 * seconds));
    say ("a part swapped ten times a second, all on", weigh (wired, 128, 4.0 * seconds, true));
    for (const auto block : { 64, 256, 512 })
        say ("the heaviest, in blocks of " + std::to_string (block), weigh (worst, block, seconds));
    std::printf ("The limit is half: the heaviest rack's slowest block under 50%%, in blocks of 128.\n");
}
