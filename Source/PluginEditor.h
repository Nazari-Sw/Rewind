#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"

namespace rw
{
namespace colours
{
    const juce::Colour background { 0xff121219 };
    const juce::Colour header     { 0xff0e0e14 };
    const juce::Colour border     { 0xff23232e };
    const juce::Colour control    { 0xff16161e };
    const juce::Colour controlOn  { 0xff1f1a2e };
    const juce::Colour outline    { 0xff2c2c3a };
    const juce::Colour display    { 0xff0b0b11 };
    const juce::Colour accent     { 0xffa77bff };
    const juce::Colour text       { 0xffe8e6f0 };
    const juce::Colour textMid    { 0xffcfcbe0 };
    const juce::Colour textDim    { 0xff9a97aa };
    const juce::Colour label      { 0xff8d8a9e };
    const juce::Colour company    { 0xffb3b0c4 };
}

juce::Font makeFont (float size, bool bold = false);

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override;
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float,
                           juce::Slider::SliderStyle, juce::Slider&) override;
};

// Muestra la forma de onda del riser y el cursor de preescucha
class RiserDisplay : public juce::Component
{
public:
    explicit RiserDisplay (RewindAudioProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void refresh();
    bool fileHover = false;
private:
    RewindAudioProcessor& proc;
    std::vector<float> peaks;
    int lastCounter = -1;
};

// Asa para arrastrar el riser a la playlist del DAW
class DragHandle : public juce::Component
{
public:
    explicit DragHandle (RewindAudioProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragging = false; }
private:
    RewindAudioProcessor& proc;
    bool dragging = false;
};
} // namespace rw

//==============================================================================
class RewindAudioProcessorEditor : public juce::AudioProcessorEditor,
                                   public juce::FileDragAndDropTarget,
                                   private juce::Timer
{
public:
    explicit RewindAudioProcessorEditor (RewindAudioProcessor&);
    ~RewindAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    void timerCallback() override;
    void setChoice (const juce::String& id, int index);
    void saveRiser();

    RewindAudioProcessor& proc;
    rw::LookAndFeel lnf;
    juce::Image titleImage, companyImage;

    juce::TextButton resetButton { "RESET" };
    juce::TextButton voxButton { "VOX" }, instButton { "INST" };
    rw::RiserDisplay display;
    juce::TextButton listenButton { "LISTEN" }, loopButton { "LOOP" }, holdButton { "HOLD" };
    juce::TextButton saveButton { "GUARDAR" };
    rw::DragHandle dragHandle;

    juce::OwnedArray<juce::TextButton> lengthButtons;
    juce::Slider lengthKnob;
    juce::Slider mixSlider, sizeSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> lengthAtt, mixAtt, sizeAtt;

    juce::TextButton phoneButton { "PHONE" }, chorusButton { "CHORUS" },
                     driveButton { "DRIVE" }, tremoloButton { "TREMOLO" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> phoneAtt, chorusAtt, driveAtt, tremoloAtt;

    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RewindAudioProcessorEditor)
};
