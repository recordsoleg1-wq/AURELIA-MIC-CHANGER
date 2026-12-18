#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

// Вычисление детальной 64-полосной эталонной кривой для каждого микрофона по реальным заводским АЧХ
static float getTargetMicCurveDb(int micModel, float freq)
{
    float logF = std::log10(std::max(20.0f, freq));

    switch (micModel)
    {
        case 0: // Shure SM7B: бархатный низ, вырез коробочности 280 Гц, акцент присутствия 3-5 кГц, мягкий спад после 10 кГц
        {
            float lowWarmth = 1.4f * std::exp(-std::pow((logF - 1.95f) / 0.25f, 2.0f));
            float boxCut    = -1.8f * std::exp(-std::pow((logF - 2.45f) / 0.18f, 2.0f));
            float presence  = 3.4f * std::exp(-std::pow((logF - 3.55f) / 0.22f, 2.0f));
            float airRoll   = (freq > 8500.0f) ? -5.5f * std::pow((logF - 3.93f) / 0.35f, 1.5f) : 0.0f;
            return lowWarmth + boxCut + presence + airRoll;
        }
        case 1: // Neumann TLM 103: глубокий плотный низ, ровная середина, современный открытый подъём 5-15 кГц
        {
            float deepLow   = 1.6f * std::exp(-std::pow((logF - 1.80f) / 0.28f, 2.0f));
            float midDip    = -0.4f * std::exp(-std::pow((logF - 2.75f) / 0.25f, 2.0f));
            float modernAir = 4.3f * std::exp(-std::pow((logF - 3.92f) / 0.28f, 2.0f));
            return deepLow + midDip + modernAir;
        }
        case 2: // AKG C414 XLS: эталонная линейность с быстрой реакцией и деликатным шёлковым верхом
        {
            float subTight  = -0.4f * std::exp(-std::pow((logF - 1.65f) / 0.15f, 2.0f));
            float silkAir   = 2.1f * std::exp(-std::pow((logF - 3.85f) / 0.30f, 2.0f));
            return subTight + silkAir;
        }
        case 3: // Neumann U 67: ламповая грудная теплота 150-450 Гц, музыкальная середина 3 кГц, мягкие сибилянты 7 кГц
        default:
        {
            float tubeBody  = 2.1f * std::exp(-std::pow((logF - 2.25f) / 0.32f, 2.0f));
            float vocalMid  = 2.5f * std::exp(-std::pow((logF - 3.45f) / 0.20f, 2.0f));
            float sibSmooth = -1.4f * std::exp(-std::pow((logF - 3.86f) / 0.12f, 2.0f));
            float vintageRoll = (freq > 11500.0f) ? -2.6f * ((logF - 4.06f) / 0.22f) : 0.0f;
            return tubeBody + vocalMid + sibSmooth + vintageRoll;
        }
    }
}

AureliaAudioProcessor::AureliaAudioProcessor()
    : AudioProcessor(BusesProperties()
          .withInput("Input", juce::AudioChannelSet::stereo(), true)
          .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout())
{
    initPsychoacousticBands();
    capturedProfileDb.fill(0.0f);
    currentAppliedGainsDb.fill(0.0f);
}

void AureliaAudioProcessor::initPsychoacousticBands()
{
    // 64 полосы по психоакустической шкале ERB (от 45 Гц до 18 500 Гц)
    const double minErb = 21.4 * std::log10(0.00437 * 45.0 + 1.0);
    const double maxErb = 21.4 * std::log10(0.00437 * 18500.0 + 1.0);

    for (int b = 0; b < numBands; ++b)
    {
        double t = static_cast<double>(b) / static_cast<double>(numBands - 1);
        double erb = minErb + t * (maxErb - minErb);
        double freq = (std::pow(10.0, erb / 21.4) - 1.0) / 0.00437;
        bandFreqs[b] = static_cast<float>(freq);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout AureliaAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        "micModel", "Mic Model",
        juce::StringArray { "Shure SM7B", "Neumann TLM 103", "AKG C414 XLS", "Neumann U 67" }, 0));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        "inputGain", "Input", juce::NormalisableRange<float>(-18.0f, 18.0f, 0.1f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        "proximity", "Proximity", juce::NormalisableRange<float>(-100.0f, 100.0f, 1.0f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        "breath", "Breath", juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 25.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        "outputGain", "Output", juce::NormalisableRange<float>(-18.0f, 18.0f, 0.1f), 0.0f));

    return { params.begin(), params.end() };
}

void AureliaAudioProcessor::prepareToPlay(double sampleRate, int)
{
    currentSampleRate = sampleRate;
    analysisSamplesTarget = static_cast<int>(sampleRate * 4.5); // 4.5 секунды точного анализа

    for (int b = 0; b < numBands; ++b)
    {
        float freq = std::min(bandFreqs[b], static_cast<float>(sampleRate * 0.45));
        // Добротность масштабируется по психоакустике: шире в саб-низу, хирургически точно в зоне формант
        float q = juce::jmap(static_cast<float>(b), 0.0f, static_cast<float>(numBands - 1), 3.2f, 5.8f);

        auto bp = juce::dsp::IIR::Coefficients<float>::makeBandPass(sampleRate, freq, q);
        analysisFilters[b].coefficients = bp;
        analysisFilters[b].reset();

        auto pk = juce::dsp::IIR::Coefficients<float>::makePeakFilter(sampleRate, freq, q * 0.9f, 1.0f);
        matchFiltersL[b].coefficients = pk;
        matchFiltersR[b].coefficients = pk;
        matchFiltersL[b].reset();
        matchFiltersR[b].reset();
    }

    proximityFilterL.coefficients = juce::dsp::IIR::Coefficients<float>::makeLowShelf(sampleRate, 135.0f, 0.72f, 1.0f);
    proximityFilterR.coefficients = juce::dsp::IIR::Coefficients<float>::makeLowShelf(sampleRate, 135.0f, 0.72f, 1.0f);

    chestResonanceL.coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter(sampleRate, 210.0f, 1.6f, 1.0f);
    chestResonanceR.coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter(sampleRate, 210.0f, 1.6f, 1.0f);

    breathBandL.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass(sampleRate, 10800.0f, 1.35f);
    breathBandR.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass(sampleRate, 10800.0f, 1.35f);

    tapeAirShelfL.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighShelf(sampleRate, 12500.0f, 0.7f, 1.0f);
    tapeAirShelfR.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighShelf(sampleRate, 12500.0f, 0.7f, 1.0f);

    lastAppliedMicModel = -1;
}

void AureliaAudioProcessor::releaseResources() {}

bool AureliaAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& mainIn = layouts.getMainInputChannelSet();
    const auto& mainOut = layouts.getMainOutputChannelSet();
    return (mainIn == mainOut) && (mainIn == juce::AudioChannelSet::mono() || mainIn == juce::AudioChannelSet::stereo());
}

int AureliaAudioProcessor::getEffectiveMicModel() const noexcept
{
    if (freezeState.load() == 2)
        return lockedMicModel.load();

    return static_cast<int>(apvts.getRawParameterValue("micModel")->load());
}

void AureliaAudioProcessor::startAnalysis()
{
    accumEnergy.fill(1e-12);
    analysisSamplesCount = 0;
    freezeState.store(0);
    analyzing.store(true);
}

void AureliaAudioProcessor::cycleFreezeMode()
{
    if (analyzing.load())
    {
        // Завершаем анализ досрочно и переходим в 1-ю ступень заморозки (слепок исходника)
        if (analysisSamplesCount > 100)
        {
            for (int b = 0; b < numBands; ++b)
            {
                double rms = std::sqrt(accumEnergy[b] / static_cast<double>(analysisSamplesCount));
                capturedProfileDb[b] = static_cast<float>(juce::Decibels::gainToDecibels(rms, -80.0));
            }
        }
        analyzing.store(false);
        freezeState.store(1);
        lastAppliedMicModel = -1;
        return;
    }

    int cur = freezeState.load();
    if (cur == 0)
    {
        // 1-е нажатие: замораживаем текущий слепок
        freezeState.store(1);
    }
    else if (cur == 1)
    {
        // Повторное нажатие: замораживаем алгоритм и профиль выбранного микрофона целиком!
        lockedMicModel.store(static_cast<int>(apvts.getRawParameterValue("micModel")->load()));
        freezeState.store(2);
    }
    else
    {
        // Третье нажатие: снимаем заморозку
        freezeState.store(0);
    }
    lastAppliedMicModel = -1;
}

void AureliaAudioProcessor::updateMatchingFilters(int micModel)
{
    micModel = juce::jlimit(0, 3, micModel);

    // Психоакустическое сглаживание по соседним полосам (убирает гребёнчатую фильтрацию)
    std::array<float, numBands> smoothedProfile {};
    for (int b = 0; b < numBands; ++b)
    {
        float sum = 0.0f;
        float weightSum = 0.0f;
        for (int k = -2; k <= 2; ++k)
        {
            int idx = juce::jlimit(0, numBands - 1, b + k);
            float w = (k == 0) ? 1.0f : ((std::abs(k) == 1) ? 0.6f : 0.25f);
            sum += capturedProfileDb[idx] * w;
            weightSum += w;
        }
        smoothedProfile[b] = sum / weightSum;
    }

    float meanCaptured = 0.0f;
    for (float v : smoothedProfile)
        meanCaptured += v;
    meanCaptured /= static_cast<float>(numBands);

    bool hasProfile = (freezeState.load() > 0) || analyzing.load();

    for (int b = 0; b < numBands; ++b)
    {
        float targetDb = getTargetMicCurveDb(micModel, bandFreqs[b]);
        float correctionDb = hasProfile ? (targetDb - (smoothedProfile[b] - meanCaptured) * 0.55f) : targetDb;

        // Делим усиление на 64 перекрывающиеся полосы, чтобы итоговая АЧХ складывалась музыкально без перегруза
        float perBandGainDb = juce::jlimit(-4.5f, 4.5f, correctionDb * 0.34f);
        currentAppliedGainsDb[b] = perBandGainDb;

        float freq = std::min(bandFreqs[b], static_cast<float>(currentSampleRate * 0.45));
        float q = juce::jmap(static_cast<float>(b), 0.0f, static_cast<float>(numBands - 1), 3.0f, 5.2f);
        auto pk = juce::dsp::IIR::Coefficients<float>::makePeakFilter(
            currentSampleRate, freq, q, juce::Decibels::decibelsToGain(perBandGainDb));

        matchFiltersL[b].coefficients = pk;
        matchFiltersR[b].coefficients = pk;
    }
}
void AureliaAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numChannels = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();
    if (numChannels == 0 || numSamples == 0)
        return;

    const float inGain = juce::Decibels::decibelsToGain(apvts.getRawParameterValue("inputGain")->load());
    const float outGain = juce::Decibels::decibelsToGain(apvts.getRawParameterValue("outputGain")->load());
    const float proxAmt = apvts.getRawParameterValue("proximity")->load() / 100.0f;
    const float breathAmt = apvts.getRawParameterValue("breath")->load() / 100.0f;
    const int micModel = getEffectiveMicModel();

    float proxShelfDb = proxAmt * 6.0f;
    float chestPeakDb = proxAmt * 2.4f;
    proximityFilterL.coefficients = juce::dsp::IIR::Coefficients<float>::makeLowShelf(
        currentSampleRate, 135.0f, 0.72f, juce::Decibels::decibelsToGain(proxShelfDb));
    proximityFilterR.coefficients = proximityFilterL.coefficients;

    chestResonanceL.coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter(
        currentSampleRate, 210.0f, 1.6f, juce::Decibels::decibelsToGain(chestPeakDb));
    chestResonanceR.coefficients = chestResonanceL.coefficients;

    if (micModel != lastAppliedMicModel)
    {
        updateMatchingFilters(micModel);
        lastAppliedMicModel = micModel;
    }

    bool currentlyAnalyzing = analyzing.load();

    const float highAttackSmooth = (micModel == 0 || micModel == 3) ? 0.991f : 0.972f;
    const float satDrive = (micModel == 3) ? 0.24f : ((micModel == 0) ? 0.15f : ((micModel == 1) ? 0.08f : 0.04f));
    const float tapeDispersion = (micModel == 2 || micModel == 1) ? 0.14f : 0.09f;

    for (int i = 0; i < numSamples; ++i)
    {
        float L = buffer.getSample(0, i) * inGain;
        float R = (numChannels > 1 ? buffer.getSample(1, i) : buffer.getSample(0, i)) * inGain;

        if (currentlyAnalyzing)
        {
            float mono = 0.5f * (L + R);
            for (int b = 0; b < numBands; ++b)
            {
                float bandSample = analysisFilters[b].processSample(mono);
                accumEnergy[b] += static_cast<double>(bandSample * bandSample);
            }
            analysisSamplesCount++;

            if (analysisSamplesCount >= analysisSamplesTarget)
            {
                for (int b = 0; b < numBands; ++b)
                {
                    double rms = std::sqrt(accumEnergy[b] / static_cast<double>(analysisSamplesTarget));
                    capturedProfileDb[b] = static_cast<float>(juce::Decibels::gainToDecibels(rms, -80.0));
                }
                analyzing.store(false);
                freezeState.store(1);
                currentlyAnalyzing = false;
                updateMatchingFilters(micModel);
            }
        }

        L = chestResonanceL.processSample(proximityFilterL.processSample(L));
        R = chestResonanceR.processSample(proximityFilterR.processSample(R));

        for (int b = 0; b < numBands; ++b)
        {
            L = matchFiltersL[b].processSample(L);
            R = matchFiltersR[b].processSample(R);
        }

        float absL = std::abs(L);
        float absR = std::abs(R);
        lowEnvL = 0.995f * lowEnvL + 0.005f * absL;
        lowEnvR = 0.995f * lowEnvR + 0.005f * absR;
        highEnvL = highAttackSmooth * highEnvL + (1.0f - highAttackSmooth) * absL;
        highEnvR = highAttackSmooth * highEnvR + (1.0f - highAttackSmooth) * absR;

        if (micModel == 0 || micModel == 3)
        {
            float ratioL = (highEnvL > 1e-5f) ? std::min(1.0f, lowEnvL / (highEnvL * 0.84f)) : 1.0f;
            float ratioR = (highEnvR > 1e-5f) ? std::min(1.0f, lowEnvR / (highEnvR * 0.84f)) : 1.0f;
            L *= (0.80f + 0.20f * ratioL);
            R *= (0.80f + 0.20f * ratioR);
        }

        float bL = breathBandL.processSample(L);
        float bR = breathBandR.processSample(R);

        if (breathAmt > 0.001f)
        {
            breathEnvL = 0.996f * breathEnvL + 0.004f * std::abs(bL);
            breathEnvR = 0.996f * breathEnvR + 0.004f * std::abs(bR);

            float breathLiftL = 1.0f / (1.0f + breathEnvL * 20.0f);
            float breathLiftR = 1.0f / (1.0f + breathEnvR * 20.0f);

            L += bL * breathAmt * 1.55f * breathLiftL;
            R += bR * breathAmt * 1.55f * breathLiftR;
        }

        float highDeltaL = bL - tapeSlewL;
        float highDeltaR = bR - tapeSlewR;
        tapeSlewL = bL;
        tapeSlewR = bR;
        L += std::tanh(highDeltaL * 2.5f) * tapeDispersion * 0.18f;
        R += std::tanh(highDeltaR * 2.5f) * tapeDispersion * 0.18f;

        if (satDrive > 0.001f)
        {
            float asym = (micModel == 3) ? 0.09f : 0.0f;
            L = std::tanh((L + asym * L * L) * (1.0f + satDrive)) / (1.0f + satDrive * 0.55f);
            R = std::tanh((R + asym * R * R) * (1.0f + satDrive)) / (1.0f + satDrive * 0.55f);
        }

        buffer.setSample(0, i, L * outGain);
        if (numChannels > 1)
            buffer.setSample(1, i, R * outGain);
    }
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

juce::AudioProcessorEditor* AureliaAudioProcessor::createEditor()
{
    return new AureliaAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AureliaAudioProcessor();
}

