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
