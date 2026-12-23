#include "Fx.h"
static void panGainsLocal (float p, float& l, float& r)
{
    l = std::sqrt (0.5f * (1 - p));
    r = std::sqrt (0.5f * (1 + p));
}

std::unique_ptr<ImpulseResponse> ImpulseResponse::partition (std::vector<float> (&h)[2], int n)
{
    auto ir = std::make_unique<ImpulseResponse>();
    ir->parts = std::max (1, (n + B - 1) / B);
    juce::dsp::FFT fft (10);
    std::vector<float> buf (2048);
    double e[2] = {};
    for (int c = 0; c < 2; ++c)
    {
        h[c].resize ((size_t)ir->parts * B, 0.0f);
        for (float x : h[c])
            e[c] += (double)x * x;
    }
    const float g = 0.9f / (float)std::sqrt (std::max (e[0], e[1]) + 1e-12); // one gain for both sides keeps the stereo image
    for (int c = 0; c < 2; ++c)
    {
        ir->spec[c].resize ((size_t)ir->parts * (B + 1));
        for (int k = 0; k < ir->parts; ++k)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < B; ++i)
                buf[(size_t)i] = h[c][(size_t)(k * B + i)] * g;
            fft.performRealOnlyForwardTransform (buf.data(), true);
            auto* s = reinterpret_cast<std::complex<float>*> (buf.data());
            std::copy (s, s + B + 1, ir->spec[c].begin() + k * (B + 1));
        }
    }
    return ir;
}
std::unique_ptr<ImpulseResponse> ImpulseResponse::make (float length, float tone, float density, double sr)
{
    const int n = (int)(sr * (0.15f + length * length * 3.85f));
    std::vector<float> h[2];
    for (int c = 0; c < 2; ++c)
    {
        h[c].assign ((size_t)n, 0.0f);
        Rng r ((uint32_t)(c + 1) * 97);
        float lp = 0;
        const float decay = 6.9f / (float)n, sparse = std::pow (density, 3.0f);
        for (int i = 0; i < n; ++i)
        {
            const float t = (float)i / (float)n, x = r.uni() < 0.004f + sparse ? r.bi() : 0.0f,
                        k = clampv (0.03f + tone * (1 - 0.7f * t), 0.02f, 1.0f);
            lp += k * (x - lp);
            h[c][(size_t)i] = lp * std::exp (-(float)i * decay) * std::min (1.0f, (float)i / 200);
        }
    }
    return partition (h, n);
}
std::unique_ptr<ImpulseResponse> ImpulseResponse::fromAudio (const juce::AudioBuffer<float>& src, double fileRate, float length, float tone,
                                                              float width, double sr)
{
    const int inN = src.getNumSamples();
    const double ratio = fileRate / sr;
    const int full = std::min ((int)(inN / ratio), (int)(sr * 3.9)), n = std::max (64, (int)(full * (0.05f + 0.95f * length)));
    std::vector<float> h[2];
    for (int c = 0; c < 2; ++c)
    {
        h[c].assign ((size_t)n + 8, 0.0f);
        juce::LagrangeInterpolator li;
        li.process (ratio, src.getReadPointer (std::min (c, src.getNumChannels() - 1)), h[c].data(), n, inN, 0);
        h[c].resize ((size_t)n);
    }
    const float k = 1 - std::exp (-kTwoPi * std::min (500.0f * std::exp2 (tone * 5.4f), (float)sr * 0.45f) / (float)sr), fade = (float)n * 0.08f;
    float z[2] = {};
    for (int i = 0; i < n; ++i)
    {
        const float m = 0.5f * (h[0][(size_t)i] + h[1][(size_t)i]), sd = 0.5f * (h[0][(size_t)i] - h[1][(size_t)i]) * width * 2,
                    f = std::min (1.0f, (float)(n - i) / fade);
        float v[2] = { m + sd, m - sd };
        for (int c = 0; c < 2; ++c)
        {
            z[c] += (tone > 0.98f ? 1.0f : k) * (v[c] - z[c]);
            h[c][(size_t)i] = z[c] * f;
        }
    }
    return partition (h, n);
}
void FxSlot::prepare (double s, bool g)
{
    sr = (float)s;
    global = g;
    int m = 1;
    while (m < (int)(s * 2.1))
        m <<= 1;
    lmask = m - 1;
    for (auto& l : line)
        l.assign ((size_t)m, 0);
    m = 1;
    while (m < (int)(s * 0.17))
        m <<= 1;
    fmask = m - 1;
    for (auto& l : fdn)
        l.assign ((size_t)m, 0);
    os =
        std::make_unique<juce::dsp::Oversampling<float>> (2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true);
    os->initProcessing (kTick);
    if (global)
    {
        stft.prepare();
        for (auto& h : hist)
            h.assign ((size_t)64 * Stft::kBins, Cx());
        cfft = std::make_unique<juce::dsp::FFT> (10);
        const int maxParts = (int)(s * 4.0) / 512 + 2;
        for (auto& f : fdl)
            f.assign ((size_t)maxParts * 513, Cx());
        for (auto& x : cin)
            x.assign (1024, 0);
        for (auto& x : cout)
            x.assign (512, 0);
        cbuf.assign (2048 * 2, 0);
    }
    reset();
    lastType = -1;
}
void FxSlot::reset()
{
    for (auto& l : line)
        std::fill (l.begin(), l.end(), 0.0f);
    for (auto& l : fdn)
        std::fill (l.begin(), l.end(), 0.0f);
    std::fill (z, z + 16, 0.0f);
    std::fill (z2, z2 + 8, 0.0f);
    std::fill (&ap[0][0], &ap[0][0] + 24, 0.0f);
    dcX[0] = dcX[1] = dcY[0] = dcY[1] = 0;
    for (auto& g : gr)
        g.ph = 1;
    nextGr = 0;
    if (os)
        os->reset();
    dz = 0;
    if (global)
    {
        stft.reset();
        for (auto& h : hist)
            std::fill (h.begin(), h.end(), Cx());
        for (auto& f : fdl)
            std::fill (f.begin(), f.end(), Cx());
        for (auto& x : cin)
            std::fill (x.begin(), x.end(), 0.0f);
        for (auto& x : cout)
            std::fill (x.begin(), x.end(), 0.0f);
        cpos = cp = 0;
    }
}
void FxSlot::process (const FxShared& s, const float* p, const ImpulseResponse* ir, float* L, float* R, int n)
{
    const int want = p[P::FxOn] > 0.5f ? (int)p[P::FxType] : 0;
    if (want != lastType) // fade the old effect out, clear its memory, fade the new one in
    {
        if (lastType > 0 && fade > 0)
            fade = std::max (0.0f, fade - (float)n / (sr * 0.01f));
        else
        {
            if (lastType >= 0 || want > 0)
                reset();
            lastType = want;
            fade = 0;
            mixZ = p[P::FxMix];
            warm = 0;
        }
    }
    else
        fade = std::min (1.0f, fade + (float)n / (sr * 0.01f));
    const int t = lastType;
    if (t <= 0)
        return;
    const float a = p[P::Fx1], b = p[P::Fx2], c = p[P::Fx3];
    float dl[kTick], dr[kTick];
    std::copy (L, L + n, dl);
    std::copy (R, R + n, dr);
    if (t <= 4 || t == 7 || t == 8)
    {
        if (s.quality > 0 && t != 7 && n > 0)
        {
            float* io[2] = { L, R };
            juce::dsp::AudioBlock<float> blk (io, 2, (size_t)n);
            auto up = os->processSamplesUp (blk);
            const float keep = sr;
            sr *= 2;
            distort (t, a, b, c, up.getChannelPointer (0), up.getChannelPointer (1), n * 2);
            sr = keep;
            os->processSamplesDown (blk);
        }
        else
            distort (t, a, b, c, L, R, n);
    }
    else if (t == 14 || t == 15 || t == 16)
        reverb (t, a, b, c, L, R, n);
    else if (t == 17)
    {
        const float w = a * 2, bass = 1 - std::exp (-kTwoPi * (20 + c * 280) / sr), d = b * 0.02f * sr + 1;
        for (int i = 0; i < n; ++i)
        {
            wr (L[i], R[i]);
            const float r = b > 0.001f ? rd (1, d) : R[i], m = 0.5f * (L[i] + r);
            float sd = 0.5f * (L[i] - r) * w;
            z[0] += bass * (sd - z[0]);
            if (c > 0.01f)
                sd -= z[0];
            L[i] = m + sd;
            R[i] = m - sd;
        }
    }
    else if (t == 18 && global)
    {
        stft.process (L, R, n,
                      [&] (Cx* l, Cx* r)
                      {
                          constexpr int B = Stft::kBins;
                          Cx* x[2] = { l, r }; // low and high bins are delayed by different amounts (tilt)
                          for (int q = 0; q < 2; ++q)
                              for (int k = 0; k < B; ++k)
                              {
                                  const float f = std::log2 (1 + (float)k) / 10.0f;
                                  const int d = clampv ((int)(1 + a * 44 * (1 + (c - 0.5f) * 1.6f * (f - 0.5f) * 2)), 1, 62);
                                  const Cx y = hist[q][(size_t)(((hw - d) & 63) * B + k)];
                                  hist[q][(size_t)(hw * B + k)] = x[q][k] + y * (b * 0.93f);
                                  x[q][k] = y;
                              }
                          hw = (hw + 1) & 63;
                      });
    }
    else if (t == 19 && global)
    {
        if (ir != nullptr)
            convolve (*ir, L, R, n);
        else
        {
            std::fill (L, L + n, 0.0f);
            std::fill (R, R + n, 0.0f);
        }
    }
    else
        modDelay (t, a, b, c, L, R, n);
    const float m1 = p[P::FxMix], dm = (m1 - mixZ) / (float)n;
    float m = mixZ;
    mixZ = m1;
    // Time-based effects keep the dry level up to 50 % mix; everything else crossfades.
    const bool send = t == 12 || t == 13 || t == 14 || t == 15 || t == 16 || t == 18 || t == 19;
    for (int i = 0; i < n; ++i)
    {
        m += dm;
        const float w = (send ? std::min (1.0f, m * 2) : m) * fade, d = 1 - (send ? std::max (0.0f, m * 2 - 1) : m) * fade;
        L[i] = dl[i] * d + L[i] * w;
        R[i] = dr[i] * d + R[i] * w;
        if (! (std::fabs (L[i]) < 50))
            L[i] = 0;
        if (! (std::fabs (R[i]) < 50))
            R[i] = 0;
    }
}
void FxSlot::distort (int t, float a, float b, float c, float* L, float* R, int n)
{
    float* ch[2] = { L, R };
    const float lpf = 1 - std::exp (-kTwoPi * std::min (300 * std::exp2 (b * 6.2f), sr * 0.45f) / sr);
    const float lfoInc = 0.9f / sr;
    for (int q = 0; q < 2; ++q)
    {
        auto* x = ch[q];
        float &s1 = z[q], &s2 = z[q + 2], &s3 = z[q + 4], &s4 = z[q + 6];
        const float hp = 1 - kTwoPi * 8 / sr;
        float ph = lfoPh;
        for (int i = 0; i < n; ++i)
        {
            float y = x[i];
            switch (t)
            {
            case 1:
            {
                const float g = 1 + a * a * 60, bias = (c - 0.5f) * 0.9f;
                y = softclip (y * g + bias) - softclip (bias);
                y /= 1 + a * 1.2f;
                s1 += lpf * (y - s1);
                y = s1;
                break;
            }
            case 2:
            {
                const float l1 = 1 - std::exp (-kTwoPi * 220 / sr), l2 = 1 - std::exp (-kTwoPi * 2600 / sr);
                s1 += l1 * (y - s1);
                s2 += l2 * (y - s2);
                const float lo = s1, mi = s2 - s1, hi = y - s2;
                auto d = [] (float v, float g)
                {
                    const float k = 1 + g * g * 40;
                    return softclip (v * k) / std::sqrt (k);
                };
                y = d (lo, a) + d (mi, b) + d (hi, c);
                break;
            }
            case 3:
            {
                const float g = 1 + a * 7;
                y = y >= 0 ? softclip (y * g) : softclip (y * g * 0.8f) * 1.1f;
                s1 += lpf * (y - s1);
                y = s1 / (1 + a * 1.4f) * (0.4f + c * 1.2f);
                break;
            }
            case 4:
            {
                y = sin01 ((y * (0.25f + a * 2.5f)) + (b - 0.5f) * 0.25f);
                const float k = 1 - std::exp (-kTwoPi * 500 * std::exp2 (c * 5) / sr);
                s1 += k * (y - s1);
                y = s1 * 0.8f;
                break;
            }
            case 7:
            {
                const float bits = std::exp2 (1 + (1 - a) * 14), rate = std::exp2 (-b * 6.5f);
                s2 += rate * (1 + c * 0.8f * rng.bi());
                if (s2 >= 1 || s2 < 0)
                {
                    s2 = 0;
                    s1 = std::round (y * bits) / bits;
                }
                y = s1;
                break;
            }
            default:
            { // tape: wow through a short modulated delay, soft hysteresis-like saturation, head loss
                const float g = 1 + a * 4;
                s3 = lerp (s3, y, 0.85f);
                y = softclip (s3 * g + 0.12f * s4) / (0.6f + 0.4f * g);
                s4 = y;
                const float k = 1 - std::exp (-kTwoPi * 16000 * std::exp2 (-c * 4) / sr);
                s1 += k * (y - s1);
                y = s1;
                ph += lfoInc;
                if (ph >= 1)
                    ph -= 1;
                z2[q] = b * (0.5f + 0.5f * sin01 (ph));
                break;
            }
            }
            const float o = y - dcX[q] + hp * dcY[q];
            dcX[q] = y;
            dcY[q] = o;
            x[i] = o;
        }
        if (q == 1)
            lfoPh = ph;
    }
    if (t == 8)
        for (int i = 0; i < n; ++i)
        {
            wr (L[i], R[i]);
            const float d = 2 + (dz += 0.002f * (z2[0] * 0.004f * sr - dz));
            L[i] = rd (0, d);
            R[i] = rd (1, d * 1.02f);
        }
}
void FxSlot::modDelay (int t, float a, float b, float c, float* L, float* R, int n)
{
    const auto lfo = [&] (float hz)
    {
        lfoPh += hz / sr;
        if (lfoPh >= 1)
            lfoPh -= 1;
        return lfoPh;
    };
    const float rate = 0.03f * std::exp2 (a * 8);
    switch (t)
    {
    case 5: // frequency shifter: Weaver method with cascaded low-passes
    {
        const float hz = (a * 2 - 1) * std::fabs (a * 2 - 1) * 2000, fc = sr * 0.23f, g = std::tan (kPi * fc / sr);
        static const float Q[3] = { 0.5176f, 0.7071f, 1.9319f };
        float* ch[2] = { L, R };
        const float w0 = 0.25f, w1l = 0.25f + hz / sr, w1r = 0.25f + hz * (1 - 2 * c) / sr;
        for (int i = 0; i < n; ++i)
        {
            z2[0] += w0;
            z2[1] += w1l;
            z2[2] += w1r;
            for (int k = 0; k < 3; ++k)
                z2[k] -= std::floor (z2[k]);
            for (int q = 0; q < 2; ++q)
            {
                const float x = ch[q][i] + softclip (z2[4 + q]) * b * 0.85f;
                float iq[2] = { x * sin01 (z2[0] + 0.25f), x * sin01 (z2[0]) };
                for (int m = 0; m < 2; ++m)
                    for (int k = 0; k < 3; ++k)
                    {
                        float* s = &ap[q][(m * 3 + k) * 2];
                        const float qk = 1 / Q[k], a1 = 1 / (1 + g * (g + qk)), v3 = iq[m] - s[1], v1 = a1 * s[0] + g * a1 * v3,
                                    v2 = s[1] + g * v1;
                        s[0] = 2 * v1 - s[0];
                        s[1] = 2 * v2 - s[1];
                        iq[m] = v2;
                    }
                const float w = z2[1 + q], y = 2 * (iq[0] * sin01 (w + 0.25f) + iq[1] * sin01 (w));
                z2[4 + q] = y;
                ch[q][i] = y;
            }
        }
        break;
    }
    case 6:
    {
        const float hz = 0.5f * std::exp2 (a * 12.5f);
        for (int i = 0; i < n; ++i)
        {
            const float ph = lfo (hz);
            auto w = [&] (float x)
            {
                const float s = sin01 (x);
                return lerp (s, softclip (s * 6), b);
            };
            L[i] *= w (ph);
            R[i] *= w (ph + c * 0.25f);
        }
        break;
    }
    case 9:
    {
        const int v = 1 + (int)(c * 3.99f);
        const float nrm = 1 / std::sqrt ((float)v);
        for (int i = 0; i < n; ++i)
        {
            wr (L[i], R[i]);
            const float ph = lfo (rate * 0.5f);
            float l = 0, r = 0;
            for (int k = 0; k < v; ++k)
            {
                const float o = (float)k / (float)v, d = (0.008f + 0.004f * (float)k) * sr, m = b * 0.006f * sr;
                l += rd (0, d + m * sin01 (ph + o));
                r += rd (1, d + m * sin01 (ph + o + 0.25f));
            }
            L[i] = l * nrm;
            R[i] = r * nrm;
        }
        break;
    }
    case 10:
        for (int i = 0; i < n; ++i)
        {
            const float ph = lfo (rate * 0.4f), m = (0.0004f + b * 0.0055f) * sr, dl = 2 + m * (0.5f + 0.5f * sin01 (ph)),
                        dr = 2 + m * (0.5f + 0.5f * sin01 (ph + 0.25f));
            const float yl = rd (0, dl), yr = rd (1, dr), fb = (c * 2 - 1) * 0.92f;
            wr (softclip (L[i] + yl * fb), softclip (R[i] + yr * fb));
            L[i] = 0.7f * (L[i] + yl);
            R[i] = 0.7f * (R[i] + yr);
        }
        break;
    case 11:
    {
        float* ch[2] = { L, R };
        for (int i = 0; i < n; ++i)
        {
            const float ph = lfo (rate * 0.4f);
            for (int q = 0; q < 2; ++q)
            {
                const float f = 300 * std::exp2 (b * 2.5f * (1 + sin01 (ph + 0.2f * (float)q)) + 0.3f),
                            g = std::tan (kPi * std::min (f, sr * 0.4f) / sr), k = (g - 1) / (g + 1);
                float x = ch[q][i] + z[q] * c * 0.85f;
                const float in = x;
                for (int s = 0; s < 6; ++s)
                {
                    const float y = k * x + ap[q][s];
                    ap[q][s] = x - k * y;
                    x = y;
                }
                z[q] = softclip (x);
                ch[q][i] = 0.6f * (in + x);
            }
        }
        break;
    }
    case 12: // granular delay
    {
        const float T = (0.03f + a * a * 1.4f) * sr, sz = 0.09f * sr;
        for (int i = 0; i < n; ++i)
        {
            float l = 0, r = 0;
            if (--nextGr <= 0)
            {
                nextGr = sz * (0.25f + 0.2f * rng.uni());
                for (auto& g : gr)
                    if (g.ph >= 1)
                    {
                        g.ph = 0;
                        g.dph = 1 / (sz * (1 + rng.uni()));
                        g.pos = T * (1 + c * 0.45f * rng.bi()) + 8;
                        g.inc = rng.uni() < c * 0.5f ? (rng.uni() < 0.5f ? 2.0f : 0.5f) : 1.0f;
                        if (g.inc > 1)
                            g.pos = std::max (g.pos, 2.2f / g.dph);
                        g.pos = std::min (g.pos, (float)lmask - 2.2f / g.dph);
                        panGainsLocal (c * rng.bi(), g.gl, g.gr);
                        break;
                    }
            }
            for (auto& g : gr)
                if (g.ph < 1)
                {
                    const float e = 4 * g.ph * (1 - g.ph), v = 0.5f * (rd (0, g.pos) + rd (1, g.pos)),
                                l1 = lerp (rd (0, g.pos), v * 1.4f * g.gl, c), r1 = lerp (rd (1, g.pos), v * 1.4f * g.gr, c);
                    l += l1 * e;
                    r += r1 * e;
                    g.ph += g.dph;
                    g.pos += 1 - g.inc;
                }
            l *= 0.55f;
            r *= 0.55f;
            wr (softclip (L[i] + l * b * 0.95f), softclip (R[i] + r * b * 0.95f));
            L[i] = l;
            R[i] = r;
        }
        break;
    }
    default: // multitap: up to 6 ping-ponging taps, soft-limited feedback
    {
        const float T = (0.02f + a * 0.6f) * sr;
        const int taps = 1 + (int)(c * 5.99f);
        if (dz == 0)
            dz = T;
        for (int i = 0; i < n; ++i)
        {
            dz += 0.0004f * (T - dz);
            float l = 0, r = 0, last = 0;
            for (int k = 0; k < taps; ++k)
            {
                const float d = std::min (dz * (1 + (float)k * 0.5f), (float)lmask - 4), g = 0.85f / (1 + 0.45f * (float)k),
                            v = rd (k & 1, d);
                if (k & 1)
                {
                    r += v * g;
                    l += v * g * 0.3f;
                }
                else
                {
                    l += v * g;
                    r += v * g * 0.3f;
                }
                if (k == taps - 1)
                    last = v;
            }
            z[0] += 0.35f * (last - z[0]);
            wr (softclip (L[i] + z[0] * b * 0.92f), softclip (R[i] + z[0] * b * 0.92f));
            L[i] = l;
            R[i] = r;
        }
    }
    }
}
void FxSlot::reverb (int t, float a, float b, float c, float* L, float* R, int n)
{
    static const float len[8] = { 0.0297f, 0.0371f, 0.0411f, 0.0437f, 0.0533f, 0.0617f, 0.0683f, 0.0797f };
    const bool net = t == 16;
    const float size = net ? 0.05f + a * 1.9f : 1.0f;
    const bool frozen = t == 15 && b > 0.5f;
    const float rt = 0.3f * std::exp2 (a * 6.3f), fb = frozen ? 0.99995f : 0.0f;
    const float damp = net      ? 1 - std::exp (-kTwoPi * 200 * std::exp2 (c * 6.5f) / sr)
                       : frozen ? 1.0f
                                : 1 - std::exp (-kTwoPi * 16000 * std::exp2 (-c * 5) / sr);
    float d[8], g[8];
    for (int k = 0; k < 8; ++k)
    {
        d[k] = std::min (len[k] * size * sr, (float)fmask - 40);
        g[k] = net ? b * 1.02f : frozen ? fb : std::pow (10.0f, -3 * len[k] / rt);
    }
    const float inGain = frozen ? 0.0f : 0.35f;
    // The shimmer path is a second feedback loop. Its gain follows the energy each pass loses, so the sum always decays.
    const float loss = 1 - g[4] * g[4], shimmer = t == 14 ? b * 0.36f * std::sqrt (std::max (0.0f, loss)) : 0.0f;
    for (int i = 0; i < n; ++i)
    {
        float x[8], sum = 0;
        lfoPh += 0.31f / sr;
        if (lfoPh >= 1)
            lfoPh -= 1;
        for (int k = 0; k < 8; ++k)
        {
            const float dd = d[k] + (frozen ? 0.0f : 6 * sin01 (lfoPh + (float)k * 0.125f)) + 8;
            const int q = (int)dd;
            const float f = dd - (float)q;
            const auto& l = fdn[k];
            const float v = l[(size_t)((fw - q) & fmask)] * (1 - f) + l[(size_t)((fw - q - 1) & fmask)] * f;
            z[k] += damp * (v - z[k]);
            x[k] = z[k] * g[k];
            sum += x[k];
        }
        sum *= 0.25f;
        float inL = L[i] * inGain, inR = R[i] * inGain;
        if (t == 14 && b > 0.001f) // octave-up shimmer: two crossfading read heads over the tail
        {
            wr (z[0] + z[2] + z[4], z[1] + z[3] + z[5]);
            const float W = 0.07f * sr;
            dz += 1 / W;
            if (dz >= 1)
                dz -= 1;
            float sl = 0, srr = 0;
            for (int h = 0; h < 2; ++h)
            {
                const float ph = wrap01 (dz + 0.5f * (float)h), e = 0.5f - 0.5f * sin01 (ph + 0.25f), dl = (1 - ph) * W + 4;
                sl += rd (0, dl) * e;
                srr += rd (1, dl) * e;
            }
            z[8] += 0.4f * (sl - z[8]);
            z[9] += 0.4f * (srr - z[9]);
            inL += softclip (z[8]) * shimmer;
            inR += softclip (z[9]) * shimmer;
        }
        fw = (fw + 1) & fmask;
        // Householder feedback matrix is lossless; tanh bounds the network when gain exceeds one.
        for (int k = 0; k < 8; ++k)
        {
            float v = x[k] - sum + ((k & 1) ? inR : inL) * ((k & 2) ? 1.0f : -1.0f);
            fdn[k][(size_t)fw] = net ? softclip (v) : clampv (v, -8.0f, 8.0f);
        }
        L[i] = (z[0] - z[2] + z[4] - z[6]) * 0.7f;
        R[i] = (z[1] - z[3] + z[5] - z[7]) * 0.7f;
    }
}
void FxSlot::convolve (const ImpulseResponse& ir, float* L, float* R, int n)
{
    constexpr int B = ImpulseResponse::B, K = B + 1;
    float* io[2] = { L, R };
    const int maxParts = (int)(fdl[0].size() / K);
    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < 2; ++c)
        {
            cin[c][(size_t)(B + cpos)] = io[c][i];
            io[c][i] = cout[c][(size_t)cpos];
        }
        if (++cpos == B) // one block of 512 becomes the natural pre-delay
        {
            cpos = 0;
            cp = (cp + maxParts - 1) % maxParts;
            for (int c = 0; c < 2; ++c)
            {
                std::fill (cbuf.begin(), cbuf.end(), 0.0f);
                std::copy (cin[c].begin(), cin[c].end(), cbuf.begin());
                cfft->performRealOnlyForwardTransform (cbuf.data(), true);
                auto* s = reinterpret_cast<Cx*> (cbuf.data());
                std::copy (s, s + K, fdl[c].begin() + cp * K);
                std::fill (cbuf.begin(), cbuf.end(), 0.0f);
                auto* o = reinterpret_cast<float*> (cbuf.data());
                const int parts = std::min (ir.parts, maxParts);
                for (int p = 0; p < parts; ++p)
                {
                    const float* x = reinterpret_cast<const float*> (&fdl[c][(size_t)(((cp + p) % maxParts) * K)]);
                    const float* h = reinterpret_cast<const float*> (&ir.spec[c][(size_t)(p * K)]);
                    for (int k = 0; k < K; ++k)
                    {
                        o[2 * k] += x[2 * k] * h[2 * k] - x[2 * k + 1] * h[2 * k + 1];
                        o[2 * k + 1] += x[2 * k] * h[2 * k + 1] + x[2 * k + 1] * h[2 * k];
                    }
                }
                cfft->performRealOnlyInverseTransform (cbuf.data());
                std::copy (cbuf.begin() + B, cbuf.begin() + 2 * B, cout[c].begin());
                std::copy (cin[c].begin() + B, cin[c].end(), cin[c].begin());
            }
        }
    }
}
