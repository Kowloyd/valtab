#pragma once
#include "../Core/Processor.h"

/** Offline, seed-deterministic sound generation. Same seed + settings + source sound = same result on every machine. */
namespace Generator
{
enum Module
{
    waveMutation,
    spectral,
    texture,
    evolution,
    cinematic,
    relatedPreset
};
extern const juce::StringArray moduleNames, cinematicNames;
struct Settings
{
    int module = relatedPreset, category = 0;
    uint32_t seed = 1;
    float variation = 0.35f, intensity = 0.5f, complexity = 0.5f, evolution = 0.5f, spectralDensity = 0.5f, textureDensity = 0.5f,
          cinematic = 0.6f;
    int tableSlot = 0;
};
/** sourceTable may be null. Runs on the worker thread. */
std::vector<Variation> generate (const Snapshot& source, const Wavetable::Frames* sourceTable, const Settings&, int count = 8);
} // namespace Generator
