#pragma once

#include <array>

// Written by tools/rack/parts.mjs from the page, sketch/rack.html. Do not edit.
namespace capsule::parts
{
// Where a dial starts and how far movement pushes it at full, both of its travel. steps: it rests on note lengths, and movement doesn't step it. A dial that is something else
// on another setting of the switch has another number there.
struct DialSpec
{
    double start, reach;
    bool steps;
    int which;
};
// switches: how many places its switch has. ways: how many sets of dials. late: in samples. rests: a mover that rests at 0, not in the middle. plays: it plays the
// source. pitched: a drone Melody can play. timed: it has Free and In time beside its switch, and its dials go by those.
struct PartSpec
{
    const char* id;
    int switches, ways, dials, late;
    bool rests, plays, pitched, timed;
    std::array<std::array<DialSpec, 4>, 8> dial;
};
inline constexpr std::array<PartSpec, 4> sources { {
    { "complex", 3, 3, 4, 0, false, false, true, false, { {
        { { { 0.285419852908, 0.122, false, 0 }, { 0.516992500144, 0.2, false, 0 }, { 0.0, 0.5, false, 0 }, { 0.0, 0.5, false, 0 } } },
        { { { 0.285419852908, 0.122, false, 0 }, { 0.516992500144, 0.2, false, 0 }, { 0.5, 0.5, false, 1 }, { 0.0, 0.5, false, 0 } } },
        { { { 0.285419852908, 0.122, false, 0 }, { 0.516992500144, 0.2, false, 0 }, { 0.5, 0.5, false, 1 }, { 0.0, 0.5, false, 0 } } },
        {},
        {},
        {},
        {},
        {} } } },
    { "tones", 1, 1, 4, 0, false, false, true, false, { {
        { { { 0.285419852908, 0.122, false, 0 }, { 0.292481250361, 0.25, false, 0 }, { 0.473197445438, 0.3, false, 0 }, { 0.0, 0.5, false, 0 } } },
        {},
        {},
        {},
        {},
        {},
        {},
        {} } } },
    { "voice", 8, 8, 4, 0, false, false, false, false, { {
        { { { 0.494558057434, 0.122, false, 0 }, { 0.53, 0.5, false, 0 }, { 0.7, 0.5, false, 0 }, { 0.45, 0.5, false, 0 } } },
        { { { 0.494558057434, 0.122, false, 0 }, { 0.45, 0.5, false, 1 }, { 0.35, 0.5, false, 1 }, { 0.45, 0.5, false, 0 } } },
        { { { 0.494558057434, 0.122, false, 0 }, { 0.4, 0.5, false, 2 }, { 0.3, 0.5, false, 2 }, { 0.45, 0.5, false, 0 } } },
        { { { 0.494558057434, 0.122, false, 0 }, { 0.5, 0.5, false, 3 }, { 0.35, 0.5, false, 3 }, { 0.45, 0.5, false, 0 } } },
        { { { 0.494558057434, 0.122, false, 0 }, { 0.2, 0.5, false, 4 }, { 0.5, 0.5, false, 4 }, { 0.45, 0.5, false, 0 } } },
        { { { 0.494558057434, 0.122, false, 0 }, { 0.15, 0.5, false, 5 }, { 0.4, 0.5, false, 5 }, { 0.45, 0.5, false, 0 } } },
        { { { 0.494558057434, 0.122, false, 0 }, { 0.3, 0.5, false, 6 }, { 0.5, 0.5, false, 6 }, { 0.45, 0.5, false, 0 } } },
        { { { 0.494558057434, 0.122, false, 0 }, { 0.3, 0.5, false, 7 }, { 0.3, 0.5, false, 7 }, { 0.45, 0.5, false, 0 } } } } } },
    { "input", 1, 1, 4, 0, false, false, false, false, { {
        { { { 0.5, 0.5, false, 0 }, { 0.5, 0.5, false, 0 }, { 0.5, 0.5, false, 0 }, { 0.5, 0.5, false, 0 } } },
        {},
        {},
        {},
        {},
        {},
        {},
        {} } } } } };
inline constexpr std::array<PartSpec, 7> effects { {
    { "wash", 3, 1, 4, 0, false, false, false, false, { {
        { { { 0.55, 0.5, false, 0 }, { 0.6, 0.5, false, 0 }, { 0.5, 0.5, false, 0 }, { 0.3, 0.5, false, 0 } } },
        {},
        {},
        {},
        {},
        {},
        {},
        {} } } },
    { "spring", 1, 1, 4, 96, false, false, false, false, { {
        { { { 0.0, 0.5, false, 0 }, { 0.5, 0.5, false, 0 }, { 1.0, 0.5, false, 0 }, { 0.0, 0.5, false, 0 } } },
        {},
        {},
        {},
        {},
        {},
        {},
        {} } } },
    { "whalesong", 2, 1, 4, 48, false, false, false, false, { {
        { { { 0.551070837925, 0.3, false, 0 }, { 0.25, 0.5, false, 0 }, { 0.0, 0.5, false, 0 }, { 0.0, 0.5, false, 0 } } },
        {},
        {},
        {},
        {},
        {},
        {},
        {} } } },
    { "grains", 2, 1, 4, 0, false, false, false, false, { {
        { { { 0.6, 0.5, false, 0 }, { 0.5, 0.5, false, 0 }, { 0.25, 0.5, false, 0 }, { 0.8, 0.5, false, 0 } } },
        {},
        {},
        {},
        {},
        {},
        {},
        {} } } },
    { "echo", 2, 2, 4, 0, false, false, false, false, { {
        { { { 0.598629649015, 0.144, false, 0 }, { 0.8, 0.5, false, 0 }, { 0.0, 0.5, false, 0 }, { 0.35, 0.5, false, 0 } } },
        { { { 0.6875, 0.144, true, 1 }, { 0.8, 0.5, false, 0 }, { 0.0, 0.5, false, 0 }, { 0.35, 0.5, false, 0 } } },
        {},
        {},
        {},
        {},
        {},
        {} } } },
    { "heat", 4, 1, 4, 48, false, false, false, false, { {
        { { { 0.5, 0.5, false, 0 }, { 0.5, 0.5, false, 0 }, { 0.0, 0.5, false, 0 }, { 0.5, 0.5, false, 0 } } },
        {},
        {},
        {},
        {},
        {},
        {},
        {} } } },
    { "empty", 1, 1, 0, 0, false, false, false, false, { {
        { { { 0.0, 0.0, false, 0 }, { 0.0, 0.0, false, 0 }, { 0.0, 0.0, false, 0 }, { 0.0, 0.0, false, 0 } } },
        {},
        {},
        {},
        {},
        {},
        {},
        {} } } } } };
inline constexpr std::array<PartSpec, 5> movers { {
    { "lfo", 4, 2, 4, 0, false, false, false, true, { {
        { { { 0.36928031368, 0.222819524707, false, 0 }, { 0.5, 0.5, false, 0 }, { 0.5, 0.5, false, 0 }, { 1.0, 0.5, false, 0 } } },
        { { { 0.208333333333, 0.0, true, 1 }, { 0.5, 0.5, false, 0 }, { 0.5, 0.5, false, 0 }, { 1.0, 0.5, false, 0 } } },
        {},
        {},
        {},
        {},
        {},
        {} } } },
    { "envelope", 3, 1, 4, 0, true, false, false, false, { {
        { { { 0.645926964747, 0.5, false, 0 }, { 0.767497552677, 0.5, false, 0 }, { 0.5, 0.5, false, 0 }, { 1.0, 0.5, false, 0 } } },
        {},
        {},
        {},
        {},
        {},
        {},
        {} } } },
    { "drift", 1, 1, 4, 0, false, false, false, false, { {
        { { { 0.5, 0.3, false, 0 }, { 0.0, 0.5, false, 0 }, { 0.0, 0.5, false, 0 }, { 1.0, 0.5, false, 0 } } },
        {},
        {},
        {},
        {},
        {},
        {},
        {} } } },
    { "follower", 3, 1, 4, 0, true, false, false, false, { {
        { { { 0.232502447323, 0.5, false, 0 }, { 0.575936754037, 0.5, false, 0 }, { 0.5, 0.5, false, 0 }, { 1.0, 0.5, false, 0 } } },
        {},
        {},
        {},
        {},
        {},
        {},
        {} } } },
    { "melody", 2, 1, 4, 0, true, true, false, false, { {
        { { { 0.5, 0.5, false, 0 }, { 0.0, 0.5, false, 0 }, { 0.0, 0.5, false, 0 }, { 0.125, 0.5, false, 0 } } },
        {},
        {},
        {},
        {},
        {},
        {},
        {} } } } } };
}
