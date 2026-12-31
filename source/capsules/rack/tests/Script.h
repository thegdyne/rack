#pragma once

#include <Capsule.h>
#include <cstdint>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

// Plays the capsule by a list of settings, for tools/rack/check.mjs: every parameter by its id, one a line.
//
//   rate 48000 / bpm 117 / seconds 10 / block 128 / frames 1 (notes start with their frame, as on the page)
//   input <file>               what comes in, as the file that goes out is
//   <sample> <id> <value>      a change, at the start of the block that sample is in
//
// Out: 32 bit floats, left and right in turn.
namespace script
{
inline std::map<std::string, float> defaults()
{
    std::map<std::string, float> all;
    for (const auto* p : capsule::param::floats)
        all[p->id] = p->defaultValue;
    for (const auto* p : capsule::param::stepped)
        all[p->id] = static_cast<float> (p->defaultIndex);
    for (const auto* p : capsule::param::bools)
        all[p->id] = p->defaultValue ? 1.0f : 0.0f;
    return all;
}

inline bool play (const std::string& from, const std::string& to)
{
    struct Change
    {
        long at = 0;
        std::string id;
        float value = 0.0f;
    };
    std::vector<Change> changes;
    std::vector<float> coming;
    std::map<std::string, double> set { { "rate", 48000.0 }, { "bpm", 117.0 }, { "seconds", 10.0 }, { "block", 128.0 }, { "frames", 0.0 } };
    std::ifstream in (from);
    for (std::string line; std::getline (in, line);)
    {
        std::istringstream words (line);
        std::string first, id;
        double value = 0.0;
        words >> first;
        if (first == "input")
        {
            words >> id;
            std::ifstream sound (id, std::ios::binary);
            for (float x = 0.0f; sound.read (reinterpret_cast<char*> (&x), sizeof (float));)
                coming.push_back (x);
            continue;
        }
        if (set.contains (first) && words >> value)
            set[first] = value;
        else if (words >> id >> value)
            changes.push_back ({ std::stol (first), id, static_cast<float> (value) });
    }
    auto values = defaults();
    const auto get = [&] (const auto& p) { return values.at (p.id); };
    const auto rate = set["rate"], bpm = set["bpm"];
    const auto block = static_cast<int> (set["block"]);
    const auto total = static_cast<long> (rate * set["seconds"]);
    capsule::Rack rack;
    rack.prepare (rate, set["frames"] > 0.5);
    std::ofstream out (to, std::ios::binary);
    std::size_t next = 0;
    std::vector<float> left (static_cast<std::size_t> (block)), right (left.size());
    for (long at = 0; at < total; at += block)
    {
        for (; next < changes.size() && changes[next].at <= at; ++next)
        {
            if (! values.contains (changes[next].id))
                return false;
            values[changes[next].id] = changes[next].value;
        }
        for (std::size_t i = 0; i < left.size(); ++i)
        {
            const auto place = 2 * (static_cast<std::size_t> (at) + i);
            left[i] = place + 1 < coming.size() ? coming[place] : 0.0f;
            right[i] = place + 1 < coming.size() ? coming[place + 1] : 0.0f;
        }
        while (! rack.isStocked())
            std::this_thread::yield();
        engine::HostTime time;
        time.playing = true;
        time.bpm = bpm;
        time.beats = static_cast<double> (at) / rate * bpm / 60.0;
        rack.time (time);
        rack.process (left.data(), right.data(), block, capsule::Capsule::read (get));
        for (std::size_t i = 0; i < left.size(); ++i)
        {
            out.write (reinterpret_cast<const char*> (&left[i]), sizeof (float));
            out.write (reinterpret_cast<const char*> (&right[i]), sizeof (float));
        }
    }
    return out.good();
}
}
