#include "Pages.h"
using namespace juce;
using namespace Ui;

namespace
{
/** Searchable preset list with category filter, favourites, save, import and export. */
struct Browser : Component, ListBoxModel
{
    EwsProcessor& p;
    std::function<void()> close;
    ListBox list;
    TextEditor search, name, tags;
    ComboBox cat;
    std::vector<PresetInfo> shown;
    String filter { "All" };
    OwnedArray<Action> cats;
    std::unique_ptr<FileChooser> chooser;
    std::unique_ptr<Action> bSave, bImport, bExport, bClose;
    Browser (EwsProcessor& q, std::function<void()> c) : p (q), close (std::move (c))
    {
        setWantsKeyboardFocus (true);
        StringArray n { "All", "Favourites", "User" };
        n.addArray (PresetManager::categories);
        for (auto& s : n)
        {
            auto* a = cats.add (new Action (
                s,
                [this, s]
                {
                    filter = s;
                    refresh();
                },
                skin (sea).accent));
            addAndMakeVisible (a);
        }
        for (auto* e : { &search, &name, &tags })
        {
            addAndMakeVisible (e);
            e->setFont (font (15));
            e->setIndents (8, 5);
        }
        search.setTextToShowWhenEmpty ("Search name or tag", muted);
        name.setTextToShowWhenEmpty ("Preset name", muted);
        tags.setTextToShowWhenEmpty ("Tags", muted);
        search.onTextChange = [this]
        {
            refresh();
        };
        search.setTitle ("Search presets");
        addAndMakeVisible (cat);
        cat.addItemList (PresetManager::categories, 1);
        cat.setSelectedItemIndex (3);
        cat.setTitle ("Category");
        addAndMakeVisible (list);
        list.setModel (this);
        list.setRowHeight (30);
        list.setTitle ("Presets");
        auto mk = [this] (std::unique_ptr<Action>& b, const String& t, std::function<void()> f)
        {
            b = std::make_unique<Action> (t, std::move (f), skin (sea).accent);
            addAndMakeVisible (*b);
        };
        mk (bSave, "Save",
            [this]
            {
                String e;
                if (p.presets->save (name.getText(), PresetManager::categories[cat.getSelectedItemIndex()], tags.getText(), e))
                {
                    p.setStatus ("Preset saved");
                    refresh();
                }
                else
                    p.setStatus (e);
            });
        mk (bClose, "Close", [this] { close(); });
        mk (bImport, "Import",
            [this]
            {
                chooser = std::make_unique<FileChooser> ("Import preset", File(), "*.ewspreset");
                chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                                      [this] (const FileChooser& c)
                                      {
                                          if (const auto f = c.getResult(); f != File())
                                          {
                                              String e;
                                              if (p.presets->importFrom (f, e))
                                                  p.setStatus ("Imported " + p.presetName);
                                              else
                                                  p.setStatus (e);
                                          }
                                      });
            });
        mk (bExport, "Export",
            [this]
            {
                chooser = std::make_unique<FileChooser> (
                    "Export preset",
                    File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (p.presetName + ".ewspreset"),
                    "*.ewspreset");
                chooser->launchAsync (
                    FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles |
                        FileBrowserComponent::warnAboutOverwriting,
                    [this] (const FileChooser& c)
                    {
                        if (const auto f = c.getResult(); f != File())
                            p.setStatus (p.presets->exportTo (f.withFileExtension ("ewspreset")) ? "Exported" : "Export failed");
                    });
            });
    }
    ~Browser() override { list.setModel (nullptr); }
    void refresh()
    {
        shown.clear();
        const auto q = search.getText().toLowerCase();
        for (auto& i : p.presets->all())
        {
            if (filter == "Favourites" ? ! p.presets->isFavourite (i.name)
                : filter == "User"     ? i.factory >= 0
                                       : filter != "All" && i.category != filter)
                continue;
            if (q.isNotEmpty() && ! (i.name + " " + i.tags + " " + i.category).toLowerCase().contains (q))
                continue;
            shown.push_back (i);
        }
        for (auto* c : cats)
            c->setToggleState (c->getButtonText() == filter, dontSendNotification);
        name.setText (p.presetName, dontSendNotification);
        list.updateContent();
        list.repaint();
    }
    void resized() override
    {
        int y = 56;
        for (auto* c : cats)
        {
            c->setBounds (16, y, 150, 26);
            y += 29;
        }
        search.setBounds (180, 16, 420, 30);
        bClose->setBounds (getWidth() - 106, 16, 90, 30);
        list.setBounds (180, 56, getWidth() - 196, getHeight() - 116);
        const int b = getHeight() - 46;
        name.setBounds (180, b, 210, 30);
        cat.setBounds (398, b, 130, 30);
        tags.setBounds (536, b, 150, 30);
        bSave->setBounds (694, b, 80, 30);
        bImport->setBounds (getWidth() - 186, b, 80, 30);
        bExport->setBounds (getWidth() - 98, b, 82, 30);
    }
    void paint (Graphics& g) override
    {
        glass (g, getLocalBounds().toFloat(), sea, 0.5f, 0.7f, 6);
        g.setColour (cream);
        g.setFont (font (18, 1));
        g.drawText ("PRESETS", 20, 16, 150, 30, Justification::centredLeft);
    }
    int getNumRows() override { return (int)shown.size(); }
    void paintListBoxItem (int r, Graphics& g, int w, int h, bool) override
    {
        if (r >= (int)shown.size())
            return;
        const auto& i = shown[(size_t)r];
        const bool on = i.name == p.presetName;
        g.setColour (on ? skin (sea).accent.withAlpha (0.3f) : ink.withAlpha (r % 2 ? 0.25f : 0.42f));
        g.fillRect (0, 0, w, h - 1);
        const bool fav = p.presets->isFavourite (i.name);
        Path s;
        s.addStar ({ 18, (float)h * 0.5f }, 5, 3.2f, 7.5f, 0);
        g.setColour (fav ? skin (ember).accent : muted.withAlpha (0.5f));
        if (fav)
            g.fillPath (s);
        else
            g.strokePath (s, PathStrokeType (1));
        g.setColour (cream);
        g.setFont (font (14.5f, on ? 1 : 0));
        g.drawText (i.name, 38, 0, 260, h, Justification::centredLeft);
        g.setColour (muted);
        g.setFont (font (13.5f));
        g.drawText (i.category, 310, 0, 120, h, Justification::centredLeft);
        g.drawText (i.tags, 440, 0, w - 520, h, Justification::centredLeft);
        g.drawText (i.factory >= 0 ? "Factory" : "User", w - 70, 0, 60, h, Justification::centredLeft);
    }
    void listBoxItemClicked (int r, const MouseEvent& e) override
    {
        if (r >= (int)shown.size())
            return;
        const auto i = shown[(size_t)r];
        if (e.x < 34)
            p.presets->toggleFavourite (i.name);
        else
            p.presets->load (i);
        list.repaint();
        name.setText (p.presetName, dontSendNotification);
    }
    void returnKeyPressed (int r) override
    {
        if (r >= 0 && r < (int)shown.size())
        {
            const auto i = shown[(size_t)r];
            p.presets->load (i);
        }
    }
    bool keyPressed (const KeyPress& k) override
    {
        if (k == KeyPress::escapeKey)
        {
            close();
            return true;
        }
        return false;
    }
};
/** Tab drawn as a small backlit window onto the photograph of its page. */
struct Tab : Button
{
    int photoIdx;
    Tab (const String& n, int ph) : Button (n), photoIdx (ph)
    {
        setClickingTogglesState (true);
        setRadioGroupId (77);
    }
    void paintButton (Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.5f, 1);
        const bool on = getToggleState();
        glass (g, r, photoIdx, on ? 0.0f : over ? 0.22f : 0.42f, 0.55f, 4);
        if (on)
        {
            g.setColour (skin (photoIdx).accent);
            g.fillRoundedRectangle (r.getX() + 8, r.getBottom() - 4, r.getWidth() - 16, 2.5f, 1.2f);
        }
        g.setColour (on ? Colours::white : cream.withAlpha (0.88f));
        g.setFont (font (13, 1));
        g.drawText (getButtonText(), r, Justification::centred, false);
        if (hasKeyboardFocus (false))
        {
            g.setColour (cream);
            g.drawRoundedRectangle (r.reduced (1), 4, 1);
        }
    }
};

struct Root : Component
{
    EwsProcessor& p;
    OwnedArray<Tab> tabs;
    std::unique_ptr<Page> pages[10];
    int current = -1;
    std::unique_ptr<Browser> browser;
    Action prev { "<", {} }, next { ">", {} }, browse { "Presets", {} };
    Menu quality;
    Label status;
    int stamp = -1;
    bool seen = false;
    TextButton presetName;
    std::function<void (float)> setScale;
    Action scale { "100 %", {} };
    explicit Root (EwsProcessor& q) : p (q), quality (q, P::Quality, "", skin (fog).accent)
    {
        for (int i = 0; i < 10; ++i)
        {
            auto* t = tabs.add (new Tab (pageNames[i], pagePhotos[i]));
            addAndMakeVisible (t);
            t->onClick = [this, i]
            {
                show (i);
            };
        }
        for (Component* c : std::initializer_list<Component*> { &prev, &next, &browse, &quality, &status, &presetName, &scale })
            addAndMakeVisible (c);
        prev.setTitle ("Previous preset");
        next.setTitle ("Next preset");
        prev.onClick = [this]
        {
            p.presets->step (-1);
        };
        next.onClick = [this]
        {
            p.presets->step (1);
        };
        browse.onClick = presetName.onClick = [this]
        {
            toggleBrowser();
        };
        status.setFont (font (13));
        status.setColour (Label::textColourId, skin (fog).accent);
        status.setMinimumHorizontalScale (0.75f);
        scale.setTitle ("Interface size");
        scale.onClick = [this]
        {
            PopupMenu m;
            for (int s : { 50, 75, 100, 125, 150 })
                m.addItem (String (s) + " %",
                           [this, s]
                           {
                               if (setScale)
                                   setScale ((float)s / 100);
                           });
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (scale));
        };
        setSize (1200, 800);
        show (0);
    }
    void show (int i)
    {
        if (i == current)
            return;
        if (current >= 0)
            pages[current]->setVisible (false);
        current = i;
        if (pages[i] == nullptr)
        {
            pages[i] = makePage (p, i);
            addAndMakeVisible (*pages[i]);
            pages[i]->setBounds (22, 98, 1156, 690);
        }
        pages[i]->setVisible (true);
        tabs[i]->setToggleState (true, dontSendNotification);
        if (browser)
            toggleBrowser();
    }
    void toggleBrowser()
    {
        if (browser)
        {
            browser.reset();
            return;
        }
        browser = std::make_unique<Browser> (p,
                                             [this]
                                             {
                                                 MessageManager::callAsync (
                                                     [s = SafePointer<Root> (this)]
                                                     {
                                                         if (s != nullptr)
                                                             s->browser.reset();
                                                     });
                                             });
        addAndMakeVisible (*browser);
        browser->setBounds (120, 104, 960, 676);
        browser->refresh();
    }
    void resized() override
    {
        prev.setBounds (236, 13, 30, 28);
        presetName.setBounds (270, 13, 236, 28);
        next.setBounds (510, 13, 30, 28);
        browse.setBounds (546, 13, 84, 28);
        status.setBounds (642, 13, 236, 28);
        quality.setBounds (1002, 15, 86, 23);
        scale.setBounds (1096, 14, 80, 25);
        for (int i = 0; i < 10; ++i)
            tabs[i]->setBounds (22 + (int)(i * 115.6f), 54, 116, 36);
    }
    void paint (Graphics& g) override
    {
        metalSheet (g, getLocalBounds().toFloat());
        wood (g, { 0, 0, 16, 800 }, 3);
        wood (g, { 1184, 0, 16, 800 }, 8);
        g.setColour (cream);
        g.setFont (font (25, 2));
        g.drawText ("EWS", 24, 9, 56, 34, Justification::centredLeft);
        g.setFont (font (25, 1));
        g.setColour (skin (ember).accent);
        g.drawText ("4", 77, 9, 20, 34, Justification::centredLeft);
        g.setColour (muted);
        g.setFont (font (12.5f));
        g.drawText ("Four-engine", 102, 11, 130, 15, Justification::centredLeft);
        g.drawText ("wavetable synthesizer", 102, 26, 130, 15, Justification::centredLeft);
        g.setFont (font (13));
        g.setColour (cream.withAlpha (0.9f));
        g.drawText (String (p.tele.voices.load()) + " / " + P::defs()[P::Polyphony].choices[(int)p.value (P::Polyphony)], 884, 12,
                    52, 15, Justification::centredRight);
        g.drawText (String (roundToInt (p.tele.cpu * 100)) + " %", 884, 28, 52, 15, Justification::centredRight);
        g.setColour (muted);
        g.drawText ("voices", 942, 12, 52, 15, Justification::centredLeft);
        g.drawText ("CPU", 942, 28, 52, 15, Justification::centredLeft);
    }
    int lastV = -1, lastC = -1;
    void tick()
    {
        pages[current]->tick();
        if (p.statusStamp != stamp)
        {
            stamp = p.statusStamp;
            status.setText (p.status(), dontSendNotification);
        }
        presetName.setButtonText (p.presetName);
        const int v = p.tele.voices, c = roundToInt (p.tele.cpu * 100);
        if (v != lastV || c != lastC)
        {
            lastV = v;
            lastC = c;
            repaint (880, 8, 120, 40);
        }
    }
};

struct EwsEditor : AudioProcessorEditor, private Timer
{
    Look look;
    Root root;
    TooltipWindow tips { this };
    explicit EwsEditor (EwsProcessor& q) : AudioProcessorEditor (q), root (q)
    {
        setLookAndFeel (&look);
        addAndMakeVisible (root);
        setResizable (true, true);
        if (auto* c = getConstrainer())
        {
            c->setFixedAspectRatio (1.5);
            c->setSizeLimits (600, 400, 1800, 1200);
        }
        root.setScale = [this] (float s)
        {
            setSize (roundToInt (1200 * s), roundToInt (800 * s));
        };
        const int w = q.apvts.state.getProperty ("editorWidth", 1200);
        setSize (w, w * 2 / 3);
        startTimerHz (30);
    }
    ~EwsEditor() override { setLookAndFeel (nullptr); }
    void resized() override
    {
        const float s = (float)getWidth() / 1200.0f;
        root.setTransform (AffineTransform::scale (s));
        root.scale.setButtonText (String (roundToInt (s * 100)) + " %");
        static_cast<EwsProcessor&> (processor).apvts.state.setProperty ("editorWidth", getWidth(), nullptr);
    }
    void paint (Graphics& g) override { g.fillAll (metal); }
    void timerCallback() override
    {
        if (isShowing() || forceTick)
            root.tick();
    }
    bool forceTick = false;
};
} // namespace
AudioProcessorEditor* EwsProcessor::createEditor()
{
    return new EwsEditor (*this);
}
/** Used by the test program to capture every page. */
void ewsShowPage (AudioProcessorEditor& e, int page)
{
    auto& x = dynamic_cast<EwsEditor&> (e);
    if (page < 10)
        x.root.show (page);
    else if (x.root.browser == nullptr)
        x.root.toggleBrowser();
    x.root.tick();
}
