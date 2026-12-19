#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

class AureliaAudioProcessor : public juce::AudioProcessor
{
public:
    static constexpr int numBands = 64;

    AureliaAudioProcessor();
    ~AureliaAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    void startAnalysis();
    void cycleFreezeMode();

    bool isAnalyzing() const { return analyzing.load(); }
    int getFreezeState() const { return freezeState.load(); }
    int getEffectiveMicModel() const;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void initMicTargets();
    void updateMatchingGains(int micIndex, bool immediate = false);

    double currentSampleRate = 44100.0;

    std::atomic<bool> analyzing { false };
    std::atomic<int> freezeState { 0 };
    std::atomic<int> lockedMicModel { 0 };
    int analyzeSamplesRemaining = 0;
    int analysisBandOffset = 0;

    std::array<float, numBands> bandFreqs {};
    std::array<float, numBands> sourceEnergy {};
    std::array<float, numBands> currentGainDb {};
    std::array<float, numBands> appliedGainDb {};
    std::array<std::array<float, numBands>, 4> micTargetCurves {};

    using Filter = juce::dsp::IIR::Filter<float>;
    std::array<std::array<Filter, numBands>, 2> bandFilters;

    std::array<Filter, 2> hpfStage1;
    std::array<Filter, 2> hpfStage2;
    std::array<Filter, 2> proximityFilter;
    std::array<Filter, 2> breathShelfFilter;

    std::array<Filter, 2> deEssDetectFilter;
    std::array<Filter, 2> deEssCutFilter;
    std::array<float, 2> deEssEnv {{ 0.0f, 0.0f }};
    std::array<float, 2> broadbandEnv {{ 0.0f, 0.0f }};

    std::array<float, 2> fastTransientEnv {{ 0.0f, 0.0f }};
    std::array<float, 2> slowTransientEnv {{ 0.0f, 0.0f }};

    float lastProxVal = -999.0f;
    float lastBreathVal = -999.0f;
    int lastMicIndex = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AureliaAudioProcessor)
};
