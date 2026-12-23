#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "State.h"
#include "Master.h"
#include "../Voice/VoiceManager.h"
#include "../Sequencer/NoteEngine.h"
#include "../Effects/Fx.h"
#include "../SpectralProcessing/SpectralFx.h"
#include <map>

class PresetManager;
struct Variation
{
    juce::String name;
    Snapshot snap;
    std::shared_ptr<Wavetable::Frames> table;
    int tableSlot = -1;
};

class EwsProcessor : public juce::AudioProcessor, private NoteSink, private juce::Timer, private juce::Thread
{
public:
    EwsProcessor();
    ~EwsProcessor() override;
    // ---- host interface ----
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() ||
               l.getMainOutputChannelSet() == juce::AudioChannelSet::mono();
    }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "EWS-4"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool supportsMPE() const override { return true; }
    double getTailLengthSeconds() const override { return 8.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return presetName; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- sound state (message thread) ----
    juce::ValueTree saveState();
    void loadState (const juce::ValueTree&);
    Snapshot capture() const;
    void applySnapshot (const Snapshot&, bool keepPerformance = false);
    void storeScene (int);
    void recallScene (int);
    Scene scenes[4];
    juce::AudioProcessorValueTreeState apvts;
    Arr::Shared arrays;
    juce::String presetName { "Init" };
    float value (int i) const { return raw[(size_t)i]->load (std::memory_order_relaxed); }
    juce::RangedAudioParameter* param (int i) const { return params[(size_t)i]; }
    void setValue (int i, float real);
    std::unique_ptr<PresetManager> presets;

    // ---- assets (message or worker thread, never the audio thread) ----
    struct Asset
    {
        juce::String path, name, error;
    };
    Asset userTable[P::kUserTables], userSample[P::kUserSamples], userIR;
    /** Asset slots in saved state: 0-3 tables, 4-7 samples, 8 the impulse response. */
    Asset& assetAt (int k) { return k < 4 ? userTable[k] : k < 8 ? userSample[k - 4] : userIR; }
    void importIR (const juce::File&);
    void importTable (int slot, const juce::File&, WaveImport::Method);
    void setUserTable (int slot, Wavetable::Frames, const juce::String& name, bool saveFile);
    void importSample (int slot, const juce::File&);
    void sampleToTable (int sampleIndex, int slot, WaveImport::Method);
    void sampleToPartials (int sampleIndex, bool toB);
    void tableToPartials (int tableIndex, bool toB);
    void printMutation (int slot);
    const Wavetable* table (int i) const { return tables[(size_t)i]->get(); }
    const Sample* sample (int i) const { return samples[(size_t)i]->get(); }
    void ensureResources();
    void enqueue (std::function<void()>);
    bool busy() const { return jobsRunning.load() > 0; }
    bool waitForJobs (int ms);
    juce::CriticalSection& assetLockRef() { return assetLock; }
    juce::String status() const
    {
        const juce::ScopedLock l (assetLock);
        return statusText;
    }
    void setStatus (const juce::String& s)
    {
        const juce::ScopedLock l (assetLock);
        statusText = s;
        ++statusStamp;
    }
    std::atomic<int> statusStamp { 0 };
    static juce::File userDir();
    inline static juce::File userDirOverride;
    std::atomic<int> assetStamp { 0 };
    /** Offline bounce. Pass a separate instance that is not connected to a host. */
    static bool renderAudio (EwsProcessor&, int note, double hold, double tail, juce::AudioBuffer<float>& out, double sr = 48000);

    // ---- generator results ----
    std::vector<Variation> variations, pending;
    Snapshot original;
    bool hasOriginal = false;
    juce::CriticalSection variationLock;
    std::atomic<int> variationStamp { 0 };

    // ---- MIDI learn ----
    std::atomic<int> learnParam { -1 };
    std::array<std::atomic<int>, 128> ccMap;

    // ---- telemetry for the GUI ----
    struct Telemetry
    {
        std::atomic<float> peakL { 0 }, peakR { 0 }, rms { 0 }, cpu { 0 }, gr { 1 };
        std::atomic<int> voices { 0 }, seqStep { -1 }, arpStep { -1 };
        std::array<std::atomic<float>, 32> grains;
        std::array<std::atomic<float>, kNumSrc> src;
        std::array<std::atomic<float>, 4> lfoPhase, motionPhase, engineLevel;
        std::atomic<float> morphX { 0 }, morphY { 0 };
        std::array<std::atomic<float>, P::matStart> live;
    } tele;
    juce::MidiKeyboardState keyboard;

private:
    void playNote (int id, int note, float vel, int chan, bool slide, bool generated) override;
    void stopNote (int id, int note, int chan, bool generated) override;
    template <class Get> static int latencyFor (Get v)
    {
        bool engine = false;
        for (int e = 0; e < 4; ++e)
            engine = engine || v (P::esx (e, P::EMode)) > 0.5f;
        return (v (P::SxMode) > 0.5f ? SpectralFx::latency : 0) + (engine ? SpectralFx::latency : 0);
    }
    void handleMidi (const juce::MidiMessage&);
    void computeTargets (int n);
    void renderTick (float* L, float* R, int n);
    void timerCallback() override;
    void run() override;
    void refreshAsset (int kind, int slot);
    std::vector<std::atomic<float>*> raw;
    std::vector<juce::RangedAudioParameter*> params;
    std::vector<char> morphable;
    AudioEpoch epoch;
    std::vector<std::unique_ptr<RtSwap<Wavetable>>> tables;
    std::vector<std::unique_ptr<RtSwap<Sample>>> samples;
    std::vector<std::unique_ptr<RtSwap<ImpulseResponse>>> irs;
    double irKey[8] = {};
    std::shared_ptr<const juce::AudioBuffer<float>> irAudio;
    double irAudioRate = 48000;
    int irAudioStamp = 0;
    double irRate = 0;
    juce::CriticalSection assetLock, buildLock, jobLock;
    juce::String statusText;
    std::vector<std::function<void()>> jobs;
    std::atomic<int> jobsRunning { 0 };
    // audio thread state
    std::vector<float> target, smooth, gp;
    Arr::Table work {};
    ActiveMod active[32];
    int numActive = 0;
    float src[kNumSrc] = {};
    VoiceManager voices;
    ModEngine mod;
    NoteEngine notes;
    FxSlot efx[12], gfx[8];
    Filter globalFilter;
    SpectralFx spectral, engineSpectral[4];
    std::vector<float> busDelay[4][2];
    int busDelayW = 0;
    MasterSection master;
    Declick filterDeclick;
    double sr = 48000, bpm = 120;
    bool playing = false, firstBlock = true;
    int nearest = 0;
    float duck = 1, duckTarget = 1, mx = 0, my = 0, bend = 0, wheel = 0, pressure = 0, chanBend[17] = {};
    std::atomic<bool> panic { false };
    juce::MidiBuffer midiOut;
    int samplePos = 0;
    bool midiOutOn = false;
    struct CcEvent
    {
        int param;
        float v;
    };
    std::array<CcEvent, 256> ccQueue;
    juce::AbstractFifo ccFifo { 256 };
    juce::AudioProcessLoadMeasurer load;
    float rmsZ = 0;
    double clockTick = 0;
    juce::int64 clockLast = -1, sampleClock = 0;
    std::atomic<int> wantLatency { 0 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EwsProcessor)
};
