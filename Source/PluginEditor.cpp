#include "PluginEditor.h"

void AureliaLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button,
                                              const juce::Colour&, bool isHighlighted,
                                              bool isDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced(1.0f);
    int stateMode = button.getProperties().getWithDefault("aureliaState", 0);

    if (stateMode == 2)
    {
        g.setColour(juce::Colour(0xffff261a).withAlpha(0.35f));
        g.fillRoundedRectangle(bounds.expanded(3.0f), 5.0f);

        juce::ColourGradient grad(juce::Colour(0xffff2a1a), 0.0f, bounds.getY(),
                                  juce::Colour(0xff800600), 0.0f, bounds.getBottom(), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(bounds, 3.0f);

        g.setColour(juce::Colour(0xffffd27d));
        g.drawRoundedRectangle(bounds, 3.0f, 1.8f);
    }
    else if (stateMode == 1)
    {
        g.setColour(juce::Colour(0xffff3b30).withAlpha(0.30f));
        g.fillRoundedRectangle(bounds.expanded(2.5f), 5.0f);

        juce::ColourGradient grad(juce::Colour(0xffff3b30), 0.0f, bounds.getY(),
                                  juce::Colour(0xffb5120a), 0.0f, bounds.getBottom(), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(bounds, 3.0f);

        g.setColour(juce::Colour(0xffff8a84));
        g.drawRoundedRectangle(bounds, 3.0f, 1.5f);
    }
    else
    {
        auto topCol = isHighlighted ? juce::Colour(0xffffffff) : juce::Colour(0xfff5f5f3);
        auto botCol = isDown ? juce::Colour(0xffcfcdc7) : juce::Colour(0xffdcdad5);

        juce::ColourGradient grad(topCol, 0.0f, bounds.getY(),
                                  botCol, 0.0f, bounds.getBottom(), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(bounds, 3.0f);

        g.setColour(juce::Colour(0xff8c8a84));
        g.drawRoundedRectangle(bounds, 3.0f, 1.4f);
    }
}

void AureliaLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& button, bool, bool)
{
    int stateMode = button.getProperties().getWithDefault("aureliaState", 0);
    g.setColour(stateMode > 0 ? juce::Colours::white : juce::Colour(0xff161618));
    g.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));

    auto r = button.getLocalBounds().reduced(14, 0);
    g.drawFittedText(button.getButtonText(), r, juce::Justification::centred, 1);

    if (button.getProperties().contains("isMicBtn"))
    {
        float dotR = 3.5f;
        float cx = static_cast<float>(button.getWidth() - 16);
        float cy = button.getHeight() * 0.5f;
        g.setColour(stateMode > 0 ? juce::Colours::white : juce::Colour(0xff7d7b75));
        g.fillEllipse(cx - dotR, cy - dotR, dotR * 2.0f, dotR * 2.0f);
    }
}

void AureliaLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                          float sliderPos, float rotaryStartAngle,
                                          float rotaryEndAngle, juce::Slider&)
{
    float radius = static_cast<float>(juce::jmin(width, height)) * 0.44f;
    float cx = x + width * 0.5f;
    float cy = y + height * 0.5f;
    float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    g.setColour(juce::Colours::black.withAlpha(0.75f));
    g.fillEllipse(cx - radius + 2.0f, cy - radius + 5.0f, radius * 2.0f, radius * 2.0f);

    juce::ColourGradient baseGrad(juce::Colour(0xff2e3036), cx - radius * 0.5f, cy - radius * 0.5f,
                                  juce::Colour(0xff0d0e10), cx + radius * 0.6f, cy + radius * 0.6f, true);
    g.setGradientFill(baseGrad);
    g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

    g.setColour(juce::Colour(0xff7a6332));
    g.drawEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f, 1.8f);

    juce::Path beak;
    float bwTop = radius * 0.14f;
    float bwBot = radius * 0.34f;
    float bLen  = radius * 0.92f;
    beak.addQuadrilateral(-bwTop, -bLen, bwTop, -bLen, bwBot, radius * 0.15f, -bwBot, radius * 0.15f);
    beak.applyTransform(juce::AffineTransform::rotation(angle).translated(cx, cy));

    g.setColour(juce::Colour(0xffe6c67c));
    g.fillPath(beak);
    g.setColour(juce::Colour(0xff6b5220));
    g.strokePath(beak, juce::PathStrokeType(1.0f));

    float capR = radius * 0.42f;
    juce::ColourGradient capGrad(juce::Colour(0xfff0d48a), cx - capR * 0.4f, cy - capR * 0.4f,
                                 juce::Colour(0xff7d5e22), cx + capR * 0.5f, cy + capR * 0.5f, true);
    g.setGradientFill(capGrad);
    g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);
    g.setColour(juce::Colour(0xff4a3610));
    g.drawEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 1.2f);
}

AureliaAudioProcessorEditor::AureliaAudioProcessorEditor(AureliaAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    setLookAndFeel(&aureliaLnf);

    addAndMakeVisible(analyzeBtn);
    analyzeBtn.onClick = [this] { audioProcessor.startAnalysis(); };

    addAndMakeVisible(freezeBtn);
    freezeBtn.onClick = [this] { audioProcessor.cycleFreezeMode(); };

    addAndMakeVisible(hpfBtn);
    hpfBtn.onClick = [this]
    {
        if (auto* param = audioProcessor.apvts.getParameter("hpf80"))
        {
            bool cur = param->getValue() > 0.5f;
            param->beginChangeGesture();
            param->setValueNotifyingHost(cur ? 0.0f : 1.0f);
            param->endChangeGesture();
        }
    };

    for (int i = 0; i < 4; ++i)
    {
        micBtns[i].getProperties().set("isMicBtn", true);
        addAndMakeVisible(micBtns[i]);
        micBtns[i].onClick = [this, i]
        {
            if (audioProcessor.getFreezeState() == 2)
                return;

            if (auto* param = audioProcessor.apvts.getParameter("micModel"))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(i)));
                param->endChangeGesture();
            }
        };
    }

    for (int i = 0; i < 4; ++i)
    {
        sliders[i].setSliderStyle(juce::Slider::RotaryVerticalDrag);
        sliders[i].setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        addAndMakeVisible(sliders[i]);

        attachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            audioProcessor.apvts, paramIds[i], sliders[i]);
    }

    setSize(980, 600);
    startTimerHz(15);
}

AureliaAudioProcessorEditor::~AureliaAudioProcessorEditor()
{
    setLookAndFeel(nullptr);
}

void AureliaAudioProcessorEditor::timerCallback()
{
    analyzeBtn.getProperties().set("aureliaState", audioProcessor.isAnalyzing() ? 1 : 0);
    freezeBtn.getProperties().set("aureliaState", audioProcessor.getFreezeState());

    bool hpfOn = audioProcessor.apvts.getRawParameterValue("hpf80")->load() > 0.5f;
    hpfBtn.getProperties().set("aureliaState", hpfOn ? 1 : 0);

    int selMic = audioProcessor.getEffectiveMicModel();
    int fState = audioProcessor.getFreezeState();
    for (int i = 0; i < 4; ++i)
    {
        int mState = (i == selMic) ? (fState == 2 ? 2 : 1) : 0;
        micBtns[i].getProperties().set("aureliaState", mState);
    }

    repaint();
}

void AureliaAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced(54, 34);
    area.removeFromTop(108);

    auto knobArea = area.removeFromBottom(145);
    int colW = knobArea.getWidth() / 4;
    for (int i = 0; i < 4; ++i)
    {
        auto cell = knobArea.removeFromLeft(colW);
        int sz = (i == 0 || i == 3) ? 94 : 80;
        sliders[i].setBounds(cell.withSizeKeepingCentre(sz, sz).translated(0, -10));
    }

    auto midArea = area.reduced(16, 12);
    auto leftCol  = midArea.removeFromLeft(230);
    auto rightCol = midArea.removeFromRight(230);

    leftCol.removeFromTop(22);
    analyzeBtn.setBounds(leftCol.removeFromTop(42));
    leftCol.removeFromTop(14);
    freezeBtn.setBounds(leftCol.removeFromTop(42));
    leftCol.removeFromTop(14);
    hpfBtn.setBounds(leftCol.removeFromTop(42));

    rightCol.removeFromTop(18);
    for (int i = 0; i < 4; ++i)
    {
        micBtns[i].setBounds(rightCol.removeFromTop(38));
        if (i < 3)
            rightCol.removeFromTop(11);
    }
}

void AureliaAudioProcessorEditor::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();

    juce::ColourGradient bgGrad(juce::Colour(0xff1e2024), bounds.getCentreX(), bounds.getCentreY() * 0.7f,
                                juce::Colour(0xff09090b), 0.0f, 0.0f, true);
    g.setGradientFill(bgGrad);
    g.fillRect(bounds);

    g.setColour(juce::Colour(0xffc8a254));
    g.drawRect(bounds.reduced(5.0f), 3.5f);

    g.setColour(juce::Colour(0xff9e7b36));
    g.drawRect(bounds.reduced(13.0f), 2.5f);

    g.setColour(juce::Colour(0xffc8a254));
    g.drawRect(bounds.reduced(20.0f), 3.5f);

    g.setColour(juce::Colour(0xffe6c67c));
    g.setFont(juce::Font(juce::FontOptions(34.0f, juce::Font::bold)));
    g.drawText("A  U  R  E  L  I  A", 0, 34, getWidth(), 38, juce::Justification::centred);

    g.setColour(juce::Colour(0xffb8b2a6));
    g.setFont(juce::Font(juce::FontOptions(13.5f, juce::Font::bold)));
    g.drawText("M I C   C H A N G E R", 0, 74, getWidth(), 20, juce::Justification::centred);

    g.setColour(juce::Colour(0xff9e7b36));
    g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    g.drawText("O L G E R T   P L U G I N", 0, 95, getWidth(), 18, juce::Justification::centred);

    g.setColour(juce::Colour(0xff88847c));
    g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    g.drawText("CAPTURE & FILTER", 70, 144, 230, 16, juce::Justification::centredLeft);
    g.drawText("MICROPHONE MODEL", getWidth() - 300, 142, 230, 16, juce::Justification::centredRight);

    juce::Rectangle<float> disp(getWidth() * 0.5f - 135.0f, 178.0f, 270.0f, 152.0f);
    g.setColour(juce::Colour(0xff080809));
    g.fillRect(disp);
    g.setColour(juce::Colour(0xff4a3f28));
    g.drawRect(disp, 1.8f);

    bool activeLed = audioProcessor.isAnalyzing() || audioProcessor.getFreezeState() > 0;
    g.setColour(activeLed ? juce::Colour(0xffff2d20) : juce::Colour(0xff3a1515));
    g.fillEllipse(disp.getCentreX() - 5.0f, disp.getY() + 20.0f, 10.0f, 10.0f);

    const char* micNames[4] = { "SHURE SM7B", "NEUMANN TLM 103", "AKG C414 XLS", "NEUMANN U 67" };
    int selMic = juce::jlimit(0, 3, audioProcessor.getEffectiveMicModel());

    g.setColour(juce::Colour(0xffe6c67c));
    g.setFont(juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
    g.drawText(micNames[selMic], disp.toNearestInt().translated(0, -4), juce::Justification::centred);

    juce::String subText = "READY  -  4.5S ERB CAPTURE";
    if (audioProcessor.isAnalyzing())
        subText = "ANALYZING SOURCE...";
    else if (audioProcessor.getFreezeState() == 1)
        subText = "FREEZE 1: PROFILE LOCKED";
    else if (audioProcessor.getFreezeState() == 2)
        subText = "FREEZE 2: FULL MODEL LOCKED";

    g.setColour(juce::Colour(0xff8b877e));
    g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::plain)));
    g.drawText(subText, disp.toNearestInt().translated(0, 28), juce::Justification::centred);

    auto knobArea = getLocalBounds().reduced(54, 34).removeFromBottom(145);
    int colW = knobArea.getWidth() / 4;
    g.setColour(juce::Colour(0xffd6c59c));
    g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));

    for (int i = 0; i < 4; ++i)
    {
        auto cell = knobArea.removeFromLeft(colW);
        g.drawText(knobLabels[i], cell.removeFromBottom(24), juce::Justification::centred);
    }
}
