#pragma once
#include "Theme.h"
#include "../plugin/PluginProcessor.h"

namespace morphix::ui {

class PresetBrowser : public juce::Component, private juce::ListBoxModel
{
public:
    explicit PresetBrowser (MorphixProcessor& p) : proc (p)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &search, &category, &list, &favOnly, &fav, &save, &importButton, &exportB, &close, &name, &tags })
            addAndMakeVisible (c);
        search.setTextToShowWhenEmpty ("Search name or description...", col::dim);
        search.onTextChange = [this] { filter(); };
        name.setTextToShowWhenEmpty ("Name for new preset", col::dim);
        tags.setTextToShowWhenEmpty ("Description / tags", col::dim);
        category.addItem ("All categories", 1);
        for (int i = 0; i < PresetManager::categories.size(); ++i) category.addItem (PresetManager::categories[i], i + 2);
        category.setSelectedId (1);
        category.onChange = [this] { filter(); };
        favOnly.setClickingTogglesState (true);
        favOnly.onClick = [this] { filter(); };
        fav.onClick = [this]
        {
            if (auto i = selected(); i >= 0) { proc.presets.toggleFavourite (proc.presets.all()[(size_t) i].name); filter(); }
        };
        save.onClick = [this]
        {
            const auto cat = category.getSelectedId() > 1 ? category.getText() : juce::String ("Sound Design");
            report (proc.presets.save (name.getText(), cat, tags.getText(), proc.capture()));
            if (proc.presets.indexOf (juce::File::createLegalFileName (name.getText().trim())) >= 0)
                proc.setPresetName (juce::File::createLegalFileName (name.getText().trim()));
            filter();
        };
        importButton.onClick = [this] { choose (false); };
        exportB.onClick = [this] { choose (true); };
        close.onClick = [this] { setVisible (false); };
        list.setModel (this);
        list.setRowHeight (40);
        filter();
    }

    void filter()
    {
        rows.clear();
        const auto q = search.getText().trim();
        const auto& all = proc.presets.all();
        for (int i = 0; i < (int) all.size(); ++i)
        {
            const auto& p = all[(size_t) i];
            if (category.getSelectedId() > 1 && p.category != category.getText()) continue;
            if (favOnly.getToggleState() && ! proc.presets.isFavourite (p.name)) continue;
            if (q.isNotEmpty() && ! (p.name + " " + p.description + " " + p.category).containsIgnoreCase (q)) continue;
            rows.push_back (i);
        }
        list.updateContent(); list.repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg.withAlpha (0.85f));
        card (g, box().toFloat(), 12);
        g.setColour (col::text); g.setFont (font (18.0f, true));
        g.drawText ("Preset Browser", box().reduced (18, 14).removeFromTop (24), juce::Justification::left);
        g.setColour (col::orange); g.setFont (font (11.5f));
        g.drawText (message, box().reduced (18, 4).removeFromBottom (16), juce::Justification::left);
    }
    void resized() override
    {
        auto r = box().reduced (18);
        close.setBounds (r.removeFromTop (26).removeFromRight (70));
        r.removeFromTop (10);
        auto top = r.removeFromTop (28);
        category.setBounds (top.removeFromRight (160)); top.removeFromRight (8);
        favOnly.setBounds (top.removeFromRight (100)); top.removeFromRight (8);
        search.setBounds (top);
        r.removeFromTop (8);
        auto bottom = r.removeFromBottom (68);
        list.setBounds (r.withTrimmedBottom (8));
        auto a = bottom.removeFromTop (28);
        name.setBounds (a.removeFromLeft (220)); a.removeFromLeft (8);
        save.setBounds (a.removeFromRight (90)); a.removeFromRight (8);
        tags.setBounds (a);
        bottom.removeFromTop (8);
        auto b = bottom.removeFromTop (28);
        fav.setBounds (b.removeFromLeft (140)); b.removeFromLeft (8);
        importButton.setBounds (b.removeFromLeft (90)); b.removeFromLeft (8);
        exportB.setBounds (b.removeFromLeft (90));
    }
    void mouseDown (const juce::MouseEvent& e) override { if (! box().contains (e.getPosition())) setVisible (false); }

private:
    juce::Rectangle<int> box() const { return getLocalBounds().withSizeKeepingCentre (680, 560); }
    int selected() const
    {
        const int row = list.getSelectedRow();
        return row >= 0 && row < (int) rows.size() ? rows[(size_t) row] : -1;
    }
    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel) override
    {
        if (row >= (int) rows.size()) return;
        const auto& p = proc.presets.all()[(size_t) rows[(size_t) row]];
        if (sel) { g.setColour (col::blue.withAlpha (0.25f)); g.fillRoundedRectangle (0, 1, (float) w, h - 2.0f, 5); }
        g.setColour (col::text); g.setFont (font (14.0f, true));
        g.drawText ((proc.presets.isFavourite (p.name) ? "* " : "") + p.name, 10, 3, w - 140, 18, juce::Justification::left);
        g.setColour (col::dim); g.setFont (font (11.5f));
        g.drawText (p.description, 10, 21, w - 140, 16, juce::Justification::left);
        g.setColour (col::cyan);
        g.drawText (p.category + (p.isFactory() ? "" : " (user)"), w - 130, 0, 120, h, juce::Justification::right);
    }
    void listBoxItemClicked (int, const juce::MouseEvent&) override { if (auto i = selected(); i >= 0) proc.loadPreset (i); }
    void returnKeyPressed (int) override { if (auto i = selected(); i >= 0) proc.loadPreset (i); }
    void report (const juce::Result& r) { message = r.wasOk() ? "Saved." : r.getErrorMessage(); repaint(); }

    void choose (bool exporting)
    {
        chooser = std::make_unique<juce::FileChooser> (exporting ? "Export preset" : "Import preset", juce::File(), "*.morphix");
        const auto flags = juce::FileBrowserComponent::canSelectFiles
                         | (exporting ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting
                                      : juce::FileBrowserComponent::openMode);
        chooser->launchAsync (flags, [safe = juce::Component::SafePointer<PresetBrowser> (this), exporting] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (safe == nullptr || f == juce::File()) return;
            if (exporting)
            {
                Preset p { safe->proc.presetName(), "Sound Design", safe->tags.getText(), safe->proc.capture(), {} };
                const bool ok = PresetManager::toXml (p)->writeTo (f.withFileExtension ("morphix"));
                safe->message = ok ? "Exported." : "Could not write the file.";
                safe->repaint();
            }
            else { safe->report (safe->proc.presets.importFile (f)); safe->filter(); }
        });
    }

    MorphixProcessor& proc;
    juce::TextEditor search, name, tags;
    juce::ComboBox category;
    juce::ListBox list;
    juce::TextButton favOnly { "FAVOURITES" }, fav { "TOGGLE FAVOURITE" }, save { "SAVE" }, importButton { "IMPORT" }, exportB { "EXPORT" }, close { "CLOSE" };
    std::vector<int> rows;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String message;
};
} // namespace morphix::ui
