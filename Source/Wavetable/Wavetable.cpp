#include "Wavetable.h"
using Cx = std::complex<float>;

static void realFFT (juce::dsp::FFT& fft, std::vector<float>& buf, const float* in, int n)
{
    std::fill (buf.begin(), buf.end(), 0.0f);
    std::copy (in, in + n, buf.begin());
    fft.performRealOnlyForwardTransform (buf.data(), true);
}

std::unique_ptr<Wavetable> Wavetable::build (Frames fr, juce::String nm, bool normalise)
{
    auto w = std::make_unique<Wavetable>();
    if (fr.empty())
        fr.push_back (std::vector<float> ((size_t)kLen, 0.0f));
    if (fr.size() > 256)
        fr.resize (256);
    const int nf = w->numFrames = (int)fr.size();
    w->name = nm;
    int total = 0;
    for (int m = 0; m < kLevels; ++m)
    {
        w->offsets[m] = total;
        total += levelLen (m) * nf;
    }
    w->data.assign ((size_t)total, 0.0f);

    juce::dsp::FFT fwd (11);
    std::vector<std::unique_ptr<juce::dsp::FFT>> inv;
    for (int m = 0; m < kLevels; ++m)
        inv.push_back (std::make_unique<juce::dsp::FFT> (juce::roundToInt (std::log2 (levelLen (m)))));
    std::vector<float> spec ((size_t)kLen * 2), buf ((size_t)kLen * 2);

    for (int f = 0; f < nf; ++f)
    {
        auto& src = fr[(size_t)f];
        src.resize ((size_t)kLen, 0.0f);
        for (auto& x : src)
            if (! std::isfinite (x))
                x = 0;
        realFFT (fwd, spec, src.data(), kLen);
        auto* c = reinterpret_cast<Cx*> (spec.data());
        c[0] = 0;
        c[1024] = 0; // DC removal
        for (int m = kLevels - 1; m >= 0; --m)
        {
            const int len = levelLen (m), top = std::min (1024 >> m, 1023);
            std::fill (buf.begin(), buf.end(), 0.0f);
            auto* b = reinterpret_cast<Cx*> (buf.data());
            const float scale = (float)len / (float)kLen;
            for (int h = 1; h <= top; ++h)
                b[h] = c[h] * scale;
            inv[(size_t)m]->performRealOnlyInverseTransform (buf.data());
            std::copy (buf.begin(), buf.begin() + len, w->data.begin() + w->offsets[m] + f * len);
        }
        std::copy_n (w->data.begin() + w->offsets[0] + f * kLen, kLen, src.begin());
        if (normalise)
        {
            float pk = 0, e = 0;
            for (float x : src)
            {
                pk = std::max (pk, std::fabs (x));
                e += x * x;
            }
            const float rms = std::sqrt (e / kLen);
            const float g = pk > 1e-5f ? std::min (1.0f / pk, 0.5f / std::max (rms, 1e-5f)) : 0.0f; // even loudness across frames
            for (auto& x : src)
                x *= g;
            for (int m = 0; m < kLevels; ++m)
            {
                float* d = w->data.data() + w->offsets[m] + f * levelLen (m);
                for (int i = 0; i < levelLen (m); ++i)
                    d[i] *= g;
            }
        }
    }
    w->source = std::move (fr);
    return w;
}

Wavetable::Frames Wavetable::factory (int idx)
{
    const int N = kFactoryFrames, L = kLen;
    Frames out ((size_t)N, std::vector<float> ((size_t)L));
    juce::dsp::FFT fft (11);
    std::vector<float> buf ((size_t)L * 2);
    // Frame from harmonic amplitudes/phases (fast path for spectrally defined tables).
    auto fromSpec = [&] (std::vector<float>& dst, auto&& amp, auto&& ph)
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        auto* c = reinterpret_cast<Cx*> (buf.data());
        for (int h = 1; h < 1023; ++h)
        {
            const float a = amp (h);
            if (a != 0)
                c[h] = std::polar (a * L * 0.5f, ph (h) - kPi * 0.5f);
        }
        fft.performRealOnlyInverseTransform (buf.data());
        std::copy_n (buf.begin(), L, dst.begin());
    };
    auto zero = [] (int)
    {
        return 0.0f;
    };
    for (int f = 0; f < N; ++f)
    {
        auto& d = out[(size_t)f];
        const float t = (float)f / (float)(N - 1);
        auto time = [&] (auto&& fn)
        {
            for (int i = 0; i < L; ++i)
                d[(size_t)i] = fn ((float)i / (float)L);
        };
        switch (idx)
        {
        case 0:
            time ([&] (float x) { // sine > triangle > saw > square
                const float s = std::sin (kTwoPi * x), tr = 1 - 4 * std::fabs (wrap01 (x + 0.25f) - 0.5f),
                            sw = 1 - 2 * wrap01 (x), sq = x < 0.5f ? 1.0f : -1.0f;
                const float p = t * 3;
                return p < 1 ? lerp (s, tr, p) : p < 2 ? lerp (tr, sw, p - 1) : lerp (sw, sq, p - 2);
            });
            break;
        case 1:
            time ([&] (float x) { return x < lerp (0.5f, 0.03f, t) ? 1.0f : -1.0f; });
            break;
        case 2:
            fromSpec (
                d,
                [&] (int h)
                {
                    const float c = 1 + t * 40, q = (h - c) / (1.5f + c * 0.12f);
                    return std::exp (-q * q) + (h == 1 ? 0.4f : 0);
                },
                zero);
            break;
        case 3:
        {
            static const float V[5][3] = {
                { 800, 1150, 2900 }, { 400, 1600, 2700 }, { 350, 2300, 3000 }, { 450, 800, 2830 }, { 325, 700, 2530 }
            };
            const float p = t * 3.999f;
            const int v = (int)p;
            const float q = p - v;
            fromSpec (
                d,
                [&] (int h)
                {
                    float a = 0;
                    for (int k = 0; k < 3; ++k)
                    {
                        const float fc = lerp (V[v][k], V[v + 1][k], q) / 110.0f, bw = (60 + 40 * k) / 110.0f, z = (h - fc) / bw;
                        a += (1.0f - 0.3f * k) / (1 + z * z);
                    }
                    return a / std::sqrt ((float)h);
                },
                zero);
            break;
        }
        case 4:
            time (
                [&] (float x)
                { return std::sin (kTwoPi * x + t * 6 * std::sin (kTwoPi * 7 * x) * 0.7f + t * 2 * std::sin (kTwoPi * 3 * x)); });
            break;
        case 5:
            time (
                [&] (float x)
                {
                    const float s = 1 + t * 7;
                    return (1 - 2 * wrap01 (x * s)) * (1 - 0.6f * x * t);
                });
            break;
        case 6:
            fromSpec (
                d,
                [&] (int h)
                {
                    float a = 0;
                    for (int k = 0; k < 9; ++k)
                    {
                        const float fc = std::pow (1.0f + k, 1.0f + 0.9f * t) * (1 + 0.37f * t * (k % 3)), z = h - fc;
                        a += std::exp (-z * z * 1.5f) / (1 + 0.35f * k);
                    }
                    return a;
                },
                [&] (int h) { return hash01 ((uint32_t)h, 3) * kTwoPi * t; });
            break;
        case 7:
            fromSpec (
                d,
                [&] (int h)
                {
                    const float z = std::log2 ((float)h) - t * 8;
                    return std::exp (-z * z * 1.2f) * (0.2f + hash01 ((uint32_t)h, 11)) / std::sqrt ((float)h);
                },
                [] (int h) { return hash01 ((uint32_t)h, 12) * kTwoPi; });
            break;
        case 8:
            time (
                [&] (float x)
                {
                    const float n = 1 + t * 15;
                    const int k = (int)n;
                    auto T = [&] (int o)
                    {
                        return std::cos (o * std::acos (0.98f * std::sin (kTwoPi * x)));
                    };
                    return lerp (T (k), T (k + 1), n - k) + 0.4f * std::sin (kTwoPi * x);
                });
            break;
        case 9:
            fromSpec (
                d,
                [&] (int h)
                {
                    static const int H[9] = { 1, 2, 3, 4, 6, 8, 10, 12, 16 };
                    for (int k = 0; k < 9; ++k)
                        if (H[k] == h)
                        {
                            const float z = k - t * 8;
                            return std::exp (-z * z * 0.12f) + (k == 0 ? 0.5f : 0.0f);
                        }
                    return 0.0f;
                },
                zero);
            break;
        case 10:
            time (
                [&] (float x)
                {
                    float s = 0, a = 1;
                    float o = 1;
                    const float g = 0.25f + 0.6f * t;
                    for (int k = 0; k < 9; ++k)
                    {
                        s += a * std::sin (kTwoPi * o * x);
                        a *= g;
                        o *= 2;
                        if (k & 1)
                            o += 1;
                    }
                    return s;
                });
            break;
        case 11:
            time (
                [&] (float x)
                {
                    const int a = (int)(x * 256), b = (int)(t * 255);
                    return (float)((a ^ b) & 255) / 127.5f - 1.0f;
                });
            break;
        case 12:
            fromSpec (
                d,
                [&] (int h)
                {
                    const float body = 1 / (1 + std::pow ((h - 3.0f) / 3, 2.0f)) + 0.7f / (1 + std::pow ((h - 9.0f) / 4, 2.0f)) +
                                       0.5f / (1 + std::pow ((h - 24.0f) / 7, 2.0f));
                    return std::fabs (std::sin (kPi * h * (0.08f + 0.35f * t))) / (float)h * (0.4f + body * 1.6f);
                },
                [] (int h) { return h * h * 0.01f; });
            break;
        default:
        {
            const int seed = 77;
            time (
                [&] (float x)
                {
                    float s = 0;
                    for (int k = 0; k < 7; ++k)
                    {
                        const float h = std::floor (1 + hash01 ((uint32_t)k, (uint32_t)seed) * 14);
                        s += std::sin (kTwoPi * (h * x + t * (hash01 ((uint32_t)k, 5) * 4 - 2)) +
                                       2 * t * std::sin (kTwoPi * x * (k + 1))) /
                             (1 + 0.5f * k);
                    }
                    return s;
                });
            break;
        }
        }
    }
    return out;
}

namespace WaveImport
{
double detectPitch (const float* x, int n, double sr)
{
    const int minLag = std::max (2, (int)(sr / 2000)), maxLag = std::min (n / 2, (int)(sr / 30));
    if (maxLag <= minLag)
        return 0;
    std::vector<float> nac ((size_t)maxLag + 2, 0.0f);
    const int win = std::min (n - maxLag, maxLag * 2);
    float best = 0;
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        double a = 0, b = 0, c = 0;
        for (int i = 0; i < win; ++i)
        {
            a += x[i] * x[i + lag];
            b += x[i] * x[i];
            c += x[i + lag] * x[i + lag];
        }
        nac[(size_t)lag] = (float)(a / std::sqrt (b * c + 1e-12));
        best = std::max (best, nac[(size_t)lag]);
    }
    if (best < 0.6f)
        return 0;
    bool dipped = false; // ignore the lobe around zero lag
    for (int lag = minLag; lag < maxLag; ++lag)
    {
        const float c = nac[(size_t)lag], p = nac[(size_t)lag - 1], q = nac[(size_t)lag + 1];
        dipped = dipped || c < best * 0.8f;
        if (dipped && c > best * 0.92f && c >= p && c >= q)
        {
            const float den = p - 2 * c + q;
            const float off = std::fabs (den) > 1e-9f ? 0.5f * (p - q) / den : 0;
            return sr / (lag + off);
        }
    }
    return 0;
}

static std::vector<float> resampleCycle (const float* x, int n, double start, double len)
{
    std::vector<float> d ((size_t)Wavetable::kLen);
    for (int i = 0; i < Wavetable::kLen; ++i)
    {
        const double p = start + len * i / Wavetable::kLen;
        const int k = (int)p;
        const float f = (float)(p - k);
        auto at = [&] (int j)
        {
            return x[clampv (j, 0, n - 1)];
        };
        const float a = at (k - 1), b = at (k), c = at (k + 1), e = at (k + 2);
        d[(size_t)i] = b + 0.5f * f * (c - a + f * (2 * a - 5 * b + 4 * c - e + f * (3 * (b - c) + e - a)));
    }
    return d;
}
// Rotates the cycle so that the fundamental starts at phase zero: keeps neighbouring frames coherent when interpolated.
static void phaseAlign (std::vector<float>& d)
{
    float s = 0, c = 0;
    const int L = (int)d.size();
    for (int i = 0; i < L; ++i)
    {
        s += d[(size_t)i] * std::sin (kTwoPi * i / L);
        c += d[(size_t)i] * std::cos (kTwoPi * i / L);
    }
    const float ph = std::atan2 (c, s) / kTwoPi; // x ~ sin(2pi(t + ph))
    std::rotate (d.begin(), d.begin() + ((int)std::lround ((1 - ph) * L) % L + L) % L, d.end());
}
static void seamless (std::vector<float>& d) // removes the wrap-around step
{
    const float j = d.back() - d.front();
    const int L = (int)d.size();
    for (int i = 0; i < L; ++i)
        d[(size_t)i] -= j * ((float)i / (L - 1) - 0.5f);
}

Wavetable::Frames convert (const juce::AudioBuffer<float>& b, double sr, Method m, int maxFrames)
{
    const int n = b.getNumSamples(), L = Wavetable::kLen;
    Wavetable::Frames out;
    if (n < 64)
        return out;
    std::vector<float> x ((size_t)n, 0.0f);
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < n; ++i)
            x[(size_t)i] += b.getSample (c, i) / b.getNumChannels();
    if (m == Method::windows)
    {
        const double cyc = std::min (n, L);
        const int frames = juce::jlimit (1, maxFrames, (int)(n / cyc));
        for (int f = 0; f < frames; ++f)
        {
            auto d = resampleCycle (x.data(), n, frames > 1 ? (n - cyc) * f / (frames - 1) : 0, cyc);
            if (n % L != 0)
                seamless (d);
            out.push_back (std::move (d));
        }
        return out;
    }
    const int chunk = std::min (n, (int)(sr * 0.12)), mid = std::max (0, n / 3 - chunk / 2);
    double f0 = detectPitch (x.data() + mid, std::min (chunk, n - mid), sr);
    if (f0 <= 0)
        f0 = sr / L;
    if (m == Method::spectral)
    {
        // Harmonic resynthesis: amplitudes sampled from an STFT, phases fixed, so noisy material turns into clean frames.
        const int order = 12, W = 1 << order;
        juce::dsp::FFT fft (order), inv (11);
        std::vector<float> s ((size_t)W * 2), y ((size_t)L * 2);
        const int frames = juce::jlimit (1, std::min (maxFrames, 128), n / 512);
        for (int f = 0; f < frames; ++f)
        {
            const int at = frames > 1 ? (int)((double)std::max (0, n - W) * f / (frames - 1)) : 0;
            std::fill (s.begin(), s.end(), 0.0f);
            for (int i = 0; i < W && at + i < n; ++i)
                s[(size_t)i] = x[(size_t)(at + i)] * (0.5f - 0.5f * std::cos (kTwoPi * i / W));
            fft.performRealOnlyForwardTransform (s.data(), true);
            auto* c = reinterpret_cast<Cx*> (s.data());
            std::fill (y.begin(), y.end(), 0.0f);
            auto* o = reinterpret_cast<Cx*> (y.data());
            for (int h = 1; h < 1024; ++h)
            {
                const double bin = h * f0 * W / sr;
                if (bin > W / 2 - 2)
                    break;
                const int k = (int)(bin + 0.5);
                const float a = std::max ({ std::abs (c[k - (k > 0)]), std::abs (c[k]), std::abs (c[k + 1]) });
                o[h] = std::polar (a, hash01 ((uint32_t)h, 9) * kTwoPi);
            }
            inv.performRealOnlyInverseTransform (y.data());
            out.emplace_back (y.begin(), y.begin() + L);
        }
        return out;
    }
    const double cyc = sr / f0;
    const int total = std::max (1, (int)(n / cyc) - 1), frames = std::min (maxFrames, total);
    for (int f = 0; f < frames; ++f)
    {
        auto d = resampleCycle (x.data(), n, cyc * std::floor ((double)f * total / frames), cyc);
        seamless (d);
        phaseAlign (d);
        out.push_back (std::move (d));
    }
    return out;
}

std::array<float, 64> partials (const juce::AudioBuffer<float>& b, double sr, float pos)
{
    std::array<float, 64> r {};
    const int order = 13, W = 1 << order, n = b.getNumSamples();
    if (n < 64)
        return r;
    juce::dsp::FFT fft (order);
    std::vector<float> s ((size_t)W * 2, 0.0f);
    const int at = (int)(std::max (0, n - W) * juce::jlimit (0.0f, 1.0f, pos));
    for (int i = 0; i < W && at + i < n; ++i)
        s[(size_t)i] = b.getSample (0, at + i);
    double f0 = detectPitch (s.data(), std::min (W, n - at), sr);
    if (f0 <= 0)
        f0 = 110;
    for (int i = 0; i < W; ++i)
        s[(size_t)i] *= 0.5f - 0.5f * std::cos (kTwoPi * i / W);
    fft.performRealOnlyForwardTransform (s.data(), true);
    auto* c = reinterpret_cast<Cx*> (s.data());
    float pk = 1e-9f;
    for (int h = 1; h <= 64; ++h)
    {
        const int k = (int)(h * f0 * W / sr + 0.5);
        if (k > W / 2 - 3)
            break;
        for (int j = -2; j <= 2; ++j)
            r[(size_t)h - 1] = std::max (r[(size_t)h - 1], std::abs (c[std::max (0, k + j)]));
        pk = std::max (pk, r[(size_t)h - 1]);
    }
    for (auto& v : r)
        v = std::pow (v / pk, 0.6f);
    return r;
}

bool saveWav (const Wavetable& w, const juce::File& f)
{
    f.deleteFile();
    f.getParentDirectory().createDirectory();
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
    if (os == nullptr)
        return false;
    juce::WavAudioFormat wav;
    auto wr = wav.createWriterFor (
        os,
        juce::AudioFormatWriterOptions {}.withSampleRate (44100).withNumChannels (1).withBitsPerSample (24).withMetadataValues (
            { { juce::WavAudioFormat::bwavDescription, "EWS wavetable 2048" },
              { juce::WavAudioFormat::bwavOriginator, "EWS-4" } }));
    if (wr == nullptr)
        return false;
    for (auto& fr : w.source)
    {
        const float* c[] = { fr.data() };
        if (! wr->writeFromFloatArrays (c, 1, Wavetable::kLen))
            return false;
    }
    return true;
}
bool isTableFile (const juce::File& f)
{
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (f.createInputStream().release(), true));
    return r != nullptr && r->lengthInSamples % Wavetable::kLen == 0 &&
           r->metadataValues.getValue (juce::WavAudioFormat::bwavDescription, {}).startsWith ("EWS wavetable");
}
bool loadAudio (const juce::File& f, juce::AudioBuffer<float>& b, double& sr, juce::String& err)
{
    if (! f.existsAsFile())
    {
        err = "Missing file: " + f.getFileName();
        return false;
    }
    juce::AudioFormatManager fm;
    fm.registerFormat (new juce::WavAudioFormat(), true);
    fm.registerFormat (new juce::AiffAudioFormat(), false);
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr)
    {
        err = "Not a readable WAV or AIFF: " + f.getFileName();
        return false;
    }
    const auto len = std::min (r->lengthInSamples, (juce::int64) (r->sampleRate * 120)); // two minutes is plenty for a source
    if (len < 64)
    {
        err = "File is too short: " + f.getFileName();
        return false;
    }
    b.setSize (juce::jlimit (1, 2, (int)r->numChannels), (int)len);
    sr = r->sampleRate;
    return r->read (&b, 0, (int)len, 0, true, true);
}
} // namespace WaveImport
