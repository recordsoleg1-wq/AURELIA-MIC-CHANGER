#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

AureliaAudioProcessor::AureliaAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout())
{
    for (int i = 0; i < numBands; ++i)
    {
        float t = static_cast<float>(i) / static_cast<float>(numBands - 1);
        float erbMin = 21.4f * std::log10(0.00437f * 35.0f + 1.0f);
        float erbMax = 21.4f * std::log10(0.00437f * 19500.0f + 1.0f);
        float erb = erbMin + t * (erbMax - erbMin);
        bandFreqs[i] = (std::pow(10.0f, erb / 21.4f) - 1.0f) / 0.00437f;
        sourceEnergy[i] = 1e-5f;
        currentGainDb[i] = 0.0f;
    }
    initMicTargets();
}

juce::AudioProcessorValueTreeState::ParameterLayout AureliaAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("inputGain", 1), "Input Gain",
        juce::NormalisableRange<float>(-18.0f, 18.0f, 0.1f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("proximity", 1), "Proximity",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("breath", 1), "Breath",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("outputGain", 1), "Output Gain",
        juce::NormalisableRange<float>(-18.0f, 18.0f, 0.1f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("micModel", 1), "Mic Model",
        juce::StringArray { "Shure SM7B", "Neumann TLM 103", "AKG C414 XLS", "Neumann U 67" }, 0));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID("hpf80", 1), "80 Hz HPF", false));

    return { params.begin(), params.end() };
}

void AureliaAudioProcessor::initMicTargets()
{
    for (int i = 0; i < numBands; ++i)
    {
        float f = bandFreqs[i];
        float logF = std::log10(f);

        // Общая добавка плотного грудного "тела" (110 - 290 Гц) для всех моделей
        float bodyBoost = 2.4f * std::exp(-std::pow((logF - 2.26f) / 0.24f, 2.0f));
        // Мягкое приглушение шипящих "Ч / Щ" (2.8 - 4.6 кГц)
        float chShDip = -2.2f * std::exp(-std::pow((logF - 3.56f) / 0.14f, 2.0f));

        // 0: Shure SM7B — плотный грудной низ, бархатная середина, комфортный верх
        float sm7b = bodyBoost * 1.15f
                   + 2.6f * std::exp(-std::pow((logF - 2.15f) / 0.26f, 2.0f))
                   - 1.8f * std::exp(-std::pow((logF - 2.65f) / 0.22f, 2.0f))
                   + 2.5f * std::exp(-std::pow((logF - 3.45f) / 0.18f, 2.0f))
                   + chShDip * 0.85f
                   - 3.8f * (1.0f / (1.0f + std::exp(-(logF - 4.02f) / 0.08f)));

        // 1: Neumann TLM 103 — фирменный открытый шёлк + добавленное тело и чистые "ч/щ"
        float tlm103 = bodyBoost * 1.05f
                     + 1.6f * std::exp(-std::pow((logF - 2.05f) / 0.24f, 2.0f))
                     - 1.2f * std::exp(-std::pow((logF - 2.85f) / 0.20f, 2.0f))
                     + chShDip * 1.15f
                     + 4.4f * (1.0f / (1.0f + std::exp(-(logF - 3.82f) / 0.12f)));

        // 2: AKG C414 XLS — усиленное тело (чтобы не звучал тонко) + ясная детальность
        float c414 = bodyBoost * 1.35f
                   + 1.4f * std::exp(-std::pow((logF - 2.22f) / 0.25f, 2.0f))
                   + 2.1f * std::exp(-std::pow((logF - 3.65f) / 0.20f, 2.0f))
                   + chShDip * 1.05f
                   + 3.0f * (1.0f / (1.0f + std::exp(-(logF - 3.92f) / 0.10f)));

        // 3: Neumann U 67 — густая ламповая теплота, телесная нижняя середина и шёлковый спад
        float u67 = bodyBoost * 1.25f
                  + 2.8f * std::exp(-std::pow((logF - 2.28f) / 0.28f, 2.0f))
                  + 1.6f * std::exp(-std::pow((logF - 3.38f) / 0.20f, 2.0f))
                  + chShDip * 0.95f
                  - 2.2f * (1.0f / (1.0f + std::exp(-(logF - 4.05f) / 0.09f)));

        micTargetCurves[0][i] = sm7b;
        micTargetCurves[1][i] = tlm103;
        micTargetCurves[2][i] = c414;
        micTargetCurves[3][i] = u67;
    }
}

void AureliaAudioProcessor::prepareToPlay(double sampleRate, int)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    juce::dsp::ProcessSpec spec { currentSampleRate, 512, 1 };

    for (int ch = 0; ch < 2; ++ch)
    {
        hpfStage1[ch].prepare(spec);
        hpfStage2[ch].prepare(spec);
        hpfStage1[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makeHighPass(currentSampleRate, 80.0f, 0.707f);
        hpfStage2[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makeFirstOrderHighPass(currentSampleRate, 80.0f);

        proximityFilter[ch].prepare(spec);
        deHarshFilter[ch].prepare(spec);
        breathShelfFilter[ch].prepare(spec);
        deHarshEnv[ch] = 0.0f;

        for (int b = 0; b < numBands; ++b)
        {
            bandFilters[ch][b].prepare(spec);
            float f = juce::jlimit(25.0f, static_cast<float>(currentSampleRate * 0.45), bandFreqs[b]);
            bandFilters[ch][b].coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter(
                currentSampleRate, f, 4.5f, 1.0f);
        }
    }

    lastProxVal = -999.0f;
    lastBreathVal = -999.0f;
    lastMicIndex = -1;
}

void AureliaAudioProcessor::releaseResources() {}

bool AureliaAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::mono()
        || layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void AureliaAudioProcessor::startAnalysis()
{
    freezeState.store(0);
    analyzing.store(true);
    analyzeSamplesRemaining = static_cast<int>(currentSampleRate * 4.5);
    for (int i = 0; i < numBands; ++i)
        sourceEnergy[i] = 1e-5f;
}

void AureliaAudioProcessor::cycleFreezeMode()
{
    if (analyzing.load())
    {
        analyzing.store(false);
        freezeState.store(1);
        return;
    }

    int cur = freezeState.load();
    int next = (cur + 1) % 3;
    if (next == 2)
    {
        int currentMic = static_cast<int>(apvts.getRawParameterValue("micModel")->load());
        lockedMicModel.store(currentMic);
    }
    freezeState.store(next);
}

int AureliaAudioProcessor::getEffectiveMicModel() const
{
    if (freezeState.load() == 2)
        return lockedMicModel.load();
    return static_cast<int>(apvts.getRawParameterValue("micModel")->load());
}

void AureliaAudioProcessor::updateMatchingGains(int micIndex)
{
    float avgSource = 0.0f;
    for (int i = 8; i < 48; ++i)
        avgSource += sourceEnergy[i];
    avgSource /= 40.0f;

    float avgSourceDb = 20.0f * std::log10(std::max(avgSource, 1e-6f));

    for (int b = 0; b < numBands; ++b)
    {
        float bandDb = 20.0f * std::log10(std::max(sourceEnergy[b], 1e-6f));
        float relSourceDb = bandDb - avgSourceDb;

        float desiredCorrection = micTargetCurves[micIndex][b] - relSourceDb * 0.55f;
        desiredCorrection = juce::jlimit(-9.0f, 9.0f, desiredCorrection);

        currentGainDb[b] = currentGainDb[b] * 0.85f + desiredCorrection * 0.15f;
        float linearGain = juce::Decibels::decibelsToGain(currentGainDb[b]);

        float f = juce::jlimit(25.0f, static_cast<float>(currentSampleRate * 0.45), bandFreqs[b]);
        auto coeffs = juce::dsp::IIR::Coefficients<float>::makePeakFilter(
            currentSampleRate, f, 4.5f, linearGain);

        bandFilters[0][b].coefficients = coeffs;
        bandFilters[1][b].coefficients = coeffs;
    }
}

void AureliaAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numChannels = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();
    if (numChannels == 0 || numSamples == 0)
        return;

    float inGainDb  = apvts.getRawParameterValue("inputGain")->load();
    float proxDb    = apvts.getRawParameterValue("proximity")->load();
    float breathDb  = apvts.getRawParameterValue("breath")->load();
    float outGainDb = apvts.getRawParameterValue("outputGain")->load();
    bool hpfEnabled = apvts.getRawParameterValue("hpf80")->load() > 0.5f;
    int micIndex    = juce::jlimit(0, 3, getEffectiveMicModel());

    float inGainLin  = juce::Decibels::decibelsToGain(inGainDb);
    float outGainLin = juce::Decibels::decibelsToGain(outGainDb);

    if (std::abs(proxDb - lastProxVal) > 0.05f)
    {
        lastProxVal = proxDb;
        auto proxCoeffs = juce::dsp::IIR::Coefficients<float>::makeLowShelf(
            currentSampleRate, 165.0f, 0.72f, juce::Decibels::decibelsToGain(proxDb));
        proximityFilter[0].coefficients = proxCoeffs;
        proximityFilter[1].coefficients = proxCoeffs;
    }

    if (std::abs(breathDb - lastBreathVal) > 0.05f)
    {
        lastBreathVal = breathDb;
        auto breathCoeffs = juce::dsp::IIR::Coefficients<float>::makeHighShelf(
            currentSampleRate, 9200.0f, 0.68f, juce::Decibels::decibelsToGain(breathDb));
        breathShelfFilter[0].coefficients = breathCoeffs;
        breathShelfFilter[1].coefficients = breathCoeffs;
    }

    // 1. Входной гейн и отключаемый обрезной фильтр 80 Гц (18 дБ/окт)
    buffer.applyGain(inGainLin);

    if (hpfEnabled)
    {
        for (int ch = 0; ch < std::min(numChannels, 2); ++ch)
        {
            float* data = buffer.getWritePointer(ch);
            for (int n = 0; n < numSamples; ++n)
            {
                              float s = hpfStage1[ch].processSample(data[n]);
                data[n] = hpfStage2[ch].processSample(s);
            }
        }
    }

    // 2. Анализ спектра (4.5 сек) или плавная адаптация
    int fState = freezeState.load();
    bool isAnalysingNow = analyzing.load();

    if (isAnalysingNow || fState == 0)
    {
        const float* ch0 = buffer.getReadPointer(0);
        float blockRms = 0.0f;
        for (int n = 0; n < numSamples; ++n)
            blockRms += ch0[n] * ch0[n];
        blockRms = std::sqrt(blockRms / static_cast<float>(numSamples));

        if (blockRms > 0.002f)
        {
            float alpha = isAnalysingNow ? 0.08f : 0.008f;
            for (int b = 0; b < numBands; b += 2)
            {
                float f = bandFreqs[b];
              float w = 2.0f * juce::MathConstants<float>::pi * f / static_cast<float>(currentSampleRate);
                float coeff = 2.0f * std::cos(w);
                float q1 = 0.0f, q2 = 0.0f;
                for (int n = 0; n < numSamples; ++n)
                {
                    float q0 = coeff * q1 - q2 + ch0[n];
                    q2 = q1;
                    q1 = q0;
                }
                float mag = std::sqrt(std::max(0.0f, q1 * q1 + q2 * q2 - q1 * q2 * coeff)) / static_cast<float>(numSamples);
                sourceEnergy[b] = sourceEnergy[b] * (1.0f - alpha) + mag * alpha;
                if (b + 1 < numBands)
                    sourceEnergy[b + 1] = sourceEnergy[b];
            }
            updateMatchingGains(micIndex);
        }

        if (isAnalysingNow)
        {
            analyzeSamplesRemaining -= numSamples;
            if (analyzeSamplesRemaining <= 0)
            {
                analyzing.store(false);
                freezeState.store(1);
                updateMatchingGains(micIndex);
            }
        }
    }
    else if (micIndex != lastMicIndex)
    {
        updateMatchingGains(micIndex);
    }
    lastMicIndex = micIndex;

    // 3. 64-полосный ERB-движок + Proximity + динамическое смягчение "Ч/Щ" (3.65 кГц) + Breath
    for (int ch = 0; ch < std::min(numChannels, 2); ++ch)
    {
        float* data = buffer.getWritePointer(ch);

        for (int b = 0; b < numBands; ++b)
        {
            if (std::abs(currentGainDb[b]) > 0.12f)
            {
                for (int n = 0; n < numSamples; ++n)
                    data[n] = bandFilters[ch][b].processSample(data[n]);
            }
        }

        float blockPeak = 0.0f;
        for (int n = 0; n < numSamples; ++n)
            blockPeak = std::max(blockPeak, std::abs(data[n]));

        deHarshEnv[ch] = deHarshEnv[ch] * 0.75f + blockPeak * 0.25f;
        float harshCutDb = -1.2f - juce::jlimit(0.0f, 3.2f, deHarshEnv[ch] * 6.5f);
        deHarshFilter[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter(
            currentSampleRate, 3650.0f, 2.2f, juce::Decibels::decibelsToGain(harshCutDb));

        for (int n = 0; n < numSamples; ++n)
        {
            float s = proximityFilter[ch].processSample(data[n]);
            s = deHarshFilter[ch].processSample(s);
            s = breathShelfFilter[ch].processSample(s);

            if (breathDb > 0.5f)
            {
                float airDrive = juce::jlimit(0.0f, 1.0f, breathDb / 12.0f) * 0.045f;
                s += airDrive * std::tanh(s * 2.2f) - airDrive * s;
            }

            data[n] = std::tanh(s * 0.94f) * 1.05f * outGainLin;
        }
    }

    if (numChannels == 2 && buffer.getRMSLevel(1, 0, numSamples) < 1e-6f && buffer.getRMSLevel(0, 0, numSamples) > 1e-6f)
        buffer.copyFrom(1, 0, buffer, 0, 0, numSamples);
}

juce::AudioProcessorEditor* AureliaAudioProcessor::createEditor()
{
    return new AureliaAudioProcessorEditor(*this);
}

void AureliaAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void AureliaAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xmlState));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AureliaAudioProcessor();
}

