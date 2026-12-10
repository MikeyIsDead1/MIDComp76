#pragma once
#include "PluginProcessor.h"
#include "Widgets.h"

class CrayonLookAndFeel : public juce::LookAndFeel_V4
{
public:
    CrayonLookAndFeel();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    juce::Font getPopupMenuFont() override;
};

class MIDCompEditor : public juce::AudioProcessorEditor,
                      private juce::ChangeListener,
                      private juce::Timer
{
public:
    explicit MIDCompEditor (MIDCompProcessor&);
    ~MIDCompEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void timerCallback() override;
    void refresh();
    void showPresetMenu();
    void showMainMenu();
    void saveToFile();
    void loadFromFile();
    void showError (const juce::String& msg);

    MIDCompProcessor& proc;
    CrayonLookAndFeel lnf;

    // toolbar
    widgets::IconButton undoBtn { widgets::IconButton::Undo, juce::Colour (0xffbfe3ff) },
                        redoBtn { widgets::IconButton::Redo, juce::Colour (0xffbfe3ff) },
                        prevBtn { widgets::IconButton::Prev, juce::Colour (0xffc9f0b0) },
                        nextBtn { widgets::IconButton::Next, juce::Colour (0xffc9f0b0) },
                        menuBtn { widgets::IconButton::Menu, juce::Colour (0xffe6d0ff) };
    juce::TextButton abBtn { "A -> B" }, setupBtn { "Setup A" }, saveBtn { "Save" };
    widgets::PresetBar presetBar;

    // faceplate
    widgets::Knob inputKnob, outputKnob, attackKnob, releaseKnob;
    widgets::IndexButton ratio20, ratio12, ratio8, ratio4, ratioAll;
    widgets::IndexButton meterGR, meter8, meter4, meterOff;
    widgets::VUMeter vu;
    widgets::FlipButton powerBtn;

    float needle = 0.0f;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tooltipWindow { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MIDCompEditor)
};
