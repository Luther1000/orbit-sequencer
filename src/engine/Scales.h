#pragma once
#include <cstdint>

namespace orbit
{
struct ScaleDef { const char* name; uint16_t mask; }; // bit n = semitone n above root

inline const ScaleDef* scaleTable (int& count)
{
    static const ScaleDef scales[] = {
        { "off",            0x0FFF },
        { "major",          0b101010110101 },
        { "minor",          0b010110101101 },
        { "harm minor",     0b100110101101 },
        { "mel minor",      0b101010101101 },
        { "dorian",         0b011010101101 },
        { "phrygian",       0b010110101011 },
        { "lydian",         0b101011010101 },
        { "mixolydian",     0b011010110101 },
        { "locrian",        0b010101101011 },
        { "maj pentatonic", 0b001010010101 },
        { "min pentatonic", 0b010010101001 },
        { "minor blues",    0b010011101001 },
        { "whole tone",     0b010101010101 },
        { "chromatic",      0x0FFF },
        { "major blues",    0b001010011101 },
    };
    count = (int) (sizeof (scales) / sizeof (scales[0]));
    return scales;
}

inline int numScales() { int c; scaleTable (c); return c; }
inline const char* scaleName (int i) { int c; auto* s = scaleTable (c); return (i >= 0 && i < c) ? s[i].name : "?"; }

// Force a note into scale: nearest in-scale note, ties resolved downwards.
inline int forceToScale (int note, int root, int scaleIndex)
{
    int c; auto* s = scaleTable (c);
    if (scaleIndex <= 0 || scaleIndex >= c) return note;
    auto mask = s[scaleIndex].mask;
    auto inScale = [&] (int n) { int deg = ((n - root) % 12 + 12) % 12; return (mask >> deg) & 1; };
    if (inScale (note)) return note;
    for (int d = 1; d < 12; ++d)
    {
        if (note - d >= 0 && inScale (note - d)) return note - d;
        if (note + d <= 127 && inScale (note + d)) return note + d;
    }
    return note;
}

inline const char* noteNameOnly (int pc)
{
    static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return n[((pc % 12) + 12) % 12];
}
} // namespace orbit
