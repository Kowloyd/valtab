#pragma once
#include "../Core/State.h"
class EwsProcessor;

struct PresetInfo
{
    juce::String name, category, tags;
    int factory = -1;
    juce::File file;
};
class PresetManager
{
public:
    explicit PresetManager (EwsProcessor&);
    static const juce::StringArray categories;
    struct Factory
    {
        const char *name, *category, *tags, *body;
    };
    static const std::vector<Factory>& factory();
    static Snapshot factorySnapshot (int index);
    /** Builds a sound from the compact text form used by the factory list. */
    static Snapshot parse (const juce::String& body, juce::StringArray* unknown = nullptr);
    void rescan();
    const std::vector<PresetInfo>& all() const { return list; }
    void load (const PresetInfo&);
    void step (int delta);
    int current = 0;
    bool save (const juce::String& name, const juce::String& category, const juce::String& tags, juce::String& error);
    bool exportTo (const juce::File&);
    bool importFrom (const juce::File&, juce::String& error);
    bool isFavourite (const juce::String& n) const { return favourites.contains (n); }
    void toggleFavourite (const juce::String&);
    // Sequencer patterns travel as small text files so they can be reused in any preset.
    bool savePattern (int pattern, const juce::File&) const;
    bool loadPattern (int pattern, const juce::File&);

private:
    EwsProcessor& proc;
    std::vector<PresetInfo> list;
    juce::StringArray favourites;
    juce::File favFile() const;
};
