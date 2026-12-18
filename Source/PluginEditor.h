
#pragma once
#include "PluginProcessor.h"
#include <array>

class AureliaAudioProcessorEditor : public juce::AudioProcessorEditor,
                                    private juce::Timer
{
public:
    explicit AureliaAudioProcessorEditor(AureliaAudioProcessor&);
    ~AureliaAudioProcessorEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void prepareGraphics();

    AureliaAudioProcessor& audioProcessor;
    juce::Image bgImage;

    bool lastAnalyzingState = false;
    int lastFreezeState = 0;

    // Нормализованные зоны (0..1) для 6 кнопок поверх чёрной панели
    juce::Rectangle<float> analyzeRect { 0.088f, 0.305f, 0.145f, 0.072f };
    juce::Rectangle<float> freezeRect  { 0.088f, 0.460f, 0.145f, 0.072f };

    std::array<juce::Rectangle<float>, 4> micRects {{
        { 0.830f, 0.252f, 0.105f, 0.062f }, // Shure SM7B
        { 0.830f, 0.382f, 0.105f, 0.062f }, // Neumann TLM 103
        { 0.830f, 0.512f, 0.105f, 0.062f }, // AKG C414 XLS
        { 0.830f, 0.642f, 0.105f, 0.062f }  // Neumann U 67
    }};

    struct KnobZone
    {
        juce::Point<float> center;
        float radius;
        juce::String paramId;
        juce::Image knobSprite;
    };

    std::array<KnobZone, 4> knobs {{
        { { 0.132f, 0.785f }, 0.052f, "inputGain",  {} },
        { { 0.312f, 0.755f }, 0.040f, "proximity",  {} },
        { { 0.688f, 0.755f }, 0.040f, "breath",     {} },
        { { 0.868f, 0.785f }, 0.052f, "outputGain", {} }
    }};

    int activeKnobIndex = -1;
    float dragStartY = 0.0f;
    float dragStartNormValue = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AureliaAudioProcessorEditor)
};
