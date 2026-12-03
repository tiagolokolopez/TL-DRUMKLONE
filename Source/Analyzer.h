#pragma once
#include <JuceHeader.h>
#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace tl
{
enum PadType { Kick = 0, Snare, Clap, Hat, OpenHat, Tom, Perc, Cymbal, Other, NumTypes };

constexpr int kNumPads = 16;

inline const char* typeName (int t)
{
    static const char* n[NumTypes] = { "KICK", "SNARE", "CLAP", "HAT", "OPEN HAT", "TOM", "PERC", "CYMBAL", "SAMPLE" };
    return n[juce::jlimit (0, (int) NumTypes - 1, t)];
}

inline const char* typeShort (int t)
{
    static const char* n[NumTypes] = { "BD", "SD", "CP", "CH", "OH", "TM", "PC", "CY", "SM" };
    return n[juce::jlimit (0, (int) NumTypes - 1, t)];
}

// Salida separada (familia) a la que va cada tipo
inline int typeOutput (int t)
{
    switch (t)
    {
        case Kick:    return 0;
        case Snare:   return 1;
        case Clap:    return 2;
        case Hat:
        case OpenHat: return 3;
        case Tom:     return 4;
        case Perc:    return 5;
        case Cymbal:  return 6;
        default:      return 7;
    }
}

inline juce::Colour typeColour (int t)
{
    static const juce::uint32 c[NumTypes] = { 0xffff4d3a, 0xffffa31a, 0xffffd23f, 0xff4de0c8, 0xff3aa8ff,
                                              0xffb073ff, 0xffff6fb5, 0xff9be564, 0xffcccccc };
    return juce::Colour (c[juce::jlimit (0, (int) NumTypes - 1, t)]);
}

struct Sample
{
    juce::AudioBuffer<float> data;
    double sampleRate = 44100.0;
};

struct HitMark
{
    double position = 0.0; // 0..1 dentro del archivo
    int type = Other;
};

struct ClonedPad
{
    int type = Other;
    juce::String name;
    std::shared_ptr<const Sample> sample;
    int hits = 0;
};

struct AnalysisResult
{
    std::array<ClonedPad, kNumPads> pads;
    std::vector<HitMark> marks;
    std::vector<float> peaks;
    int hitCount = 0;
    int soundCount = 0;
    double seconds = 0.0;
};

struct Control
{
    std::function<bool()> cancelled;
    std::function<void (float)> progress;
};

// Devuelve false si se canceló. sensitivity: 0..1
bool analyse (const juce::AudioBuffer<float>& audio, double sampleRate, float sensitivity,
              const Control& control, AnalysisResult& out);
}
