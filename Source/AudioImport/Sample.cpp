#include "Sample.h"
#include "../Core/Params.h"

std::unique_ptr<Sample> Sample::make (const juce::AudioBuffer<float>& b, double sr, juce::String nm, float root)
{
    auto s = std::make_unique<Sample>();
    const int n = b.getNumSamples();
    s->length = n;
    s->sampleRate = sr;
    s->name = nm;
    s->rootHz = root;
    s->audio.setSize (2, n + 4);
    s->audio.clear();
    float pk = 1e-6f;
    for (int c = 0; c < b.getNumChannels(); ++c)
        pk = std::max (pk, b.getMagnitude (c, 0, n));
    for (int c = 0; c < 2; ++c)
        s->audio.addFrom (c, 0, b, std::min (c, b.getNumChannels() - 1), 0, n, 0.9f / pk);
    s->peaks.assign (512, 0.0f);
    for (int i = 0; i < n; ++i)
    {
        auto& p = s->peaks[(size_t)((juce::int64)i * 512 / n)];
        p = std::max (p, std::fabs (s->audio.getSample (0, i)));
    }
    return s;
}

std::unique_ptr<Sample> Sample::factory (int idx)
{
    const double sr = 44100;
    const float secs = 4.0f, dt = 1.0f / (float)sr, f0 = 130.8128f;
    const int n = (int)(secs * sr);
    juce::AudioBuffer<float> b (2, n);
    b.clear();
    Rng r ((uint32_t)idx * 71 + 5);
    float* ch[2] = { b.getWritePointer (0), b.getWritePointer (1) };
    auto partial = [&] (float hz, float amp, float decay, float vib, float pan)
    {
        double ph = r.uni();
        const float vr = 3 + 3 * r.uni(), vp = r.uni(), gl = std::sqrt (0.5f * (1 - pan)), gr = std::sqrt (0.5f * (1 + pan));
        for (int i = 0; i < n; ++i)
        {
            const float t = i * dt;
            ph += hz * (1 + vib * sin01 (vr * t + vp)) * dt;
            ph -= std::floor (ph);
            const float v = amp * std::exp (-t * decay) * sin01 ((float)ph);
            ch[0][i] += v * gl;
            ch[1][i] += v * gr;
        }
    };
    auto resNoise = [&] (int c, float hz, float bw, float amp, auto&& env) // two-pole resonator on white noise
    {
        const float q = std::exp (-kPi * bw * dt), a1 = 2 * q * std::cos (kTwoPi * hz * dt), a2 = -q * q, g = amp * (1 - q);
        float y1 = 0, y2 = 0;
        for (int i = 0; i < n; ++i)
        {
            const float y = r.bi() * env (i * dt) + a1 * y1 + a2 * y2;
            y2 = y1;
            y1 = y;
            ch[c][i] += y * g;
        }
    };
    switch (idx)
    {
    case 0:
        for (int c = 0; c < 2; ++c)
        {
            int k = 0;
            for (float f : { 420.0f, 780.0f, 1300.0f, 2600.0f })
            {
                const float w = 0.13f + 0.05f * k++;
                resNoise (c, f, 60 + f * 0.05f, 6, [w] (float t) { return 0.6f + 0.4f * std::sin (kTwoPi * w * t); });
            }
        }
        for (int h = 1; h < 9; ++h)
            partial (f0 * h, 0.25f / h, 0, 0.004f, r.bi() * 0.6f);
        break;
    case 1:
        for (float m : { 1.0f, 2.76f, 5.40f, 8.93f, 13.34f, 18.64f, 3.21f, 6.7f })
            partial (f0 * m, 0.6f / std::sqrt (m), 0.5f + m * 0.22f, 0.0004f, r.bi());
        break;
    case 2:
        for (int h = 1; h < 26; ++h)
            partial (f0 * h * (1 + 0.00025f * h * h), (0.4f + 0.6f * std::fabs (std::sin (h * 0.9f))) / h, 0, 0.003f,
                     r.bi() * 0.4f);
        for (int c = 0; c < 2; ++c)
            resNoise (c, 1900, 700, 1.2f, [] (float t) { return 0.5f + 0.5f * std::sin (kTwoPi * 5.3f * t); });
        break;
    case 3:
        for (int k = 0; k < 140; ++k)
        {
            const int at = r.below (n - 9000);
            const float f = f0 * 8 * std::exp2 (r.below (24) / 12.0f), pan = r.bi(), a = 0.1f + 0.5f * r.uni(),
                        d = 18 + 40 * r.uni();
            for (int i = 0; i < 9000; ++i)
            {
                const float v = a * std::exp (-i * dt * d) * sin01 (f * i * dt);
                ch[0][at + i] += v * (1 - pan) * 0.5f;
                ch[1][at + i] += v * (1 + pan) * 0.5f;
            }
        }
        for (int c = 0; c < 2; ++c)
            resNoise (c, 5200, 3000, 0.25f, [] (float) { return 1.0f; });
        break;
    case 4:
        for (int h = 1; h < 18; ++h)
            partial (f0 * h * std::sqrt (1 + 0.0006f * h * h), 1.0f / (h * std::sqrt ((float)h)), 0.35f + 0.18f * h, 0.0025f,
                     r.bi() * 0.3f);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
                ch[c][i] = softclip (ch[c][i] * 1.4f) + 0.004f * r.bi();
        break;
    default:
        for (int c = 0; c < 2; ++c)
            for (float f : { 55.0f, 131.0f, 196.0f, 392.0f, 1040.0f })
            {
                const float ph = r.uni() * 6;
                resNoise (c, f, 8 + f * 0.03f, 9 * std::sqrt (55 / f),
                          [f, ph] (float t) { return 0.4f + 0.6f * std::pow (std::sin (0.4f * t + ph + f), 2.0f); });
            }
        break;
    }
    const int fade = 300;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < fade; ++i)
        {
            ch[c][i] *= i / (float)fade;
            ch[c][n - 1 - i] *= i / (float)fade;
        }
    return make (b, sr, P::sampleNames[idx], f0);
}
