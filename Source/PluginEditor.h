#pragma once
#include "PluginProcessor.h"
#include <array>
#include <memory>

class AureliaLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour&, bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;
    void drawButtonText(juce::Graphics& g, juce::TextButton& button,
                        bool, bool) override;
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPosProportional, float rotaryStartAngle,
                          float rotaryEndAngle, juce::Slider& slider) override;
};

class AureliaAudioProcessorEditor : public juce::AudioProcessorEditor,
                                    private juce::Timer
{
public:
    explicit AureliaAudioProcessorEditor(AureliaAudioProcessor&);
    ~AureliaAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    AureliaAudioProcessor& audioProcessor;
    AureliaLookAndFeel aureliaLnf;

    juce::TextButton analyzeBtn { "ANALYZE" };
    juce::TextButton freezeBtn  { "FREEZE" };
    juce::TextButton hpfBtn     { "80 HZ HPF" };

    std::array<juce::TextButton, 4> micBtns {{
        juce::TextButton("SHURE SM7B"),
        juce::TextButton("NEUMANN TLM 103"),
        juce::TextButton("AKG C414 XLS"),
        juce::TextButton("NEUMANN U 67")
    }};

    std::array<juce::Slider, 4> sliders;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 4> attachments;

    const std::array<juce::String, 4> paramIds { "inputGain", "proximity", "breath", "outputGain" };
    const std::array<juce::String, 4> knobLabels { "INPUT", "PROXIMITY", "BREATH", "OUTPUT" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AureliaAudioProcessorEditor)
};
