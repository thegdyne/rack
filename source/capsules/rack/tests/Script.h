#pragma once

#include <Capsule.h>
#include <cstdint>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

// Plays the capsule by a list of settings, for tools/rack/check.mjs: every parameter by its id, one a line.
//
//   rate 48000 / bpm 117 / seconds 10 / block 128 / frames 1 (notes start with their frame, as on the page)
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
    std::map<std::string, double> set { { "rate", 48000.0 }, { "bpm", 117.0 }, { "seconds", 10.0 }, { "block", 128.0 }, { "frames", 0.0 } };
    std::ifstream in (from);
    for (std::string line; std::getline (in, line);)
    {
        std::istringstream words (line);
        std::string first, id;
        double value = 0.0;
        words >> first;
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
        std::fill (left.begin(), left.end(), 0.0f);
        std::fill (right.begin(), right.end(), 0.0f);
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
