#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "../Utilities/Dsp.h"

/*  A bank of single-cycle frames with one band-limited copy per octave.
    Level m keeps harmonics up to 1024 >> m, so playback picks the level whose top harmonic stays under Nyquist. */
class Wavetable
{
public:
    static constexpr int kLen = 2048, kLevels = 10;
    using Frames = std::vector<std::vector<float>>; // each inner vector has kLen samples

    static std::unique_ptr<Wavetable> build (Frames frames, juce::String name, bool normalise = true);
    static Frames factory (int index);
    static constexpr int kFactoryFrames = 256;

    int numFrames = 0;
    juce::String name;
    Frames source; // cleaned full-bandwidth frames for display, editing and export
    const float* level (int m) const { return data.data() + offsets[m]; }
    static int levelLen (int m)
    {
        return m < 4 ? kLen : std::max (256, kLen >> (m - 3));
    }                                    // 8+ points per top harmonic keeps cubic interpolation clean
    static int levelFor (float phaseInc) // cycles per sample
    {
        int m = 0;
        float top = 1024.0f * phaseInc;
        while (top > 0.5f && m < kLevels - 1)
        {
            top *= 0.5f;
            ++m;
        }
        return m;
    }

private:
    std::vector<float> data;
    int offsets[kLevels] = {};
};

/** Offline audio analysis. Runs on worker threads only. */
namespace WaveImport
{
enum class Method
{
    cycles,
    windows,
    spectral
};
/** Fundamental estimate from normalised autocorrelation; 0 if the material has no clear pitch. */
double detectPitch (const float* x, int n, double sampleRate);
Wavetable::Frames convert (const juce::AudioBuffer<float>&, double sampleRate, Method, int maxFrames = 256);
/** Averages the spectrum into 64 harmonic amplitudes (0..1) at a relative position in the file. */
std::array<float, 64> partials (const juce::AudioBuffer<float>&, double sampleRate, float position);
bool saveWav (const Wavetable&, const juce::File&);
bool loadAudio (const juce::File&, juce::AudioBuffer<float>&, double& sampleRate, juce::String& error);
/** A file made by saveWav (length is a multiple of 2048 and the name tag is present). */
bool isTableFile (const juce::File&);
} // namespace WaveImport
