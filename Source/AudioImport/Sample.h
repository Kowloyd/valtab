#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "../Utilities/Dsp.h"

struct Sample
{
    juce::AudioBuffer<float> audio; // always stereo, peak normalised, 4 guard samples at the end
    int length = 0;
    double sampleRate = 48000;
    float rootHz = 261.6256f;
    juce::String name;
    std::vector<float> peaks; // 512 display points
    static std::unique_ptr<Sample> make (const juce::AudioBuffer<float>&, double sr, juce::String name, float rootHz);
    /** Procedural source material, so the Texture engine makes sound without any external file. */
    static std::unique_ptr<Sample> factory (int index);
};
