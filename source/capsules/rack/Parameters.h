#pragma once

#include "../../params/Params.h"
#include <array>
#include <cstddef>

// The capsule's parameters (namespace capsule::param, the same in every capsule). Every one needs an entry in midi-map.json, beside this file.
//
// They belong to a box and a place in it, never to the part that is in the box: a mapping or an automation line stays where it is when a box
// is given another part. The ids are the page's own (sketch/rack.html), so its saved racks can be read. The defaults are Gareth's start patch.
namespace capsule::param
{
inline constexpr std::size_t boxes = 6, dialsInBox = 4, lines = 4;

inline constexpr params::FloatParameter volume { "volume", "Volume", 0.0f, 1.0f, 0.8f, 1.0f, "", 1 };

// 0 to 1, each. What it means is the part's (Rack.h).
#define RACK_BOX(n, one, two, three, four) \
    params::FloatParameter { "s" #n "_d1", "Box " #n " dial 1", 0.0f, 1.0f, one, 1.0f, "", 1 }, params::FloatParameter { "s" #n "_d2", "Box " #n " dial 2", 0.0f, 1.0f, two, 1.0f, "", 1 }, \
        params::FloatParameter { "s" #n "_d3", "Box " #n " dial 3", 0.0f, 1.0f, three, 1.0f, "", 1 }, params::FloatParameter { "s" #n "_d4", "Box " #n " dial 4", 0.0f, 1.0f, four, 1.0f, "", 1 }
inline constexpr std::array<params::FloatParameter, boxes * dialsInBox> dials {
    RACK_BOX (1, 0.49455806f, 0.2f, 0.5f, 0.45f),      // Pluck: E3, Stretch, Bright, Decay
    RACK_BOX (2, 0.65f, 0.55f, 0.5f, 0.36f),          // Wash: Size, Dense, Tone, Regen
    RACK_BOX (3, 0.52754381f, 0.85f, 0.0f, 0.0f),      // Whalesong: 765 Hz, Resonance, Drive, Shape
    RACK_BOX (4, 0.24411318f, 0.49f, 0.0f, 0.77f),     // Echo: 65 ms, Tone, Flutter, Feedback
    RACK_BOX (5, 0.5f, 0.0f, 0.0f, 0.125f),           // Melody: Busy, Change, Bars off, Scale
    RACK_BOX (6, 0.73220115f, 0.46500489f, 0.62f, 0.61f)    // Envelope: 1.41 s up, 0.1 s down, Curve, Amount
};
#undef RACK_BOX

// The small knobs: how far a mover pushes each dial, either way, and which mover it is.
#define RACK_SMALL(n, k) params::FloatParameter { "s" #n "_d" #k "_amt", "Box " #n " dial " #k " moved", -1.0f, 1.0f, 0.0f, 1.0f, "", 1 }
#define RACK_SMALLS(n) RACK_SMALL (n, 1), RACK_SMALL (n, 2), RACK_SMALL (n, 3), RACK_SMALL (n, 4)
inline constexpr std::array<params::FloatParameter, boxes * dialsInBox> amounts { RACK_SMALLS (1), RACK_SMALLS (2), RACK_SMALLS (3), RACK_SMALLS (4), RACK_SMALLS (5), RACK_SMALLS (6) };
#undef RACK_SMALLS
#undef RACK_SMALL
#define RACK_BY(n, k) params::SteppedParameter { "s" #n "_d" #k "_by", "Box " #n " dial " #k " moved by", { "Nothing", "Box 5", "Box 6" }, 3, 0, 1 }
#define RACK_BYS(n) RACK_BY (n, 1), RACK_BY (n, 2), RACK_BY (n, 3), RACK_BY (n, 4)
inline constexpr std::array<params::SteppedParameter, boxes * dialsInBox> movedBy { RACK_BYS (1), RACK_BYS (2), RACK_BYS (3), RACK_BYS (4), RACK_BYS (5), RACK_BYS (6) };
#undef RACK_BYS
#undef RACK_BY

// The matrix, a row at a time: columns 1 to 4 of row 1, then row 2.
#define RACK_CROSS(col, row, start) params::FloatParameter { "col" #col "_row" #row, "Column " #col " to row " #row, 0.0f, 1.0f, start, 1.0f, "", 1 }
#define RACK_ROW(row, first) RACK_CROSS (1, row, first), RACK_CROSS (2, row, 0.0f), RACK_CROSS (3, row, 0.0f), RACK_CROSS (4, row, 0.0f)
inline constexpr std::array<params::FloatParameter, lines * lines> sends { RACK_ROW (1, 0.4f), RACK_ROW (2, 0.0f), RACK_ROW (3, 0.0f), RACK_ROW (4, 0.0f) };
#undef RACK_ROW
#undef RACK_CROSS

// What feeds each column, and where each row goes: the page's two lists, in its order.
#define RACK_SOURCE(n, start) params::SteppedParameter { "col" #n "_source", "Column " #n " from", { "Box 1", "Box 2", "Box 3", "Box 4", "Box 5", "Box 6" }, 6, start, 1 }
inline constexpr std::array<params::SteppedParameter, lines> sources { RACK_SOURCE (1, 0), RACK_SOURCE (2, 1), RACK_SOURCE (3, 2), RACK_SOURCE (4, 3) };
#undef RACK_SOURCE
#define RACK_DIALS(n) "Box " #n " dial 1", "Box " #n " dial 2", "Box " #n " dial 3", "Box " #n " dial 4"
#define RACK_TARGET(n, start) \
    params::SteppedParameter { "row" #n "_target", "Row " #n " to", \
        { "Output", "Box 2 in", "Box 3 in", "Box 4 in", RACK_DIALS (1), RACK_DIALS (2), RACK_DIALS (3), RACK_DIALS (4), RACK_DIALS (5), RACK_DIALS (6) }, 28, start, 1 }
inline constexpr std::array<params::SteppedParameter, lines> targets { RACK_TARGET (1, 0), RACK_TARGET (2, 1), RACK_TARGET (3, 2), RACK_TARGET (4, 3) };
#undef RACK_TARGET
#undef RACK_DIALS

// Each box's switch, as many of its places as the part has. Box 1 starts on Pluck.
#define RACK_SWITCH(n, start) params::SteppedParameter { "s" #n "_sw", "Box " #n " switch", { "1", "2", "3", "4", "5", "6", "7", "8" }, 8, start, 1 }
inline constexpr std::array<params::SteppedParameter, boxes> switches { RACK_SWITCH (1, 4), RACK_SWITCH (2, 0), RACK_SWITCH (3, 0), RACK_SWITCH (4, 0), RACK_SWITCH (5, 0), RACK_SWITCH (6, 0) };
#undef RACK_SWITCH

// Melody's riff is a number. 247 is the test riff.
inline constexpr params::FloatParameter riff { "s5_seed", "Box 5 riff", 0.0f, 1048575.0f, 247.0f, 1.0f, "", 1 };

// The red buttons, on while they are held: Strike, Hold, Dice and Fire.
inline constexpr params::BoolParameter strike { "s1_hit", "Box 1 button", false, 1 };
inline constexpr params::BoolParameter hold { "s2_hit", "Box 2 button", false, 1 };
inline constexpr params::BoolParameter dice { "s5_hit", "Box 5 button", false, 1 };
inline constexpr params::BoolParameter fire { "s6_hit", "Box 6 button", false, 1 };

// Host parameter order: floats, then stepped, then bools.
inline constexpr auto floats = [] {
    std::array<const params::FloatParameter*, 2 + dials.size() + amounts.size() + sends.size()> all {};
    std::size_t at = 0;
    all[at++] = &volume;
    for (std::size_t i = 0; i < dials.size(); ++i)
        all[at++] = &dials[i];
    for (std::size_t i = 0; i < amounts.size(); ++i)
        all[at++] = &amounts[i];
    for (std::size_t i = 0; i < sends.size(); ++i)
        all[at++] = &sends[i];
    all[at++] = &riff;
    return all;
}();
inline constexpr auto stepped = [] {
    std::array<const params::SteppedParameter*, movedBy.size() + sources.size() + targets.size() + switches.size()> all {};
    std::size_t at = 0;
    for (std::size_t i = 0; i < switches.size(); ++i)
        all[at++] = &switches[i];
    for (std::size_t i = 0; i < sources.size(); ++i)
        all[at++] = &sources[i];
    for (std::size_t i = 0; i < targets.size(); ++i)
        all[at++] = &targets[i];
    for (std::size_t i = 0; i < movedBy.size(); ++i)
        all[at++] = &movedBy[i];
    return all;
}();
inline constexpr std::array bools { &strike, &hold, &dice, &fire };
}
