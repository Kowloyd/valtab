#pragma once
#include <cmath>
#include <cstdint>
#include <atomic>
#include <memory>
#include <vector>
#include <algorithm>
#include <chrono>

inline constexpr float kPi = 3.14159265358979f, kTwoPi = 6.28318530717959f;
inline constexpr int kTick = 32; // control-rate block: modulation, filters and envelopes are updated this often

template <class T> inline T clampv (T v, T lo, T hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}
inline float lerp (float a, float b, float t)
{
    return a + (b - a) * t;
}
inline float wrap01 (float x)
{
    return x - std::floor (x);
}
/** sin(2 pi x) for any x; error below 2e-5, no table and no branches so it vectorises. */
inline float sin01 (float x)
{
    x -= std::floor (x + 0.5f);             // -0.5 .. 0.5
    const float y = 0.25f - std::fabs (x);  // fold to a quarter wave, cos-form
    const float z = kTwoPi * y, z2 = z * z; // sin(2pi|x|) = cos(z)
    const float c = 1.0f + z2 * (-0.5f + z2 * (0.0416666418f + z2 * (-0.0013888397f + z2 * 2.47e-5f)));
    return x < 0 ? -c : c;
}
inline float softclip (float x)
{
    x = clampv (x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
} // Pade tanh
inline float dbToGain (float db)
{
    return std::pow (10.0f, db * 0.05f);
}
inline float noteHz (float n)
{
    return 440.0f * std::exp2 ((n - 69.0f) / 12.0f);
}

struct Rng // xorshift, deterministic across platforms
{
    uint32_t s = 0x9E3779B9u;
    explicit Rng (uint32_t seed = 1) { this->seed (seed); }
    void seed (uint32_t x)
    {
        s = x * 2654435761u ^ 0x9E3779B9u;
        if (s == 0)
            s = 1;
        for (int i = 0; i < 4; ++i)
            next();
    }
    uint32_t next()
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    float uni() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }
    float bi() { return uni() * 2.0f - 1.0f; }
    int below (int n) { return (int)(uni() * (float)n); }
};
inline float hash01 (uint32_t a, uint32_t b)
{
    uint32_t h = a * 374761393u + b * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) >> 8) / 16777216.0f;
}

/** 23-tap half-band FIR, decimates by two. */
struct HalfDecimator
{
    float z[24] = {};
    int w = 0;
    void reset()
    {
        std::fill (z, z + 24, 0.0f);
        w = 0;
    }
    float process (float a, float b)
    {
        static constexpr float c[6] = { 0.3155f, -0.0954f, 0.0472f, -0.0239f, 0.0109f, -0.0043f }; // odd taps around 0.5 centre
        push (a);
        push (b);
        float y = 0.5f * at (11);
        for (int i = 0; i < 6; ++i)
            y += c[i] * (at (10 - 2 * i) + at (12 + 2 * i));
        return y;
    }

private:
    void push (float x)
    {
        w = (w + 1) % 24;
        z[w] = x;
    }
    float at (int d) const
    {
        int i = w - d;
        return z[i < 0 ? i + 24 : i];
    }
};

/** Publishes heap objects to the audio thread. An old object is freed only once the audio thread cannot be inside the block
    that might still see it (epoch is odd while processBlock runs) and after a grace period that covers a GUI repaint. */
struct AudioEpoch
{
    std::atomic<uint64_t> n { 0 };
};
template <class T> class RtSwap
{
public:
    explicit RtSwap (AudioEpoch& e) : epoch (e) {}
    ~RtSwap() { delete cur.load(); }
    const T* get() const { return cur.load(); }
    void publish (std::unique_ptr<T> p)
    {
        collect();
        if (T* old = cur.exchange (p.release()))
            retired.push_back ({ epoch.n.load(), Clock::now(), std::unique_ptr<T> (old) });
        collect();
    }
    void collect()
    {
        const auto now = epoch.n.load();
        const auto t = Clock::now();
        retired.erase (std::remove_if (retired.begin(), retired.end(), [now, t] (auto& r)
                                       { return (r.epoch % 2 == 0 || r.epoch != now) && t - r.when > std::chrono::seconds (3); }),
                       retired.end());
    }

private:
    using Clock = std::chrono::steady_clock;
    AudioEpoch& epoch;
    std::atomic<T*> cur { nullptr };
    struct Old
    {
        uint64_t epoch;
        Clock::time_point when;
        std::unique_ptr<T> obj;
    };
    std::vector<Old> retired;
};

/** Masks the jump when a voice is stolen or a discrete parameter switches: the old output level decays over the new one. */
struct Declick
{
    float l = 0, r = 0, lastL = 0, lastR = 0;
    bool armed = false;
    void arm() { armed = true; }
    void reset() { *this = {}; }
    void process (float* L, float* R, int n, float coef)
    {
        if (n <= 0)
            return;
        if (armed)
        {
            l = lastL - L[0];
            r = lastR - R[0];
            armed = false;
        }
        if (std::fabs (l) + std::fabs (r) > 1e-6f)
            for (int i = 0; i < n; ++i)
            {
                L[i] += l;
                R[i] += r;
                l *= coef;
                r *= coef;
            }
        lastL = L[n - 1];
        lastR = R[n - 1];
    }
};
