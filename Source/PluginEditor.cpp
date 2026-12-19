#include "PluginEditor.h"
#include "BinaryData.h"

AureliaAudioProcessorEditor::AureliaAudioProcessorEditor(AureliaAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    setLookAndFeel(&invisibleLnf);

    bgImage = juce::ImageCache::getFromMemory(BinaryData::background_png, BinaryData::background_pngSize);
    prepareGraphics();

    addAndMakeVisible(analyzeBtn);
    analyzeBtn.onClick = [this] { audioProcessor.startAnalysis(); repaint(); };

    addAndMakeVisible(freezeBtn);
    freezeBtn.onClick = [this] { audioProcessor.cycleFreezeMode(); repaint(); };

    for (int i = 0; i < 4; ++i)
    {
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
            repaint();
        };
    }

    for (int i = 0; i < 4; ++i)
    {
        sliders[i].setSliderStyle(juce::Slider::RotaryVerticalDrag);
        sliders[i].setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        sliders[i].onValueChange = [this] { repaint(); };
        addAndMakeVisible(sliders[i]);

        attachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            audioProcessor.apvts, knobs[i].paramId, sliders[i]);
    }

    setSize(1024, 627);
    startTimerHz(15);
}

AureliaAudioProcessorEditor::~AureliaAudioProcessorEditor()
{
    setLookAndFeel(nullptr);
}

void AureliaAudioProcessorEditor::prepareGraphics()
{
    if (!bgImage.isValid())
        return;

    int cw = bgImage.getWidth();
    int ch = bgImage.getHeight();

    for (int i = 0; i < 4; ++i)
    {
        int radPx = static_cast<int>(knobs[i].radius * cw * 0.92f);
        int cxPx  = static_cast<int>(knobs[i].center.x * cw);
        int cyPx  = static_cast<int>(knobs[i].center.y * ch);
        int size  = radPx * 2;

        if (size > 8)
        {
            juce::Image sprite(juce::Image::ARGB, size, size, true);
            juce::Graphics sg(sprite);

            juce::Path circleClip;
            circleClip.addEllipse(0.0f, 0.0f, static_cast<float>(size), static_cast<float>(size));
            sg.reduceClipRegion(circleClip);

            sg.drawImageAt(bgImage, -(cxPx - radPx), -(cyPx - radPx));
            knobs[i].knobSprite = sprite;
        }
    }
}

void AureliaAudioProcessorEditor::timerCallback()
{
    repaint();
}

void AureliaAudioProcessorEditor::resized()
{
    float w = static_cast<float>(getWidth());
    float h = static_cast<float>(getHeight());

    // Точные зоны нажатия кнопок по новому обрезанному рисунку
    analyzeBtn.setBounds(juce::Rectangle<float>(0.085f * w, 0.250f * h, 0.165f * w, 0.145f * h).toNearestInt());
    freezeBtn.setBounds (juce::Rectangle<float>(0.085f * w, 0.420f * h, 0.165f * w, 0.155f * h).toNearestInt());

    const float micY[4] = { 0.245f, 0.358f, 0.472f, 0.585f };
    for (int i = 0; i < 4; ++i)
        micBtns[i].setBounds(juce::Rectangle<float>(0.585f * w, micY[i] * h, 0.355f * w, 0.085f * h).toNearestInt());

    // Нативные крутилки по точным центрам 4 золотых клювов
    for (int i = 0; i < 4; ++i)
    {
        float r = knobs[i].radius * w * 1.40f;
        float cx = knobs[i].center.x * w;
        float cy = knobs[i].center.y * h;
        sliders[i].setBounds(juce::Rectangle<float>(cx - r, cy - r, r * 2.0f, r * 2.0f).toNearestInt());
    }
}

void AureliaAudioProcessorEditor::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    float w = bounds.getWidth();
    float h = bounds.getHeight();

    if (bgImage.isValid())
        g.drawImage(bgImage, bounds);
    else
        g.fillAll(juce::Colours::black);

    // Аккуратная индикация активной кнопки строго внутри её синего прямоугольника
    auto drawSlotGlow = [&](juce::Rectangle<float> r, juce::Colour c, bool strong = false)
    {
        g.setColour(c.withAlpha(strong ? 0.55f : 0.35f));
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(c.withAlpha(0.95f));
        g.drawRoundedRectangle(r, 3.0f, strong ? 2.2f : 1.4f);
    };

    if (audioProcessor.isAnalyzing())
        drawSlotGlow({ 0.104f * w, 0.312f * h, 0.125f * w, 0.060f * h }, juce::Colour(0xff00e5ff), true);

    int fState = audioProcessor.getFreezeState();
    if (fState > 0)
        drawSlotGlow({ 0.104f * w, 0.436f * h, 0.125f * w, 0.060f * h },
                     fState == 2 ? juce::Colour(0xffffb300) : juce::Colour(0xff2979ff), fState == 2);

    int selMic = audioProcessor.getEffectiveMicModel();
    const float slotY[4] = { 0.258f, 0.371f, 0.484f, 0.597f };
    drawSlotGlow({ 0.816f * w, slotY[selMic] * h, 0.114f * w, 0.056f * h },
                 fState == 2 ? juce::Colour(0xffffb300) : juce::Colour(0xff00b0ff), fState == 2);

    // Вращение нативных графических ручек-клювов
    for (int i = 0; i < 4; ++i)
    {
        auto* param = audioProcessor.apvts.getParameter(knobs[i].paramId);
        if (param == nullptr || !knobs[i].knobSprite.isValid())
            continue;

        float angle = juce::jmap(param->getValue(), -2.35f, 2.35f);
        float cx = knobs[i].center.x * w;
        float cy = knobs[i].center.y * h;
        float rad = knobs[i].radius * w * 0.92f;

        float sw = static_cast<float>(knobs[i].knobSprite.getWidth());
        float sh = static_cast<float>(knobs[i].knobSprite.getHeight());
        float scale = (rad * 2.0f) / sw;

        auto transform = juce::AffineTransform::translation(-sw * 0.5f, -sh * 0.5f)
                             .scaled(scale)
                             .rotated(angle)
                             .translated(cx, cy);

        g.drawImageTransformed(knobs[i].knobSprite, transform, false);
    }
}
    g.setColour(juce::Colour(0xff9e7b36));
    g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    g.drawText("O L G E R T   P L U G I N", 0, 95, getWidth(), 18, juce::Justification::centred);

    // 4. Заголовки колонок
    g.setColour(juce::Colour(0xff88847c));
    g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
    g.drawText("CAPTURE & FILTER", 70, 144, 230, 16, juce::Justification::centredLeft);
    g.drawText("MICROPHONE MODEL", getWidth() - 300, 142, 230, 16, juce::Justification::centredRight);

    // 5. Центральное строгое окошко статуса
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

    // 6. Подписи под 4 ручками-клювами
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

