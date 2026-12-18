#include "PluginEditor.h"
#include "BinaryData.h"

AureliaAudioProcessorEditor::AureliaAudioProcessorEditor(AureliaAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    bgImage = juce::ImageCache::getFromMemory(BinaryData::background_png, BinaryData::background_pngSize);
    prepareGraphics();

    setSize(960, 560);
    // Редкий опрос (4 раза/сек) только для смены лампочки, когда 4.5-сек анализ сам переключится в freeze
    startTimerHz(4);
}

void AureliaAudioProcessorEditor::prepareGraphics()
{
    if (!bgImage.isValid())
        return;

    int w = bgImage.getWidth();
    int h = bgImage.getHeight();
    int minX = w, minY = h, maxX = 0, maxY = 0;

    // 1. Автоматическая обрезка белых полей по контуру чёрного корпуса
    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            if (bgImage.getPixelAt(x, y).getBrightness() < 0.85f)
            {
                minX = std::min(minX, x);
                minY = std::min(minY, y);
                maxX = std::max(maxX, x);
                maxY = std::max(maxY, y);
            }
        }
    }

    if (maxX > minX && maxY > minY)
        bgImage = bgImage.getClippedImage({ minX, minY, maxX - minX + 1, maxY - minY + 1 });

    // 2. Вырезаем круглые спрайты твоих 4 ручек-клювов прямо с картинки, чтобы они физически крутились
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
    bool curA = audioProcessor.isAnalyzing();
    int curF  = audioProcessor.getFreezeState();
    if (curA != lastAnalyzingState || curF != lastFreezeState)
    {
        lastAnalyzingState = curA;
        lastFreezeState = curF;
        repaint();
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

    auto drawGlowButton = [&](juce::Rectangle<float> normRect, bool active, juce::Colour glowColour, bool doubleLocked = false)
    {
        if (!active)
            return;

        juce::Rectangle<float> r(normRect.getX() * w, normRect.getY() * h,
                                 normRect.getWidth() * w, normRect.getHeight() * h);

        g.setColour(glowColour.withAlpha(0.35f));
        g.fillRoundedRectangle(r.expanded(4.0f), 6.0f);

        g.setColour(glowColour.withAlpha(0.75f));
        g.fillRoundedRectangle(r, 4.0f);

        // Если включена 2-я ступень freeze (заморозка выбранного микрофона целиком) — добавляем золотую окантовку
        g.setColour(doubleLocked ? juce::Colour(0xffffd54f) : juce::Colours::white.withAlpha(0.9f));
        g.drawRoundedRectangle(r, 4.0f, doubleLocked ? 2.2f : 1.5f);
    };

    // Подсветка ANALYZE и двухступенчатого FREEZE
    int fState = audioProcessor.getFreezeState();
    drawGlowButton(analyzeRect, audioProcessor.isAnalyzing(), juce::Colour(0xff55ccff), false);
    drawGlowButton(freezeRect,  fState > 0, (fState == 2) ? juce::Colour(0xff00e5ff) : juce::Colour(0xff3388ff), fState == 2);

    // Подсветка выбранного микрофона
    int selectedMic = audioProcessor.getEffectiveMicModel();
    for (int i = 0; i < 4; ++i)
        drawGlowButton(micRects[i], i == selectedMic, juce::Colour(0xff4da6ff), fState == 2 && i == selectedMic);

    // Вращение нативных графических ручек-клювов без лишних рисок и цифр
    for (int i = 0; i < 4; ++i)
    {
        auto* param = audioProcessor.apvts.getParameter(knobs[i].paramId);
        if (param == nullptr || !knobs[i].knobSprite.isValid())
            continue;

        float normVal = param->getValue(); // 0..1
        float angle = juce::jmap(normVal, -2.35f, 2.35f);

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

void AureliaAudioProcessorEditor::resized() {}

void AureliaAudioProcessorEditor::mouseDown(const juce::MouseEvent& e)
{
    float nx = e.position.x / static_cast<float>(getWidth());
    float ny = e.position.y / static_cast<float>(getHeight());
    juce::Point<float> pt(nx, ny);

    if (analyzeRect.contains(pt))
    {
        audioProcessor.startAnalysis();
        repaint();
        return;
    }

    if (freezeRect.contains(pt))
    {
        audioProcessor.cycleFreezeMode();
        repaint();
        return;
    }

    // Если включена 2-я ступень заморозки (микрофон заблокирован), переключение микрофонов защищено от случайного нажатия
    if (audioProcessor.getFreezeState() != 2)
    {
        for (int i = 0; i < 4; ++i)
        {
            if (micRects[i].contains(pt))
            {
                if (auto* param = audioProcessor.apvts.getParameter("micModel"))
                {
                    param->beginChangeGesture();
                    param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(i)));
                    param->endChangeGesture();
                }
                repaint();
                return;
            }
        }
    }

    for (int i = 0; i < 4; ++i)
    {
        if (pt.getDistanceFrom(knobs[i].center) <= knobs[i].radius * 1.15f)
        {
            activeKnobIndex = i;
            dragStartY = e.position.y;
            if (auto* param = audioProcessor.apvts.getParameter(knobs[i].paramId))
            {
                dragStartNormValue = param->getValue();
                param->beginChangeGesture();
            }
            return;
        }
    }
}

void AureliaAudioProcessorEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (activeKnobIndex < 0)
        return;

    if (auto* param = audioProcessor.apvts.getParameter(knobs[activeKnobIndex].paramId))
    {
        float delta = (dragStartY - e.position.y) / 140.0f;
        float newNorm = juce::jlimit(0.0f, 1.0f, dragStartNormValue + delta);
        param->setValueNotifyingHost(newNorm);
        repaint();
    }
}

void AureliaAudioProcessorEditor::mouseUp(const juce::MouseEvent&)
{
    if (activeKnobIndex >= 0)
    {
        if (auto* param = audioProcessor.apvts.getParameter(knobs[activeKnobIndex].paramId))
            param->endChangeGesture();
        activeKnobIndex = -1;
    }
}
