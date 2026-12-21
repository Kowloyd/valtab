#pragma once
#include "../Core/Params.h"
#include "../Core/Arrays.h"
#include "../Utilities/Dsp.h"

struct NoteSink
{
    virtual ~NoteSink() = default;
    virtual void playNote (int id, int note, float vel, int chan, bool slide, bool generated) = 0;
    virtual void stopNote (int id, int note, int chan, bool generated) = 0;
};

/** Sample-accurate step clock shared in design by arpeggiator and sequencer. Positions are in quarter notes. */
struct StepClock
{
    double origin = 0, div = 0.25;
    int64_t k = 0;
    bool running = false;
    float swing = 0, human = 0;
    uint32_t salt = 1;
    double timeOf (int64_t i) const
    {
        return origin + (double)i * div + ((i & 1) ? swing * 0.5 * div : 0.0) +
               (human > 0 ? hash01 ((uint32_t)i, salt) * human * 0.18 * div : 0.0);
    }
    void start (double beat)
    {
        origin = beat;
        k = 0;
        running = true;
    }
    void lock (double beat)
    {
        origin = 0;
        k = (int64_t)std::ceil (beat / div - 1e-6);
        running = true;
    } // host grid
    void setDiv (double d, double beat)
    {
        if (std::fabs (d - div) > 1e-12)
        {
            div = d;
            if (running)
                k = std::max ((int64_t)0, (int64_t)std::ceil ((beat - origin) / d - 1e-6));
        }
    }
    bool due (double beat) const { return running && beat >= timeOf (k) - 1e-7; }
};

/*  Note generation order (documented contract, covered by tests):
      MIDI in  ->  held-note list  ->  ARP  ->  SEQ  ->  voices / MIDI out
      arp only  : the arp clock triggers notes.
      seq only  : Note and Hybrid modes trigger notes from the held keys; Pitch, Rhythmic and Modulation modes leave the held
                  voices running and send control signals instead.
      arp + seq : with Note / Hybrid the sequencer is the only clock. Each active step pulls the next note from the arp order,
                  so one step can never produce two notes. With the other modes the arp keeps its own clock and the sequencer
                  only shapes the result.                                                                                   */
class NoteEngine
{
public:
    explicit NoteEngine (NoteSink& s) : sink (s) {}
    void reset();
    void noteOn (int note, float vel, int chan);
    void noteOff (int note, int chan);
    void allOff();
    void setSustain (bool on);
    /** Reads settings; call once per block before events. */
    void configure (const float* p, const Arr::Table& a, double sampleRate, double bpm);
    void syncHost (bool playing, double ppq);
    /** Fires everything due now and returns the number of samples until the next event (at least 1). */
    int fire();
    void advance (int n);
    // Control outputs, valid until the next fire()
    float seqMod = 0, seqPitch = 0, seqGate = 1, seqSlide = 0, arpMod = 0;
    int seqStep = -1, arpStep = -1;
    double beat = 0;
    bool hostPlaying = false;
    int heldNotes() const { return numHeld; }
    int sounding() const { return numOn; }

private:
    struct Held
    {
        int note, chan;
        float vel;
        bool down;
        int64_t startK;
        uint32_t order;
    };
    struct On
    {
        double left;
        int id, note, chan;
    };
    struct Pending
    {
        double left;
        int note, chan;
        float vel;
        double dur;
        bool slide;
    };
    const float* p = nullptr;
    const Arr::Table* arr = nullptr;
    NoteSink& sink;
    double sr = 48000, spb = 24000; // samples per beat
    Held held[32];
    int numHeld = 0;
    On on[128];
    int numOn = 0;
    Pending pend[64];
    int numPend = 0;
    StepClock arpC, seqC;
    uint32_t order = 0;
    int nextId = 100000, arpPos = 0, config = -1;
    Rng rng { 99 };
    double gateLeft = -1, ratchetPeriod = 0, ratchetLeft = 0;
    int ratchets = 0;
    bool sustain = false, lastDirect = true;
    float gateLevel = 0;
    double gateDur = 0;
    bool arpOn() const { return p[P::ArpOn] > 0.5f; }
    bool seqOn() const { return p[P::SeqOn] > 0.5f; }
    bool seqTriggers() const
    {
        const int m = (int)p[P::SeqMode];
        return seqOn() && (m == 0 || m == 4);
    }
    bool direct() const { return ! arpOn() && ! seqTriggers(); }
    bool latched() const { return (arpOn() && p[P::ArpLatch] > 0.5f) || (seqOn() && p[P::SeqLatch] > 0.5f); }
    bool anyDown() const
    {
        for (int i = 0; i < numHeld; ++i)
            if (held[i].down)
                return true;
        return false;
    }
    int directId (int note, int chan) const { return chan * 128 + note; }
    void stopDirect (int i)
    {
        if (direct())
            sink.stopNote (directId (held[i].note, held[i].chan), held[i].note, held[i].chan, false);
    }
    void trigger (int note, int chan, float vel, double dur, bool slide);
    void stopGenerated();
    void startClocks (bool firstNote);
    void removeHeld (int i);
    void fireArpStep();
    void fireSeqStep();
    int arpNotes (int* outNotes, float* outVel, int* outChan, int step);
    static int laneIndex (int64_t k, int len, int dir);
    float A (int lane, int s) const { return (*arr)[(size_t)Arr::arp (lane, s)]; }
    float S (int lane, int s) const { return (*arr)[(size_t)Arr::seq ((int)p[P::SeqPat], lane, s)]; }
};
