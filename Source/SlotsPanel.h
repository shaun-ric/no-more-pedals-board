#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

#include "Core/Library.h"
#include "Theme.h"

// The footswitch buttons, on the Setlist tab: for the selected setlist entry (a song), which scene preset each
// button recalls. The number of buttons, their labels and their MIDI learn are set on the Setup tab
// (Footswitch layout, README section 55); the bindings are global, so they are learned once.
class SlotsPanel : public juce::Component
{
public:
    std::function<void (int slotIndex, const juce::String& presetId)> onAssign;  // slotIndex from 0; empty = nothing

    explicit SlotsPanel (Library& lib) : library (lib)
    {
        assignLabel.setText ("Scene presets the selected entry's buttons recall (the buttons' layout, labels and MIDI are on the Setup tab):",
                             juce::dontSendNotification);
        assignLabel.setColour (juce::Label::textColourId, theme::textDim);
        addAndMakeVisible (assignLabel);
        setCount (8);
    }

    static constexpr int maxSlots = 20;

    int count() const noexcept { return slotCount; }

    // The buttons' labels from the footswitch layout ("1", "A"...): one per button.
    void setLabels (const juce::StringArray& newLabels)
    {
        labelsText = newLabels;
        for (size_t k = 0; k < labels.size(); ++k)
            labels[k]->setText (labelFor ((int) k), juce::dontSendNotification);
    }

    void setCount (int n)
    {
        n = juce::jlimit (1, maxSlots, n);
        if (n == slotCount && ! combos.empty())
            return;
        slotCount = n;

        labels.clear();
        combos.clear();

        for (int k = 0; k < n; ++k)
        {
            auto l = std::make_unique<juce::Label>();
            l->setText (labelFor (k), juce::dontSendNotification);
            l->setJustificationType (juce::Justification::centredRight);
            l->setFont (theme::font (theme::type::secondary));
            addAndMakeVisible (*l);
            labels.push_back (std::move (l));

            auto c = std::make_unique<juce::ComboBox>();
            c->setScrollWheelEnabled (false);
            c->onChange = [this, k]
            {
                if (suppress)
                    return;

                const int id = combos[(size_t) k]->getSelectedId();
                if (onAssign)
                    onAssign (k, id >= 2 && id - 2 < presetIds.size() ? presetIds[id - 2] : juce::String());
            };
            addAndMakeVisible (*c);
            combos.push_back (std::move (c));
        }

        fillCombos();
        resized();
    }

    // The entry whose buttons are shown (null when none is selected).
    void setEntry (const SetlistEntry* entry)
    {
        hasEntry = entry != nullptr;
        entryScene = entry != nullptr ? entry->scene : juce::String();
        entrySlots = entry != nullptr ? entry->slots : std::vector<juce::String>();
        fillCombos();
    }

    void refresh() {}

    // Height needed for `width` (and lays the parts out when apply is true).
    int layout (int width, bool apply)
    {
        int y = 4;
        const int h = 28, gap = 6;

        if (apply)
            assignLabel.setBounds (0, y, width, h);
        y += h;

        const int aCols = width > 700 ? 2 : 1;
        const int aW = (width - gap * (aCols - 1)) / aCols;
        for (int k = 0; k < slotCount; ++k)
            if (apply)
            {
                const int x = (k % aCols) * (aW + gap);
                const int yy = y + (k / aCols) * (h + gap);
                labels[(size_t) k]->setBounds (x, yy, 44, h);
                combos[(size_t) k]->setBounds (x + 50, yy, aW - 50, h);
            }
        y += ((slotCount + aCols - 1) / aCols) * (h + gap);

        return y + 4;
    }

    void resized() override { layout (getWidth(), true); }

private:
    juce::String labelFor (int k) const
    {
        return k < labelsText.size() && labelsText[k].isNotEmpty() ? labelsText[k] : juce::String (k + 1);
    }

    void fillCombos()
    {
        presetIds.clear();
        std::vector<ScenePreset> presets;
        if (hasEntry)
            presets = library.listScenePresets (entryScene);

        suppress = true;

        for (size_t k = 0; k < combos.size(); ++k)
        {
            auto& c = *combos[k];
            c.clear (juce::dontSendNotification);
            c.setEnabled (hasEntry);
            c.addItem (hasEntry ? "(nothing)" : "(select an entry above)", 1);

            presetIds.clear();
            int item = 2;
            for (const auto& p : presets)
            {
                c.addItem (p.name, item++);
                presetIds.add (p.id);
            }

            const juce::String wanted = k < entrySlots.size() ? entrySlots[k] : juce::String();
            const int index = wanted.isEmpty() ? -1 : presetIds.indexOf (wanted);
            c.setSelectedId (index >= 0 ? index + 2 : 1, juce::dontSendNotification);
        }

        suppress = false;
    }

    Library& library;

    int slotCount = 0;
    bool hasEntry = false, suppress = false;
    juce::String entryScene;
    std::vector<juce::String> entrySlots;
    juce::StringArray presetIds, labelsText;

    juce::Label assignLabel;
    std::vector<std::unique_ptr<juce::Label>> labels;
    std::vector<std::unique_ptr<juce::ComboBox>> combos;
};
