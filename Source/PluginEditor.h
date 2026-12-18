#pragma once
#include "PluginProcessor.h"
#include <array>
#include <memory>

class InvisibleLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override {}
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override {}
    void drawRotarySlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override {}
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
    void prepareGraphics();

    AureliaAudioProcessor& audioProcessor;
    InvisibleLookAndFeel invisibleLnf;
    juce::Image bgImage;

    juce::TextButton analyzeBtn;
    juce::TextButton freezeBtn;
    std::array<juce::TextButton, 4> micBtns;

    std::array<juce::Slider, 4> sliders;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 4> attachments;

    struct KnobZone
    {
        juce::Point<float> center;
        float radius;
        juce::String paramId;
        juce::Image knobSprite;
    };

    std::array<KnobZone, 4> knobs {{
        { { 0.130f, 0.785f }, 0.048f, "inputGain",  {} },
        { { 0.365f, 0.745f }, 0.036f, "proximity",  {} },
        { { 0.650f, 0.745f }, 0.036f, "breath",     {} },
        { { 0.865f, 0.785f }, 0.048f, "outputGain", {} }
    }};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AureliaAudioProcessorEditor)
};
