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
#define RACK_BY(n, k) params::SteppedParameter { "s" #n "_d" #k "_by", "Box " #n " dial " #k " moved by", { "Nothing", "Box 5", "Box 6", "Drift" }, 4, 0, 1 }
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
// The matrix's own small knobs, in the same order: how far a mover opens or closes each send, and which mover it is.
#define RACK_MOVED(col, row) params::FloatParameter { "col" #col "_row" #row "_amt", "Column " #col " to row " #row " moved", -1.0f, 1.0f, 0.0f, 1.0f, "", 1 }
#define RACK_ROW(row) RACK_MOVED (1, row), RACK_MOVED (2, row), RACK_MOVED (3, row), RACK_MOVED (4, row)
inline constexpr std::array<params::FloatParameter, lines * lines> sendAmounts { RACK_ROW (1), RACK_ROW (2), RACK_ROW (3), RACK_ROW (4) };
#undef RACK_ROW
#undef RACK_MOVED
#define RACK_MOVED_BY(col, row) params::SteppedParameter { "col" #col "_row" #row "_by", "Column " #col " to row " #row " moved by", { "Nothing", "Box 5", "Box 6", "Drift" }, 4, 0, 1 }
#define RACK_ROW(row) RACK_MOVED_BY (1, row), RACK_MOVED_BY (2, row), RACK_MOVED_BY (3, row), RACK_MOVED_BY (4, row)
inline constexpr std::array<params::SteppedParameter, lines * lines> sendMovedBy { RACK_ROW (1), RACK_ROW (2), RACK_ROW (3), RACK_ROW (4) };
#undef RACK_ROW
#undef RACK_MOVED_BY

// What feeds each column, and where each row goes: the page's two lists, in its order.
#define RACK_SOURCE(n, start) params::SteppedParameter { "col" #n "_source", "Column " #n " from", { "Box 1", "Box 2", "Box 3", "Box 4", "Box 5", "Box 6", "Drift" }, 7, start, 1 }
inline constexpr std::array<params::SteppedParameter, lines> sources { RACK_SOURCE (1, 0), RACK_SOURCE (2, 1), RACK_SOURCE (3, 2), RACK_SOURCE (4, 3) };
#undef RACK_SOURCE
#define RACK_DIALS(n) "Box " #n " dial 1", "Box " #n " dial 2", "Box " #n " dial 3", "Box " #n " dial 4"
#define RACK_TARGET(n, start) \
    params::SteppedParameter { "row" #n "_target", "Row " #n " to", \
        { "Output", "Box 2 in", "Box 3 in", "Box 4 in", RACK_DIALS (1), RACK_DIALS (2), RACK_DIALS (3), RACK_DIALS (4), RACK_DIALS (5), RACK_DIALS (6) }, 28, start, 1 }
inline constexpr std::array<params::SteppedParameter, lines> targets { RACK_TARGET (1, 0), RACK_TARGET (2, 1), RACK_TARGET (3, 2), RACK_TARGET (4, 3) };
#undef RACK_TARGET
#undef RACK_DIALS

// Where each thing a mover is given to stands in that mover's round, so they don't all move together (Rack.h, moverAt): the dials, the matrix's knobs, its columns.
#define RACK_AT(id, name) params::SteppedParameter { id "_at", name " place", \
    { "0 deg", "180 deg", "90 deg", "270 deg", "45 deg", "225 deg", "135 deg", "315 deg", "22.5 deg", "202.5 deg", "112.5 deg", "292.5 deg", "67.5 deg", "247.5 deg", "157.5 deg", "337.5 deg" }, 16, 0, 1 }
#define RACK_DIAL_AT(n, k) RACK_AT ("s" #n "_d" #k, "Box " #n " dial " #k)
#define RACK_BOX_AT(n) RACK_DIAL_AT (n, 1), RACK_DIAL_AT (n, 2), RACK_DIAL_AT (n, 3), RACK_DIAL_AT (n, 4)
inline constexpr std::array<params::SteppedParameter, boxes * dialsInBox> placesOfDials { RACK_BOX_AT (1), RACK_BOX_AT (2), RACK_BOX_AT (3), RACK_BOX_AT (4), RACK_BOX_AT (5), RACK_BOX_AT (6) };
#undef RACK_BOX_AT
#undef RACK_DIAL_AT
#define RACK_SEND_AT(col, row) RACK_AT ("col" #col "_row" #row, "Column " #col " to row " #row)
#define RACK_ROW(row) RACK_SEND_AT (1, row), RACK_SEND_AT (2, row), RACK_SEND_AT (3, row), RACK_SEND_AT (4, row)
inline constexpr std::array<params::SteppedParameter, lines * lines> placesOfSends { RACK_ROW (1), RACK_ROW (2), RACK_ROW (3), RACK_ROW (4) };
#undef RACK_ROW
#undef RACK_SEND_AT
inline constexpr std::array<params::SteppedParameter, lines> placesOfColumns { RACK_AT ("col1_source", "Column 1"), RACK_AT ("col2_source", "Column 2"), RACK_AT ("col3_source", "Column 3"), RACK_AT ("col4_source", "Column 4") };
#undef RACK_AT

// What is in each box, in the page's order, so a saved rack can be read. Add new ones at the end.
inline constexpr std::array<params::SteppedParameter, boxes> parts {
    params::SteppedParameter { "s1_part", "Box 1 part", { "Complex", "Tones", "Voice", "Input" }, 4, 2, 1 },
#define RACK_EFFECT(n, start) params::SteppedParameter { "s" #n "_part", "Box " #n " part", { "Wash", "Spring", "Whalesong", "Grains", "Echo", "Heat", "Empty" }, 7, start, 1 }
    RACK_EFFECT (2, 0), RACK_EFFECT (3, 2), RACK_EFFECT (4, 4),
#undef RACK_EFFECT
#define RACK_MOVER(n, start) params::SteppedParameter { "s" #n "_part", "Box " #n " part", { "LFO", "Envelope", "Drift", "Follower", "Melody" }, 5, start, 1 }
    RACK_MOVER (5, 4), RACK_MOVER (6, 1)
#undef RACK_MOVER
};

// The movers' other switch, for an LFO.
inline constexpr std::array<params::SteppedParameter, 2> timings {
    params::SteppedParameter { "s5_sync", "Box 5 timing", { "Free", "In time" }, 2, 0, 1 }, params::SteppedParameter { "s6_sync", "Box 6 timing", { "Free", "In time" }, 2, 0, 1 }
};

// Each box's switch, as many of its places as the part has. Box 1 starts on Pluck.
#define RACK_SWITCH(n, start) params::SteppedParameter { "s" #n "_sw", "Box " #n " switch", { "1", "2", "3", "4", "5", "6", "7", "8" }, 8, start, 1 }
inline constexpr std::array<params::SteppedParameter, boxes> switches { RACK_SWITCH (1, 4), RACK_SWITCH (2, 0), RACK_SWITCH (3, 0), RACK_SWITCH (4, 0), RACK_SWITCH (5, 0), RACK_SWITCH (6, 0) };
#undef RACK_SWITCH

// Melody's riff is a number. 247 is the test riff.
inline constexpr std::array<params::FloatParameter, 2> riffs {
    params::FloatParameter { "s5_seed", "Box 5 riff", 0.0f, 1048575.0f, 247.0f, 1.0f, "", 1 }, params::FloatParameter { "s6_seed", "Box 6 riff", 0.0f, 1048575.0f, 247.0f, 1.0f, "", 1 }
};

// The red buttons, on while they are held: Strike, Hold, Crash, Fire or Dice, as the part has it.
#define RACK_HIT(n) params::BoolParameter { "s" #n "_hit", "Box " #n " button", false, 1 }
inline constexpr std::array<params::BoolParameter, boxes> buttons { RACK_HIT (1), RACK_HIT (2), RACK_HIT (3), RACK_HIT (4), RACK_HIT (5), RACK_HIT (6) };
#undef RACK_HIT

// The key, for playing with other instruments. Free, neither of the others is used. In key, the source's Pitch only picks the octave, and Melody goes by this Scale and not
// its own. Key and Scale have BassMKR's names in BassMKR's order, so one knob in the host can turn both plugins'. They are the song's: a rack doesn't bring them.
inline constexpr std::array<params::SteppedParameter, 3> song {
    params::SteppedParameter { "in_key", "Key mode", { "Free", "In key" }, 2, 0, 1 },
    params::SteppedParameter { "key", "Key", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 12, 0, 1 },
    params::SteppedParameter { "scale", "Scale", { "Mixolydian", "Dorian", "Minor", "Phrygian" }, 4, 2, 1 }
};
inline constexpr const auto &inKey = song[0], &key = song[1], &scale = song[2];

// Host parameter order: floats, then stepped, then bools. New ones go at the end of their list.
namespace detail
{
template <typename Parameter, std::size_t... sizes>
constexpr auto joined (const std::array<Parameter, sizes>&... lists)
{
    std::array<const Parameter*, (sizes + ...)> all {};
    std::size_t at = 0;
    const auto add = [&] (const auto& list) {
        for (const auto& p : list)
            all[at++] = &p;
    };
    (add (lists), ...);
    return all;
}
}
inline constexpr std::array<params::FloatParameter, 1> master { params::FloatParameter { "volume", "Volume", 0.0f, 1.0f, 0.8f, 1.0f, "", 1 } };
inline constexpr const auto& volume = master[0];
// The Drift that is always there, beside the matrix.
inline constexpr std::array<params::FloatParameter, 1> always { params::FloatParameter { "drift_speed", "Drift speed", 0.0f, 1.0f, 0.5f, 1.0f, "", 1 } };
inline constexpr const auto& driftSpeed = always[0];
inline constexpr auto floats = detail::joined (master, dials, amounts, sends, riffs, sendAmounts, always);
inline constexpr auto stepped = detail::joined (parts, switches, timings, sources, targets, movedBy, sendMovedBy, placesOfDials, placesOfSends, placesOfColumns, song);
inline constexpr auto bools = detail::joined (buttons);
}
