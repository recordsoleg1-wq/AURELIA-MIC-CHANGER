#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

class AureliaAudioProcessor : public juce::AudioProcessor
{
public:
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

    juce::AudioProcessorValueTreeState apvts;

    void startAnalysis();
    void cycleFreezeMode();

    bool isAnalyzing() const noexcept { return analyzing.load(); }
    int getFreezeState() const noexcept { return freezeState.load(); } // 0=off, 1=profile frozen, 2=profile+mic frozen
    int getEffectiveMicModel() const noexcept;

private:
    static constexpr int numBands = 64;

    double currentSampleRate = 44100.0;

    std::atomic<bool> analyzing { false };
    std::atomic<int> freezeState { 0 };
    std::atomic<int> lockedMicModel { 0 };

    int analysisSamplesTarget = 0;
    int analysisSamplesCount = 0;

    std::array<float, numBands> bandFreqs {};
    std::array<double, numBands> accumEnergy {};
    std::array<float, numBands> capturedProfileDb {};
    std::array<float, numBands> currentAppliedGainsDb {};

    // 64-полосный психоакустический анализатор и корректирующий эквалайзер (ERB-шкала)
    std::array<juce::dsp::IIR::Filter<float>, numBands> analysisFilters {};
    std::array<juce::dsp::IIR::Filter<float>, numBands> matchFiltersL {};
    std::array<juce::dsp::IIR::Filter<float>, numBands> matchFiltersR {};

    // Блок физического приближения (Proximity), дыхания (Breath) и ленточной шелковистости верха
    juce::dsp::IIR::Filter<float> proximityFilterL, proximityFilterR;
    juce::dsp::IIR::Filter<float> chestResonanceL, chestResonanceR;
    juce::dsp::IIR::Filter<float> breathBandL, breathBandR;
    juce::dsp::IIR::Filter<float> tapeAirShelfL, tapeAirShelfR;

    float lowEnvL = 0.0f, lowEnvR = 0.0f;
    float highEnvL = 0.0f, highEnvR = 0.0f;
    float breathEnvL = 0.0f, breathEnvR = 0.0f;
    float tapeSlewL = 0.0f, tapeSlewR = 0.0f;
    int lastAppliedMicModel = -1;

    void initPsychoacousticBands();
    void updateMatchingFilters(int micModel);
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AureliaAudioProcessor)
};
