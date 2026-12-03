#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

inline juce::Font tlFont (float h, bool bold = false, bool italic = false)
{
    int flags = juce::Font::plain;
    if (bold) flags |= juce::Font::bold;
    if (italic) flags |= juce::Font::italic;
    return juce::Font (juce::FontOptions (h, flags));
}

//==============================================================================
class TLLookAndFeel : public juce::LookAndFeel_V4
{
public:
    TLLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
};

//==============================================================================
class PadComp : public juce::Component
{
public:
    explicit PadComp (int idx) : index (idx) {}

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

    std::function<void (int, float)> onPress;
    std::function<void (int)> onRelease, onMenu, onDragOut;

    int index;
    float flash = 0.f;
    bool selected = false, hasSample = false;
    juce::String label;

private:
    bool down = false, draggedOut = false;
};

//==============================================================================
class TLDrumKloneEditor : public juce::AudioProcessorEditor,
                          public juce::FileDragAndDropTarget,
                          private juce::Timer
{
public:
    explicit TLDrumKloneEditor (TLDrumKloneProcessor&);
    ~TLDrumKloneEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragOver = false; repaint(); }

private:
    void timerCallback() override;
    void selectPad (int i);
    void bindControls();
    void refreshPads();
    void showPadMenu (int i);
    void chooseFile();
    void paintDisplay (juce::Graphics&, juce::Rectangle<int>);

    struct Knob
    {
        juce::Slider slider;
        juce::String label;
        juce::Colour cap;
        std::unique_ptr<juce::SliderParameterAttachment> att;
    };

    TLDrumKloneProcessor& proc;
    TLLookAndFeel laf;

    juce::TextButton loadBtn { "LOAD AUDIO" };
    std::array<Knob, 5> knobs;
    juce::Slider sensSlider;
    std::unique_ptr<juce::SliderParameterAttachment> sensAtt;
    juce::ToggleButton muteBtn { "MUTE" }, soloBtn { "SOLO" };
    juce::ComboBox chokeBox;
    std::unique_ptr<juce::ButtonParameterAttachment> muteAtt, soloAtt;
    std::unique_ptr<juce::ComboBoxParameterAttachment> chokeAtt;
    std::array<std::unique_ptr<PadComp>, tl::kNumPads> pads;
    std::unique_ptr<juce::FileChooser> chooser;

    int selected = 0;
    bool dragOver = false;
    int lastPadsVersion = -1, lastViewVersion = -1, lastState = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TLDrumKloneEditor)
};
