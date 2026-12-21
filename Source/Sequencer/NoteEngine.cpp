#include "NoteEngine.h"

void NoteEngine::reset()
{
    sustain = false;
    stopGenerated();
    numHeld = numPend = 0;
    arpC.running = seqC.running = false;
    seqStep = arpStep = -1;
    seqPitch = seqMod = arpMod = 0;
    seqGate = 1;
    config = -1;
    gateLeft = -1;
    ratchets = 0;
}
void NoteEngine::stopGenerated()
{
    for (int i = 0; i < numOn; ++i)
        sink.stopNote (on[i].id, on[i].note, on[i].chan, true);
    numOn = numPend = 0;
}
void NoteEngine::allOff()
{
    if (p != nullptr && direct())
        for (int i = 0; i < numHeld; ++i)
            sink.stopNote (directId (held[i].note, held[i].chan), held[i].note, held[i].chan, false);
    reset();
}

void NoteEngine::configure (const float* params, const Arr::Table& a, double sampleRate, double bpm)
{
    const bool wasDirect = lastDirect;
    p = params;
    arr = &a;
    sr = sampleRate;
    spb = sr * 60 / clampv (bpm, 20.0, 999.0);
    const double bps = 1 / spb * sr;
    auto len = [&] (int sync, int div, int rate)
    {
        return p[sync] > 0.5f ? P::divBeats ((int)p[div]) : bps / std::max (0.01f, p[rate]);
    };
    arpC.swing = p[P::ArpSwing];
    arpC.human = p[P::ArpHuman];
    arpC.salt = 11;
    arpC.setDiv (len (P::ArpSync, P::ArpDiv, P::ArpRate), beat);
    seqC.swing = p[P::SeqSwing];
    seqC.human = p[P::SeqHuman];
    seqC.salt = 23;
    seqC.setDiv (len (P::SeqSync, P::SeqDiv, P::SeqRate), beat);
    const int cfg = (arpOn() ? 1 : 0) + (seqOn() ? 2 : 0) + (seqTriggers() ? 4 : 0);
    if (cfg != config && config >= 0)
    {
        // Mode switched while keys are down: release everything that sounds, then hand the held keys to the new generator.
        stopGenerated();
        if (wasDirect)
            for (int i = 0; i < numHeld; ++i)
                sink.stopNote (directId (held[i].note, held[i].chan), held[i].note, held[i].chan, false);
        seqPitch = seqMod = arpMod = 0;
        seqGate = 1;
        seqStep = arpStep = -1;
        arpC.running = seqC.running = false;
        gateLeft = -1;
        ratchets = 0;
        if (numHeld > 0)
        {
            startClocks (true);
            if (direct())
                for (int i = 0; i < numHeld; ++i)
                    sink.playNote (directId (held[i].note, held[i].chan), held[i].note, held[i].vel, held[i].chan, false, false);
        }
    }
    config = cfg;
    lastDirect = direct();
    if (numHeld > 0 && ! latched() && ! sustain && ! anyDown())
    {
        while (numHeld > 0)
        {
            stopDirect (0);
            removeHeld (0);
        }
    } // latch was switched off
}
void NoteEngine::syncHost (bool playing, double ppq)
{
    if (playing)
    {
        const double jump = ppq - beat;
        if (! hostPlaying || std::fabs (jump) > 0.002) // start, loop or locate
        {
            beat = ppq;
            for (auto* c : { &arpC, &seqC })
                if (c->running)
                {
                    const bool locked = c == &seqC ? (int)p[P::SeqTrig] == 2 : p[P::ArpRetrig] < 0.5f;
                    if (locked)
                        c->lock (beat);
                    else
                        c->origin += jump;
                }
        }
        else
            beat = ppq;
    }
    hostPlaying = playing;
}
void NoteEngine::startClocks (bool first)
{
    if (arpOn() && (first || p[P::ArpRetrig] > 0.5f) && ! (! first && arpC.running && numHeld > 1))
    {
        if (p[P::ArpRetrig] > 0.5f || ! hostPlaying)
            arpC.start (beat);
        else
            arpC.lock (beat);
        arpPos = 0;
    }
    if (seqOn())
    {
        const int trig = (int)p[P::SeqTrig];
        if (first || trig == 1)
        {
            if (trig == 2 && hostPlaying)
                seqC.lock (beat);
            else
                seqC.start (beat);
            arpPos = 0;
        }
    }
}
void NoteEngine::noteOn (int note, float vel, int chan)
{
    for (int i = 0; i < numHeld; ++i)
        if (held[i].note == note && held[i].chan == chan)
        {
            stopDirect (i);
            if (numHeld > 1)
                removeHeld (i);
            else
                numHeld = 0;
            break;
        }
    if (latched() && ! anyDown() && numHeld > 0)
    {
        for (int i = 0; i < numHeld; ++i)
            stopDirect (i);
        numHeld = 0;
    } // a new chord replaces the latched one
    if (numHeld == 32)
    {
        if (direct())
            sink.stopNote (directId (held[0].note, held[0].chan), held[0].note, held[0].chan, false);
        removeHeld (0);
    }
    const bool first = numHeld == 0;
    held[numHeld++] = { note, chan, vel, true, 0, ++order };
    if (arpOn() || seqOn())
        startClocks (first);
    held[numHeld - 1].startK = seqC.running ? seqC.k : 0;
    if (direct())
        sink.playNote (directId (note, chan), note, vel, chan, false, false);
}
void NoteEngine::setSustain (bool on)
{
    sustain = on;
    if (on || p == nullptr || latched())
        return;
    for (int i = 0; i < numHeld;)
    {
        if (held[i].down)
            ++i;
        else
        {
            stopDirect (i);
            removeHeld (i);
        }
    }
}
void NoteEngine::removeHeld (int i)
{
    for (int j = i; j + 1 < numHeld; ++j)
        held[j] = held[j + 1];
    if (--numHeld == 0)
    {
        arpC.running = seqC.running = false;
        seqStep = arpStep = -1;
        numPend = 0;
        seqPitch = seqMod = arpMod = 0;
        ratchets = 0;
        gateLeft = -1;
        if (p == nullptr || ! seqOn() || (int)p[P::SeqMode] != 2)
            seqGate = 1;
    }
}
void NoteEngine::noteOff (int note, int chan)
{
    for (int i = 0; i < numHeld; ++i)
        if (held[i].note == note && held[i].chan == chan)
        {
            held[i].down = false;
            if (! latched() && ! sustain)
            {
                stopDirect (i);
                removeHeld (i);
            }
            return;
        }
    if (p == nullptr || direct())
        sink.stopNote (directId (note, chan), note, chan, false); // never leave a voice hanging
}
void NoteEngine::trigger (int note, int chan, float vel, double dur, bool slide)
{
    note = clampv (note, 0, 127);
    // Same pitch still ringing: end it first, one pitch is never doubled.
    for (int i = 0; i < numOn; ++i)
        if (on[i].note == note && on[i].chan == chan)
        {
            sink.stopNote (on[i].id, note, chan, true);
            on[i] = on[--numOn];
            --i;
        }
    if (numOn == 128)
    {
        sink.stopNote (on[0].id, on[0].note, on[0].chan, true);
        on[0] = on[--numOn];
    }
    if (++nextId > 2000000000)
        nextId = 100000;
    on[numOn++] = { std::max (8.0, dur), nextId, note, chan };
    sink.playNote (nextId, note, clampv (vel, 0.02f, 1.0f), chan, slide, true);
}
int NoteEngine::laneIndex (int64_t k, int len, int dir)
{
    len = std::max (1, len);
    const int m = (int)(((k % len) + len) % len);
    if (dir == 1)
        return len - 1 - m;
    if (dir == 3)
        return (int)(hash01 ((uint32_t)k, 71) * (float)len);
    if (dir == 2 && len > 1)
    {
        const int per = 2 * len - 2, q = (int)(((k % per) + per) % per);
        return q < len ? q : per - q;
    }
    return m;
}
int NoteEngine::arpNotes (int* on_, float* ov, int* oc, int step)
{
    if (numHeld == 0)
        return 0;
    Held h[32];
    std::copy (held, held + numHeld, h);
    const int mode = (int)p[P::ArpMode], n = numHeld, oct = (int)p[P::ArpOct], total = n * oct;
    const bool pressed = mode == 6 || mode == 8;
    for (int i = 1; i < n; ++i)
        for (int j = i; j > 0 && (pressed ? h[j].order < h[j - 1].order : h[j].note < h[j - 1].note); --j)
            std::swap (h[j], h[j - 1]);
    if (mode == 7)
    {
        const int o = (arpPos / 1) % oct;
        for (int i = 0; i < n; ++i)
        {
            on_[i] = h[i].note + 12 * o;
            ov[i] = h[i].vel;
            oc[i] = h[i].chan;
        }
        ++arpPos;
        return n;
    }
    int idx = 0;
    const int per = std::max (1, 2 * total - 2), c = arpPos++;
    switch (mode)
    {
    case 1:
        idx = total - 1 - c % total;
        break;
    case 2:
    {
        const int q = c % per;
        idx = total < 2 ? 0 : (q < total ? q : per - q);
        break;
    }
    case 3:
    {
        const int q = c % per;
        idx = total < 2 ? 0 : total - 1 - (q < total ? q : per - q);
        break;
    }
    case 4:
    {
        const int q = c % (2 * total);
        idx = q < total ? q : 2 * total - 1 - q;
        break;
    } // end notes sound twice
    case 5:
        idx = rng.below (total);
        break;
    case 9:
        idx = (int)A (Arr::AIndex, step) % total;
        break;
    default:
        idx = c % total;
        break;
    }
    if (p[P::ArpRnd] > 0 && rng.uni() < p[P::ArpRnd])
        idx = rng.below (total);
    // "Order" steps through the octaves of each key before moving on to the next one.
    const int k = mode == 8 ? (idx / oct) % n : idx % n, o = mode == 8 ? idx % oct : idx / n;
    on_[0] = h[k].note + 12 * o;
    ov[0] = h[k].vel;
    oc[0] = h[k].chan;
    return 1;
}
void NoteEngine::fireArpStep()
{
    const int len = (int)p[P::ArpLen], dir = (int)p[P::ArpDir], s = laneIndex (arpC.k, len, dir);
    const int64_t k = arpC.k++;
    arpStep = s;
    int no[32], ch[32];
    float ve[32];
    if (A (Arr::ATie, s) > 0.5f && k > 0 && numOn > 0)
        return; // length was already extended by the step before
    if (A (Arr::AOn, s) < 0.5f)
    {
        arpMod = 0;
        return;
    }
    const int n = arpNotes (no, ve, ch, s);
    arpMod = A (Arr::AVel, s);
    if (rng.uni() > p[P::ArpProb] * A (Arr::AProb, s))
        return;
    double dur = arpC.div * spb * p[P::ArpGate] * A (Arr::AGate, s);
    for (int j = 1; j < len; ++j)
    {
        if (A (Arr::ATie, laneIndex (k + j, len, dir)) < 0.5f)
            break;
        dur += arpC.div * spb;
    }
    const int rat = std::max (1, (int)A (Arr::ARatchet, s));
    const double per = arpC.div * spb / rat;
    for (int i = 0; i < n; ++i)
    {
        float v = ve[i] * (0.25f + 0.94f * A (Arr::AVel, s)) * (1 - p[P::ArpVel] * rng.uni());
        if (A (Arr::AAccent, s) > 0.5f)
            v = std::min (1.0f, v * 1.35f + 0.1f);
        const int nn = no[i] + 12 * (int)std::round (A (Arr::AOct, s));
        trigger (nn, ch[i], v, rat > 1 ? std::min (dur, per * 0.85) : dur, false);
        for (int r = 1; r < rat && numPend < 64; ++r)
            pend[numPend++] = { per * r, nn, ch[i], v * (1 - 0.06f * (float)r), per * 0.85, false };
    }
}
void NoteEngine::fireSeqStep()
{
    const int len = (int)p[P::SeqLen], dir = (int)p[P::SeqDir], mode = (int)p[P::SeqMode];
    const int64_t k = seqC.k++;
    const int s = laneIndex (k, len, dir);
    seqStep = s;
    const double step = seqC.div * spb;
    const bool active = S (Arr::SOn, s) > 0.5f && rng.uni() <= S (Arr::SProb, s), tied = S (Arr::STie, s) > 0.5f && k > 0;
    if (mode >= 3 && (active || tied))
        seqMod = S (Arr::SMod, s);
    auto durOf = [&] (int64_t kk)
    {
        const int q = laneIndex (kk, len, dir);
        double d = step * S (Arr::SGate, q) * S (Arr::SLen, q);
        for (int j = 1; j < len; ++j)
        {
            if (S (Arr::STie, laneIndex (kk + j, len, dir)) < 0.5f)
                break;
            d += step;
        }
        return d;
    };
    const float acc = S (Arr::SAccent, s) > 0.5f ? 1.0f : 0.0f;
    const int rat = std::max (1, (int)S (Arr::SRatchet, s));
    const float offs = S (Arr::SPitch, s) + 12 * std::round (S (Arr::SOct, s));
    if (mode == 1)
    {
        if (active)
        {
            seqPitch = offs;
            seqSlide = S (Arr::SSlide, s);
        }
        return;
    }
    if (mode == 2)
    {
        if (tied)
            return;
        if (! active)
        {
            if (gateLeft < 0)
                seqGate = 0;
            return;
        }
        gateLevel = clampv (S (Arr::SVel, s) * (acc > 0 ? 1.4f : 1.0f), 0.0f, 1.25f);
        gateDur = rat > 1 ? step / rat * std::min (0.9f, S (Arr::SGate, s)) : durOf (k);
        seqGate = gateLevel;
        gateLeft = gateDur;
        ratchets = rat - 1;
        ratchetPeriod = ratchetLeft = step / rat;
        return;
    }
    if (mode == 3 || numHeld == 0 || (tied && numOn > 0) || ! active)
        return;
    int no[32], ch[32];
    float ve[32];
    int st[32];
    int n = 0;
    int idx[32];
    if (arpOn())
    {
        n = arpNotes (no, ve, ch, s);
        for (int i = 0; i < n; ++i)
            st[i] = s;
    }
    else
    {
        const int in = (int)p[P::SeqPoly];
        int pick = 0;
        for (int i = 1; i < numHeld; ++i)
            if (in == 2   ? held[i].note < held[pick].note
                : in == 3 ? held[i].note > held[pick].note
                          : held[i].order > held[pick].order)
                pick = i;
        for (int i = 0; i < numHeld; ++i)
            if (in < 2 || i == pick)
            {
                no[n] = held[i].note;
                ve[n] = held[i].vel;
                ch[n] = held[i].chan;
                idx[n] = i;
                st[n] = s;
                ++n;
            }
        if (in == 0)
            for (int i = 0; i < n; ++i)
                st[i] = laneIndex (k - held[idx[i]].startK, len, dir); // every key runs its own copy of the pattern
    }
    const double dur = durOf (k);
    for (int i = 0; i < n; ++i)
    {
        const int q = st[i];
        if (q != s && S (Arr::SOn, q) < 0.5f)
            continue;
        const float a2 = S (Arr::SAccent, q) > 0.5f ? 1.0f : 0.0f;
        float v = ve[i] * (0.25f + 0.94f * S (Arr::SVel, q));
        v = std::min (1.0f, v * (1 + 0.35f * a2) + 0.1f * a2);
        const int nn = no[i] + (int)std::round (S (Arr::SPitch, q)) + 12 * (int)std::round (S (Arr::SOct, q));
        const double per = step / rat;
        trigger (nn, ch[i], v, rat > 1 ? per * std::min (0.9f, S (Arr::SGate, s)) : dur, S (Arr::SSlide, q) > 0.5f);
        for (int r = 1; r < rat && numPend < 64; ++r)
            pend[numPend++] = { per * r, nn, ch[i], v * (1 - 0.05f * (float)r), per * std::min (0.9f, S (Arr::SGate, s)), false };
    }
}
int NoteEngine::fire()
{
    for (int i = 0; i < numOn; ++i)
        if (on[i].left < 0.5)
        {
            sink.stopNote (on[i].id, on[i].note, on[i].chan, true);
            on[i] = on[--numOn];
            --i;
        } // offs first, then ons
    for (int i = 0; i < numPend; ++i)
        if (pend[i].left < 0.5)
        {
            const auto q = pend[i];
            pend[i] = pend[--numPend];
            --i;
            if (numHeld > 0)
                trigger (q.note, q.chan, q.vel, q.dur, q.slide);
        }
    if (gateLeft >= 0 && gateLeft < 0.5)
    {
        seqGate = 0;
        gateLeft = -1;
    }
    if (ratchets > 0 && ratchetLeft < 0.5)
    {
        --ratchets;
        ratchetLeft = ratchetPeriod;
        seqGate = gateLevel;
        gateLeft = gateDur;
    }
    const bool arpOwnClock = arpOn() && ! seqTriggers();
    for (int g = 0; g < 4 && seqOn() && numHeld > 0 && seqC.due (beat); ++g)
        fireSeqStep();
    for (int g = 0; g < 4 && arpOwnClock && numHeld > 0 && arpC.due (beat); ++g)
        fireArpStep();
    double next = 1e9;
    for (int i = 0; i < numOn; ++i)
        next = std::min (next, on[i].left);
    for (int i = 0; i < numPend; ++i)
        next = std::min (next, pend[i].left);
    if (gateLeft >= 0)
        next = std::min (next, gateLeft);
    if (ratchets > 0)
        next = std::min (next, ratchetLeft);
    if (seqOn() && seqC.running)
        next = std::min (next, (seqC.timeOf (seqC.k) - beat) * spb);
    if (arpOwnClock && arpC.running)
        next = std::min (next, (arpC.timeOf (arpC.k) - beat) * spb);
    return (int)std::min (1e6, std::max (1.0, std::ceil (next - 1e-6)));
}
void NoteEngine::advance (int n)
{
    beat += n / spb;
    for (int i = 0; i < numOn; ++i)
        on[i].left -= n;
    for (int i = 0; i < numPend; ++i)
        pend[i].left -= n;
    if (gateLeft >= 0)
        gateLeft = std::max (0.0, gateLeft - n);
    if (ratchets > 0)
        ratchetLeft -= n;
}
