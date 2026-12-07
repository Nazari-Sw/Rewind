#include "PluginEditor.h"
#include "BinaryData.h"

using namespace juce;

namespace rw
{
Font makeFont (float size, bool bold)
{
   #if JUCE_MAJOR_VERSION >= 8
    return Font (FontOptions (size, bold ? Font::bold : Font::plain));
   #else
    return Font (size, bold ? Font::bold : Font::plain);
   #endif
}

//==============================================================================
LookAndFeel::LookAndFeel()
{
    setColour (TextButton::textColourOffId, colours::textDim);
    setColour (TextButton::textColourOnId, Colours::white);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
}

void LookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    const float radius = (float) b.getProperties().getWithDefault ("radius", 8.0);
    const bool pill = (bool) b.getProperties().getWithDefault ("pill", false);

    if (pill)
    {
        if (on)
        {
            g.setColour (colours::accent);
            g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        }
        else if (over)
        {
            g.setColour (colours::controlOn);
            g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        }
        return;
    }

    auto fill = on ? colours::controlOn : colours::control;
    if (over) fill = fill.brighter (0.08f);
    if (down) fill = fill.brighter (0.15f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, radius);
    g.setColour (on ? colours::accent : colours::outline);
    g.drawRoundedRectangle (r, radius, 1.0f);
}

Font LookAndFeel::getTextButtonFont (TextButton& b, int)
{
    return makeFont ((float) b.getProperties().getWithDefault ("fontSize", 12.0), true);
}

void LookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    const bool on = b.getToggleState();
    const bool pill = (bool) b.getProperties().getWithDefault ("pill", false);
    Colour c = on ? (pill ? Colour (0xff120c1f) : Colours::white) : colours::textDim;
    if (! b.isEnabled()) c = c.withAlpha (0.4f);
    g.setColour (c);
    g.setFont (getTextButtonFont (b, b.getHeight()));
    const auto just = (bool) b.getProperties().getWithDefault ("left", false) ? Justification::centredLeft
                                                                              : Justification::centred;
    auto area = b.getLocalBounds().reduced (10, 0);
    String txt = b.getButtonText();
    // espaciado entre letras, como en el diseño
    g.drawFittedText (txt, area, just, 1);
}

void LookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                    float startAngle, float endAngle, Slider&)
{
    auto bounds = Rectangle<int> (x, y, w, h).toFloat();
    const float d = jmin (bounds.getWidth(), bounds.getHeight()) - 20.0f;
    auto knob = Rectangle<float> (d, d).withCentre (bounds.getCentre());

    // anillos exteriores
    g.setColour (Colour (0xff16161e));
    g.fillEllipse (knob.expanded (9.0f));
    g.setColour (Colour (0xff26263a));
    g.drawEllipse (knob.expanded (9.0f), 1.0f);

    // marcas de posición
    for (int i = 0; i < 4; ++i)
    {
        const float a = startAngle + (endAngle - startAngle) * (float) i / 3.0f;
        const auto c = knob.getCentre();
        const float r0 = d * 0.5f + 13.0f;
        Point<float> p (c.x + r0 * std::sin (a), c.y - r0 * std::cos (a));
        g.setColour (std::abs (pos - (float) i / 3.0f) < 0.01f ? colours::accent : Colour (0xff4a4760));
        g.fillEllipse (Rectangle<float> (4.0f, 4.0f).withCentre (p));
    }

    // cuerpo
    ColourGradient grad (Colour (0xff2a2a36), knob.getCentreX(), knob.getY() + d * 0.35f,
                         Colour (0xff15151c), knob.getCentreX(), knob.getBottom(), true);
    g.setGradientFill (grad);
    g.fillEllipse (knob);
    g.setColour (Colour (0xff33333f));
    g.drawEllipse (knob, 1.0f);

    // indicador
    const float angle = startAngle + pos * (endAngle - startAngle);
    Path ind;
    ind.addRoundedRectangle (-2.0f, -d * 0.5f + 14.0f, 4.0f, 26.0f, 2.0f);
    g.setColour (colours::accent);
    g.fillPath (ind, AffineTransform::rotation (angle).translated (knob.getCentre()));
}

void LookAndFeel::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float sliderPos,
                                    float, float, Slider::SliderStyle, Slider&)
{
    const float cy = (float) y + (float) h * 0.5f;
    auto track = Rectangle<float> ((float) x, cy - 2.0f, (float) w, 4.0f);
    g.setColour (Colour (0xff2a2a36));
    g.fillRoundedRectangle (track, 2.0f);
    g.setColour (colours::accent);
    g.fillRoundedRectangle (track.withRight (sliderPos), 2.0f);
    g.setColour (Colours::white);
    g.fillEllipse (Rectangle<float> (12.0f, 12.0f).withCentre ({ sliderPos, cy }));
}

//==============================================================================
void RiserDisplay::refresh()
{
    const int c = proc.getRenderCounter();
    if (c != lastCounter)
    {
        lastCounter = c;
        proc.getRiserPeaks (peaks, 96);
    }
    repaint();
}

void RiserDisplay::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (colours::display);
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (fileHover ? colours::accent : colours::border);
    g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, fileHover ? 2.0f : 1.0f);

    auto wave = r.reduced (24.0f, 14.0f).withTrimmedBottom (26.0f);

    if (! proc.hasRiser())
    {
        g.setColour (colours::textDim);
        g.setFont (makeFont (13.0f));
        g.drawFittedText (proc.isCapturing() ? "Capturando audio..."
                                             : "Dale play en tu DAW para capturar,\no suelta un archivo de audio aqui",
                          wave.toNearestInt(), Justification::centred, 2);
        return;
    }

    const int n = (int) peaks.size();
    if (n > 0)
    {
        const float gap = 2.0f;
        const float bw = (wave.getWidth() - gap * (float) (n - 1)) / (float) n;
        const float midY = wave.getCentreY();
        const float progress = proc.getPreviewProgress();
        for (int i = 0; i < n; ++i)
        {
            const float t = (float) i / (float) (n - 1);
            const float hgt = jmax (3.0f, peaks[(size_t) i] * wave.getHeight());
            auto bar = Rectangle<float> (wave.getX() + (float) i * (bw + gap), midY - hgt * 0.5f, bw, hgt);
            float alpha = 0.35f + 0.65f * t;
            if (progress >= 0.0f && t > progress) alpha *= 0.45f;
            g.setColour (colours::accent.withAlpha (alpha));
            g.fillRoundedRectangle (bar, 1.5f);
        }
        if (progress >= 0.0f)
        {
            const float px = wave.getX() + progress * wave.getWidth();
            g.setColour (Colours::white.withAlpha (0.8f));
            g.fillRect (px, wave.getY(), 1.5f, wave.getHeight());
        }
    }

    g.setColour (colours::label);
    g.setFont (makeFont (10.0f, true));
    String info = String (proc.getHostBpm(), 1) + " BPM";
    if (proc.isCapturing()) info = "CAPTURANDO  " + info;
    else if (proc.isHolding()) info = "CAPTURA BLOQUEADA  " + info;
    g.drawText (info, r.reduced (14.0f, 10.0f).toNearestInt(), Justification::topRight);
}

//==============================================================================
void DragHandle::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool ok = proc.hasRiser();
    g.setColour (Colour (0xff1d1a2b));
    g.fillRoundedRectangle (r, 6.0f);
    Path border;
    border.addRoundedRectangle (r, 6.0f);
    PathStrokeType stroke (1.0f);
    Path dashed;
    const float dashes[] = { 4.0f, 3.0f };
    stroke.createDashedStroke (dashed, border, dashes, 2);
    g.setColour (ok ? colours::accent : colours::outline);
    g.fillPath (dashed);

    g.setColour (ok ? Colour (0xffd8ccff) : colours::textDim);
    g.setFont (makeFont (11.0f, true));
    g.drawText ("ARRASTRAR A LA PISTA", getLocalBounds().reduced (8, 0), Justification::centred);
}

void DragHandle::mouseDrag (const MouseEvent& e)
{
    if (dragging || ! proc.hasRiser() || e.getDistanceFromDragStart() < 4)
        return;
    dragging = true;
    auto f = proc.writeRiserToTempFile();
    if (f.existsAsFile())
        DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this,
                                                              [this] { dragging = false; });
    else
        dragging = false;
}
} // namespace rw

//==============================================================================
RewindAudioProcessorEditor::RewindAudioProcessorEditor (RewindAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), display (p), dragHandle (p)
{
    setLookAndFeel (&lnf);

    titleImage   = ImageCache::getFromMemory (BinaryData::title_rewind_png, BinaryData::title_rewind_pngSize);
    companyImage = ImageCache::getFromMemory (BinaryData::title_nazari_png, BinaryData::title_nazari_pngSize);

    auto setupButton = [this] (TextButton& b, float fontSize = 12.0f)
    {
        b.getProperties().set ("fontSize", fontSize);
        addAndMakeVisible (b);
    };

    setupButton (resetButton, 11.0f);
    resetButton.onClick = [this] { proc.resetAll(); };

    for (auto* b : { &voxButton, &instButton })
    {
        b->getProperties().set ("pill", true);
        setupButton (*b);
    }
    voxButton.onClick  = [this] { setChoice ("mode", 0); };
    instButton.onClick = [this] { setChoice ("mode", 1); };

    addAndMakeVisible (display);

    for (auto* b : { &listenButton, &loopButton, &holdButton, &saveButton })
    {
        b->getProperties().set ("radius", 6.0);
        setupButton (*b, 11.0f);
    }
    listenButton.onClick = [this] { proc.setListening (! proc.isListening()); };
    loopButton.onClick   = [this] { proc.setLooping (! proc.isLooping()); };
    holdButton.onClick   = [this] { proc.setHold (! proc.isHolding()); };
    holdButton.setTooltip ("Bloquea la captura: al darle play no se reemplaza el audio");
    saveButton.onClick   = [this] { saveRiser(); };

    addAndMakeVisible (dragHandle);

    for (int i = 0; i < RewindAudioProcessor::lengthNames.size(); ++i)
    {
        auto* b = lengthButtons.add (new TextButton (RewindAudioProcessor::lengthNames[i]));
        b->getProperties().set ("left", true);
        setupButton (*b);
        b->onClick = [this, i] { setChoice ("length", i); };
    }

    lengthKnob.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    lengthKnob.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    lengthKnob.setRotaryParameters (MathConstants<float>::pi * -0.6667f, MathConstants<float>::pi * 0.6667f, true);
    lengthKnob.setMouseDragSensitivity (220);
    addAndMakeVisible (lengthKnob);
    lengthAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "length", lengthKnob);

    for (auto* s : { &mixSlider, &sizeSlider })
    {
        s->setSliderStyle (Slider::LinearHorizontal);
        s->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        addAndMakeVisible (*s);
    }
    mixAtt  = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "mix", mixSlider);
    sizeAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "size", sizeSlider);

    for (auto* b : { &phoneButton, &chorusButton, &driveButton, &tremoloButton })
    {
        b->setClickingTogglesState (true);
        setupButton (*b);
    }
    phoneAtt   = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "phone",   phoneButton);
    chorusAtt  = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "chorus",  chorusButton);
    driveAtt   = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "drive",   driveButton);
    tremoloAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "tremolo", tremoloButton);

    setSize (760, 560);
    timerCallback();
    startTimerHz (30);
}

RewindAudioProcessorEditor::~RewindAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void RewindAudioProcessorEditor::setChoice (const String& id, int index)
{
    if (auto* p = dynamic_cast<AudioParameterChoice*> (proc.apvts.getParameter (id)))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) index));
        p->endChangeGesture();
    }
}

void RewindAudioProcessorEditor::timerCallback()
{
    const int mode = (int) proc.apvts.getRawParameterValue ("mode")->load();
    voxButton.setToggleState (mode == 0, dontSendNotification);
    instButton.setToggleState (mode == 1, dontSendNotification);

    const int len = (int) proc.apvts.getRawParameterValue ("length")->load();
    for (int i = 0; i < lengthButtons.size(); ++i)
        lengthButtons[i]->setToggleState (i == len, dontSendNotification);

    listenButton.setButtonText (proc.isListening() ? "STOP" : "LISTEN");
    listenButton.setToggleState (proc.isListening(), dontSendNotification);
    loopButton.setToggleState (proc.isLooping(), dontSendNotification);
    holdButton.setToggleState (proc.isHolding(), dontSendNotification);

    const bool has = proc.hasRiser();
    listenButton.setEnabled (has);
    saveButton.setEnabled (has);

    display.refresh();
    dragHandle.repaint();
    repaint (Rectangle<int> (230, 440, 300, 30)); // texto bajo la perilla
}

//==============================================================================
void RewindAudioProcessorEditor::paint (Graphics& g)
{
    g.fillAll (rw::colours::background);

    // cabecera
    auto header = getLocalBounds().removeFromTop (60);
    g.setColour (rw::colours::header);
    g.fillRect (header);
    g.setColour (rw::colours::border);
    g.fillRect (header.removeFromBottom (1));

    g.setColour (rw::colours::accent);
    g.drawImage (titleImage, Rectangle<float> (20.0f, 20.5f, 112.0f, 19.0f), RectanglePlacement::centred, true);
    g.setColour (Colour (0xff3a3848));
    g.fillRect (146.0f, 15.0f, 1.0f, 30.0f);
    g.setColour (rw::colours::company);
    g.drawImage (companyImage, Rectangle<float> (161.0f, 18.5f, 73.0f, 23.0f), RectanglePlacement::centred, true);

    // etiquetas
    g.setFont (rw::makeFont (10.0f, true));
    g.setColour (rw::colours::label);
    g.drawText ("LARGO", 40, 282, 130, 14, Justification::left);
    g.drawText ("MEZCLA", 590, 282, 130, 14, Justification::left);

    g.setFont (rw::makeFont (12.0f));
    g.setColour (rw::colours::textMid);
    g.drawText ("Dry / Wet", 590, 306, 90, 16, Justification::left);
    g.drawText (String (roundToInt (mixSlider.getValue() * 100.0)) + "%", 630, 306, 90, 16, Justification::right);
    g.drawText ("Tamano", 590, 356, 90, 16, Justification::left);
    g.drawText (String (roundToInt (sizeSlider.getValue() * 100.0)) + "%", 630, 356, 90, 16, Justification::right);

    const int len = (int) proc.apvts.getRawParameterValue ("length")->load();
    g.setFont (rw::makeFont (12.0f, true));
    g.setColour (rw::colours::textMid);
    g.drawText ("REVERSE " + RewindAudioProcessor::lengthNames[len], 230, 446, 300, 20, Justification::centred);
}

void RewindAudioProcessorEditor::resized()
{
    resetButton.setBounds (680, 14, 60, 32);

    voxButton.setBounds (293, 76, 86, 30);
    instButton.setBounds (381, 76, 86, 30);

    display.setBounds (20, 120, 720, 140);
    listenButton.setBounds (32, 222, 72, 28);
    loopButton.setBounds (110, 222, 60, 28);
    holdButton.setBounds (176, 222, 60, 28);
    dragHandle.setBounds (540, 222, 188, 28);
    saveButton.setBounds (456, 222, 78, 28);

    for (int i = 0; i < lengthButtons.size(); ++i)
        lengthButtons[i]->setBounds (40, 302 + i * 38, 130, 30);

    lengthKnob.setBounds (290, 270, 180, 180);

    mixSlider.setBounds (590, 324, 130, 20);
    sizeSlider.setBounds (590, 374, 130, 20);

    const int fxW = 110, fxGap = 12, fxTotal = 4 * fxW + 3 * fxGap;
    int fx = (760 - fxTotal) / 2;
    for (auto* b : { &phoneButton, &chorusButton, &driveButton, &tremoloButton })
    {
        b->setBounds (fx, 498, fxW, 38);
        fx += fxW + fxGap;
    }
}

//==============================================================================
bool RewindAudioProcessorEditor::isInterestedInFileDrag (const StringArray& files)
{
    for (auto& f : files)
        if (File (f).hasFileExtension ("wav;aif;aiff;flac;mp3;ogg"))
            return true;
    return false;
}

void RewindAudioProcessorEditor::fileDragEnter (const StringArray&, int, int)
{
    display.fileHover = true;
    display.repaint();
}

void RewindAudioProcessorEditor::fileDragExit (const StringArray&)
{
    display.fileHover = false;
    display.repaint();
}

void RewindAudioProcessorEditor::filesDropped (const StringArray& files, int, int)
{
    display.fileHover = false;
    for (auto& f : files)
        if (proc.loadSourceFile (File (f)))
            break;
    display.refresh();
}

void RewindAudioProcessorEditor::saveRiser()
{
    if (! proc.hasRiser()) return;
    chooser = std::make_unique<FileChooser> ("Guardar riser",
                                             File::getSpecialLocation (File::userMusicDirectory).getChildFile ("Rewind Riser.wav"),
                                             "*.wav");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles
                              | FileBrowserComponent::warnAboutOverwriting,
                          [this] (const FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f != File())
                                  proc.writeRiserToFile (f.withFileExtension ("wav"));
                          });
}
