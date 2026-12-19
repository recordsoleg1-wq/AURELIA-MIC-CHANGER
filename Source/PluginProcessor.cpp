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
        float erbMin = 21.4f * std::log10(0.00437f * 40.0f + 1.0f);
        float erbMax = 21.4f * std::log10(0.00437f * 19500.0f + 1.0f);
        float erb = erbMin + t * (erbMax - erbMin);
        bandFreqs[i] = (std::pow(10.0f, erb / 21.4f) - 1.0f) / 0.00437f;
        sourceEnergy[i] = 1e-5f;
        currentGainDb[i] = 0.0f;
        appliedGainDb[i] = -999.0f;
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

        // 0: Shure SM7B — плотный грудной низ (130-200 Гц), презенс 3.2 кГц (+2.4 дБ), мягкий спад >10 кГц
        float sm7b = 2.5f * std::exp(-std::pow((logF - 2.18f) / 0.30f, 2.0f))
                   - 1.0f * std::exp(-std::pow((logF - 2.75f) / 0.25f, 2.0f))
                   + 2.4f * std::exp(-std::pow((logF - 3.51f) / 0.22f, 2.0f))
                   - 3.8f * (1.0f / (1.0f + std::exp(-(logF - 4.02f) / 0.09f)));

        // 1: Neumann TLM 103 — ровная полка до 5 кГц + фирменный гладкий подъём +4 дБ выше 6 кГц (капсюль K103)
        float tlm103 = 1.2f * std::exp(-std::pow((logF - 2.12f) / 0.28f, 2.0f))
                     + 4.1f * (1.0f / (1.0f + std::exp(-(logF - 3.80f) / 0.11f)));

        // 2: AKG C414 XLS — нейтральная линейность с телом и деликатным +2 дБ воздухом 10-18 кГц
        float c414 = 1.5f * std::exp(-std::pow((logF - 2.20f) / 0.32f, 2.0f))
                   + 0.7f * std::exp(-std::pow((logF - 3.70f) / 0.25f, 2.0f))
                   + 2.0f * (1.0f / (1.0f + std::exp(-(logF - 3.98f) / 0.10f)));

        // 3: Neumann U 67 — густое ламповое тело (140-320 Гц), де-эмфазис K67 и бархатный верх
        float u67 = 2.7f * std::exp(-std::pow((logF - 2.26f) / 0.32f, 2.0f))
                  + 1.2f * std::exp(-std::pow((logF - 3.35f) / 0.24f, 2.0f))
                  - 2.4f * (1.0f / (1.0f + std::exp(-(logF - 4.06f) / 0.09f)));

        micTargetCurves[0][i] = sm7b;
        micTargetCurves[1][i] = tlm103;
        micTargetCurves[2][i] = c414;
        micTargetCurves[3][i] = u67;
    }
}

void AureliaAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    juce::uint32 maxBlock = samplesPerBlock > 0 ? static_cast<juce::uint32>(samplesPerBlock) : 512;
    juce::dsp::ProcessSpec spec { currentSampleRate, maxBlock, 1 };

    for (int ch = 0; ch < 2; ++ch)
    {
        hpfStage1[ch].prepare(spec);
        hpfStage1[ch].reset();
        hpfStage1[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makeHighPass(currentSampleRate, 80.0f, 0.707f);

        hpfStage2[ch].prepare(spec);
        hpfStage2[ch].reset();
        hpfStage2[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makeHighPass(currentSampleRate, 80.0f, 0.707f);

        proximityFilter[ch].prepare(spec);
        proximityFilter[ch].reset();

        breathShelfFilter[ch].prepare(spec);
        breathShelfFilter[ch].reset();

        deEssDetectFilter[ch].prepare(spec);
        deEssDetectFilter[ch].reset();
        deEssDetectFilter[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass(currentSampleRate, 6200.0f, 1.4f);

        deEssCutFilter[ch].prepare(spec);
        deEssCutFilter[ch].reset();
        deEssCutFilter[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter(currentSampleRate, 6200.0f, 1.8f, 1.0f);

        deEssEnv[ch] = 0.0f;
        broadbandEnv[ch] = 0.0f;
        fastTransientEnv[ch] = 0.0f;
        slowTransientEnv[ch] = 0.0f;

        for (int b = 0; b < numBands; ++b)
        {
            bandFilters[ch][b].prepare(spec);
            bandFilters[ch][b].reset();
            float f = juce::jlimit(30.0f, static_cast<float>(currentSampleRate * 0.45), bandFreqs[b]);
            bandFilters[ch][b].coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter(
                currentSampleRate, f, 9.5f, 1.0f);
            appliedGainDb[b] = 0.0f;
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
    analysisBandOffset = 0;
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
   void AureliaAudioProcessor::updateMatchingGains(int micIndex, bool immediate)
{
    float avgSource = 0.0f;
    for (int i = 10; i < 46; ++i)
        avgSource += sourceEnergy[i];
    avgSource /= 36.0f;

    float avgSourceDb = 20.0f * std::log10(std::max(avgSource, 1e-6f));
    float blend = immediate ? 1.0f : 0.25f;

    for (int b = 0; b < numBands; ++b)
    {
        float f = bandFreqs[b];
        float bandDb = 20.0f * std::log10(std::max(sourceEnergy[b], 1e-6f));
        float octavesFrom1k = std::log2(std::max(f, 35.0f) / 1000.0f);
        float expectedTiltDb = -4.2f * octavesFrom1k;
        float relSourceDb = (bandDb - avgSourceDb) - expectedTiltDb;

        // Выше 4.5 кГц авто-анализатор не задирает верх, а работает только на выравнивание резонансов
        float sourceComp = -relSourceDb * 0.22f;
        if (f > 4500.0f && sourceComp > 0.0f)
            sourceComp = 0.0f;

        // Масштабируем на 0.36, чтобы сумма перекрывающихся ERB-полос давала точные паспортные дБ без горба на 6-10 кГц
        float desiredCorrection = (micTargetCurves[micIndex][b] + sourceComp) * 0.36f;
        desiredCorrection = juce::jlimit(-2.8f, 2.8f, desiredCorrection);

        currentGainDb[b] = currentGainDb[b] * (1.0f - blend) + desiredCorrection * blend;

        if (immediate || std::abs(currentGainDb[b] - appliedGainDb[b]) > 0.08f)
        {
            appliedGainDb[b] = currentGainDb[b];
            float linearGain = juce::Decibels::decibelsToGain(appliedGainDb[b]);
            float safeF = juce::jlimit(30.0f, static_cast<float>(currentSampleRate * 0.45), f);
            auto coeffs = juce::dsp::IIR::Coefficients<float>::makePeakFilter(
                currentSampleRate, safeF, 9.5f, linearGain);

            bandFilters[0][b].coefficients = coeffs;
            bandFilters[1][b].coefficients = coeffs;
        }
    }
}

            appliedGainDb[b] = currentGainDb[b];
            float linearGain = juce::Decibels::decibelsToGain(appliedGainDb[b]);
            float f = juce::jlimit(30.0f, static_cast<float>(currentSampleRate * 0.45), bandFreqs[b]);
            auto coeffs = juce::dsp::IIR::Coefficients<float>::makePeakFilter(
                currentSampleRate, f, 9.5f, linearGain);

            bandFilters[0][b].coefficients = coeffs;
            bandFilters[1][b].coefficients = coeffs;
        }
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
            currentSampleRate, 155.0f, 0.707f, juce::Decibels::decibelsToGain(proxDb));
        proximityFilter[0].coefficients = proxCoeffs;
        proximityFilter[1].coefficients = proxCoeffs;
    }

    if (std::abs(breathDb - lastBreathVal) > 0.05f)
    {
        lastBreathVal = breathDb;
        auto breathCoeffs = juce::dsp::IIR::Coefficients<float>::makeHighShelf(
            currentSampleRate, 9500.0f, 0.707f, juce::Decibels::decibelsToGain(breathDb));
        breathShelfFilter[0].coefficients = breathCoeffs;
        breathShelfFilter[1].coefficients = breathCoeffs;
    }

    buffer.applyGain(inGainLin);

    int activeChannels = std::min(numChannels, 2);

    // 1. Обрезной фильтр 80 Hz HPF (24 дБ/окт) блочной обработкой
    if (hpfEnabled)
    {
        for (int ch = 0; ch < activeChannels; ++ch)
        {
            auto chBlock = juce::dsp::AudioBlock<float>(buffer).getSingleChannelBlock(static_cast<size_t>(ch));
            juce::dsp::ProcessContextReplacing<float> ctx(chBlock);
            hpfStage1[ch].process(ctx);
            hpfStage2[ch].process(ctx);
        }
    }

    int fState = freezeState.load();
    bool isAnalysingNow = analyzing.load();

    if (micIndex != lastMicIndex)
    {
        updateMatchingGains(micIndex, true);
        lastMicIndex = micIndex;
    }

    // 2. Порционный анализ 64 полос ERB (по 16 полос за буфер — минимальная нагрузка на CPU)
    if (isAnalysingNow || fState == 0)
    {
        const float* ch0 = buffer.getReadPointer(0);
        float blockRms = buffer.getRMSLevel(0, 0, numSamples);

        if (blockRms > 0.0015f)
        {
            float alpha = isAnalysingNow ? 0.14f : 0.025f;
            int endBand = std::min(numBands, analysisBandOffset + 16);

            for (int b = analysisBandOffset; b < endBand; ++b)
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
            }

            analysisBandOffset = (endBand >= numBands) ? 0 : endBand;
            if (analysisBandOffset == 0)
                updateMatchingGains(micIndex, false);
        }

        if (isAnalysingNow)
        {
            analyzeSamplesRemaining -= numSamples;
            if (analyzeSamplesRemaining <= 0)
            {
                analyzing.store(false);
                freezeState.store(1);
                updateMatchingGains(micIndex, true);
            }
        }
    }

    const float fastAtt = 1.0f - std::exp(-1.0f / (static_cast<float>(currentSampleRate) * 0.0015f));
    const float slowAtt = 1.0f - std::exp(-1.0f / (static_cast<float>(currentSampleRate) * 0.022f));
    const float relCoeff = 1.0f - std::exp(-1.0f / (static_cast<float>(currentSampleRate) * 0.065f));

    // 3. Векторная обработка 64 полос + характер атаки модели + Proximity + Breath + Выходной де-эссер
    for (int ch = 0; ch < activeChannels; ++ch)
    {
        auto chBlock = juce::dsp::AudioBlock<float>(buffer).getSingleChannelBlock(static_cast<size_t>(ch));
        juce::dsp::ProcessContextReplacing<float> ctx(chBlock);

        for (int b = 0; b < numBands; ++b)
        {
            if (std::abs(appliedGainDb[b]) > 0.12f)
                bandFilters[ch][b].process(ctx);
        }

        proximityFilter[ch].process(ctx);

        float* data = buffer.getWritePointer(ch);

        // Расчёт выходного де-эссера
        float sibEnergy = 0.0f;
        float fullEnergy = 0.0f;
        for (int n = 0; n < numSamples; ++n)
        {
            float det = deEssDetectFilter[ch].processSample(data[n]);
            sibEnergy += det * det;
            fullEnergy += data[n] * data[n];
        }
        float sibRms = std::sqrt(sibEnergy / static_cast<float>(numSamples));
        float fullRms = std::sqrt(fullEnergy / static_cast<float>(numSamples));

        deEssEnv[ch] = deEssEnv[ch] * 0.65f + sibRms * 0.35f;
        broadbandEnv[ch] = broadbandEnv[ch] * 0.80f + fullRms * 0.20f;

        float sibRatio = deEssEnv[ch] / std::max(broadbandEnv[ch], 1e-4f);
        float deEssCutDb = 0.0f;
        if (sibRatio > 0.42f && deEssEnv[ch] > 0.003f)
            deEssCutDb = -juce::jlimit(0.0f, 4.5f, (sibRatio - 0.42f) * 8.5f);

        deEssCutFilter[ch].coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter(
            currentSampleRate, 6000.0f, 1.8f, juce::Decibels::decibelsToGain(deEssCutDb));

        for (int n = 0; n < numSamples; ++n)
        {
            float s = data[n];
            float absS = std::abs(s);
            fastTransientEnv[ch] += (absS > fastTransientEnv[ch] ? fastAtt : relCoeff) * (absS - fastTransientEnv[ch]);
            slowTransientEnv[ch] += (absS > slowTransientEnv[ch] ? slowAtt : relCoeff) * (absS - slowTransientEnv[ch]);
            float transientDelta = std::max(0.0f, fastTransientEnv[ch] - slowTransientEnv[ch]);

            if (micIndex == 0)
            {
                s *= 1.0f / (1.0f + transientDelta * 1.6f);
            }
            else if (micIndex == 1)
            {
                s += (s >= 0.0f ? 1.0f : -1.0f) * transientDelta * 0.14f;
            }
            else if (micIndex == 3)
            {
                s = std::tanh(s * 1.15f) / 1.12f + 0.018f * s * s;
            }

            if (breathDb > 0.5f)
            {
                float airDrive = juce::jlimit(0.0f, 1.0f, breathDb / 12.0f) * 0.035f;
                s += airDrive * std::tanh(s * 2.0f) - airDrive * s;
            }

            data[n] = s;
        }

        breathShelfFilter[ch].process(ctx);
        deEssCutFilter[ch].process(ctx);

        for (int n = 0; n < numSamples; ++n)
            data[n] = std::tanh(data[n] * 0.94f) * 1.05f * outGainLin;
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
