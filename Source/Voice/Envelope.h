#pragma once
#include "../Utilities/Dsp.h"

/** ADSR with near-linear attack and exponential decay/release. Retriggering continues from the current level. */
class Envelope
{
public:
    enum Stage
    {
        idle,
        attack,
        decay,
        release
    };
    void on() { stage = attack; }
    void off()
    {
        if (stage != idle)
            stage = release;
    }
    void kill()
    {
        stage = idle;
        y = 0;
    }
    bool active() const { return stage != idle; }
    bool releasing() const { return stage == release; }
    float level() const { return y; }
    void render (float* out, int n, float a, float d, float s, float r, float sr)
    {
        const float ca = std::exp (-1.4f / (a * sr)), cd = std::exp (-4.6f / (d * sr)), cr = std::exp (-6.9f / (r * sr));
        for (int i = 0; i < n; ++i)
        {
            switch (stage)
            {
            case attack:
                y = 1.3277f + (y - 1.3277f) * ca;
                if (y >= 1)
                {
                    y = 1;
                    stage = decay;
                }
                break;
            case decay:
                y = s + (y - s) * cd;
                break;
            case release:
                y *= cr;
                if (y < 1e-4f)
                {
                    y = 0;
                    stage = idle;
                }
                break;
            default:
                y = 0;
            }
            out[i] = y;
        }
    }

private:
    Stage stage = idle;
    float y = 0;
};
