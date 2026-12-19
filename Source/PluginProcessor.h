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
    int getFreezeState() const { return freezeState.load(); } // 0 = off, 1 = profile frozen, 2 = full mic locked
    int getEffectiveMicModel() const;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void initMicTargets();
    void updateMatchingGains(int micIndex);

    double currentSampleRate = 44100.0;

    std::atomic<bool> analyzing { false };
    std::atomic<int> freezeState { 0 };
    std::atomic<int> lockedMicModel { 0 };
    int analyzeSamplesRemaining = 0;

    std::array<float, numBands> bandFreqs {};
    std::array<float, numBands> sourceEnergy {};
    std::array<float, numBands> currentGainDb {};
    std::array<std::array<float, numBands>, 4> micTargetCurves {};

    using Filter = juce::dsp::IIR::Filter<float>;
    std::array<std::array<Filter, numBands>, 2> bandFilters;

    // 80 Hz HPF (3-й порядок: 2-й + 1-й = 18 дБ/окт), Proximity, De-Harsh (Ч/Щ 3.6 кГц), Air (Breath)
    std::array<Filter, 2> hpfStage1;
    std::array<Filter, 2> hpfStage2;
    std::array<Filter, 2> proximityFilter;
    std::array<Filter, 2> deHarshFilter;
    std::array<Filter, 2> breathShelfFilter;
    std::array<float, 2> deHarshEnv {{ 0.0f, 0.0f }};

    float lastProxVal = -999.0f;
    float lastBreathVal = -999.0f;
    int lastMicIndex = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AureliaAudioProcessor)
};
