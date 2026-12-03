#include "PluginEditor.h"

namespace
{
const juce::Colour kOrange (0xffe8461e);
const juce::Colour kCream (0xffece3cc);
constexpr int kW = 1000, kH = 570;
constexpr int kStripY = 238, kPadY = 432;
}

//==============================================================================
TLLookAndFeel::TLLookAndFeel()
{
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff151515));
    setColour (juce::ComboBox::textColourId, juce::Colours::white);
    setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff6a6a6a));
    setColour (juce::ComboBox::arrowColourId, kOrange);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1c1c1c));
    setColour (juce::PopupMenu::textColourId, juce::Colours::white);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, kOrange);
    setColour (juce::Slider::trackColourId, kOrange);
}

juce::Font TLLookAndFeel::getTextButtonFont (juce::TextButton&, int) { return tlFont (13.f, true); }

void TLLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                      float startAngle, float endAngle, juce::Slider& s)
{
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const auto c = bounds.getCentre();
    const float R = std::min (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float r = R * 0.72f;

    // marcas alrededor
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    for (int k = 0; k <= 10; ++k)
    {
        const float a = startAngle + (float) k / 10.f * (endAngle - startAngle);
        const float sa = std::sin (a), ca = std::cos (a);
        g.drawLine (c.x + sa * r * 1.18f, c.y - ca * r * 1.18f, c.x + sa * r * 1.34f, c.y - ca * r * 1.34f, 1.2f);
    }

    // sombra y cuerpo
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (c.x - r + 1.5f, c.y - r + 3.f, r * 2.f, r * 2.f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff666666), c.x - r * 0.5f, c.y - r * 0.8f,
                                             juce::Colour (0xff0d0d0d), c.x + r * 0.6f, c.y + r * 0.9f, false));
    g.fillEllipse (c.x - r, c.y - r, r * 2.f, r * 2.f);

    // tapa de color
    const auto cap = s.findColour (juce::Slider::thumbColourId);
    const float cr = r * 0.78f;
    g.setGradientFill (juce::ColourGradient (cap.brighter (0.35f), c.x - cr * 0.4f, c.y - cr * 0.7f,
                                             cap.darker (0.5f), c.x + cr * 0.5f, c.y + cr * 0.8f, false));
    g.fillEllipse (c.x - cr, c.y - cr, cr * 2.f, cr * 2.f);

    // puntero
    const float ang = startAngle + pos * (endAngle - startAngle);
    juce::Path p;
    p.addRoundedRectangle (-1.8f, -cr * 0.95f, 3.6f, cr * 0.6f, 1.2f);
    g.setColour (juce::Colours::white);
    g.fillPath (p, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
}

void TLLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.f);
    const bool on = b.getToggleState();
    g.setColour (on ? kOrange : juce::Colour (0xff1a1a1a));
    g.fillRoundedRectangle (r, 4.f);
    g.setColour (highlighted ? juce::Colours::white : juce::Colour (0xff777777));
    g.drawRoundedRectangle (r, 4.f, 1.2f);
    g.setColour (on ? juce::Colours::black : juce::Colours::white);
    g.setFont (tlFont (12.f, true));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
}

void TLLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                          bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.f);
    g.setColour (down ? kOrange.darker (0.3f) : (highlighted ? juce::Colour (0xff2e2e2e) : juce::Colour (0xff1a1a1a)));
    g.fillRoundedRectangle (r, 4.f);
    g.setColour (kOrange);
    g.drawRoundedRectangle (r, 4.f, 1.5f);
}

//==============================================================================
void PadComp::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.5f);

    juce::Colour base = index < 4 ? juce::Colour (0xffd8362c)
                      : index < 8 ? juce::Colour (0xffe9731f)
                      : index < 12 ? juce::Colour (0xffefc42d)
                                   : juce::Colour (0xffece3cc);
    if (! hasSample) base = base.withMultipliedBrightness (0.5f);
    base = base.interpolatedWith (juce::Colours::white, flash * 0.6f);

    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (b.translated (0.f, 2.5f), 5.f);
    g.setGradientFill (juce::ColourGradient (base.brighter (0.25f), b.getX(), b.getY(),
                                             base.darker (0.3f), b.getX(), b.getBottom(), false));
    g.fillRoundedRectangle (b, 5.f);
    g.setColour (juce::Colours::white.withAlpha (0.18f));
    g.drawRoundedRectangle (b.reduced (1.f), 5.f, 1.f);

    if (selected)
    {
        g.setColour (juce::Colours::white);
        g.drawRoundedRectangle (b, 5.f, 2.f);
    }

    // LED
    const auto led = juce::Rectangle<float> (b.getCentreX() - 6.f, b.getY() + 7.f, 12.f, 4.f);
    g.setColour (! hasSample ? juce::Colour (0xff3a0f0c) : (selected ? juce::Colour (0xffff3b2b) : juce::Colour (0xff7a1d16)));
    g.fillRoundedRectangle (led, 2.f);

    g.setColour (juce::Colours::black.withAlpha (0.75f));
    g.setFont (tlFont (13.f, true));
    g.drawText (label, getLocalBounds().removeFromBottom (26), juce::Justification::centred);
}

void PadComp::mouseDown (const juce::MouseEvent& e)
{
    draggedOut = false;
    if (e.mods.isPopupMenu())
    {
        if (onMenu) onMenu (index);
        return;
    }
    down = true;
    const float vel = juce::jlimit (0.3f, 1.f, 0.35f + 0.65f * (float) e.y / (float) std::max (1, getHeight()));
    if (onPress) onPress (index, vel);
}

void PadComp::mouseUp (const juce::MouseEvent&)
{
    if (down && onRelease) onRelease (index);
    down = false;
    draggedOut = false;
}

void PadComp::mouseDrag (const juce::MouseEvent& e)
{
    if (! draggedOut && hasSample && e.mods.isLeftButtonDown() && e.getDistanceFromDragStart() > 10)
    {
        draggedOut = true;
        if (onDragOut) onDragOut (index);
    }
}

//==============================================================================
TLDrumKloneEditor::TLDrumKloneEditor (TLDrumKloneProcessor& p)
    : juce::AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&laf);

    addAndMakeVisible (loadBtn);
    loadBtn.onClick = [this] { chooseFile(); };

    static const char* labels[5] = { "LEVEL", "PAN", "TUNE", "DECAY", "TONE" };
    for (size_t k = 0; k < knobs.size(); ++k)
    {
        auto& kn = knobs[k];
        kn.label = labels[k];
        kn.cap = (k == 0) ? juce::Colour (0xffe03a2d) : juce::Colour (0xff1c1c1c);
        kn.slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
        kn.slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        kn.slider.setRotaryParameters (1.25f * juce::MathConstants<float>::pi, 2.75f * juce::MathConstants<float>::pi, true);
        kn.slider.setPopupDisplayEnabled (true, true, this);
        kn.slider.setColour (juce::Slider::thumbColourId, kn.cap);
        addAndMakeVisible (kn.slider);
    }

    sensSlider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    sensSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    sensSlider.setRotaryParameters (1.25f * juce::MathConstants<float>::pi, 2.75f * juce::MathConstants<float>::pi, true);
    sensSlider.setPopupDisplayEnabled (true, true, this);
    sensSlider.setColour (juce::Slider::thumbColourId, kOrange);
    sensSlider.onDragEnd = [this] { proc.reanalyse(); };
    addAndMakeVisible (sensSlider);
    sensAtt = std::make_unique<juce::SliderParameterAttachment> (*proc.apvts.getParameter ("sens"), sensSlider, nullptr);

    addAndMakeVisible (muteBtn);
    addAndMakeVisible (soloBtn);
    chokeBox.addItemList (juce::StringArray { "OFF", "A", "B", "C", "D" }, 1);
    addAndMakeVisible (chokeBox);

    for (int i = 0; i < tl::kNumPads; ++i)
    {
        auto pc = std::make_unique<PadComp> (i);
        pc->onPress = [this] (int idx, float vel)
        {
            selectPad (idx);
            proc.keyboardState.noteOn (1, 36 + idx, vel);
        };
        pc->onRelease = [this] (int idx) { proc.keyboardState.noteOff (1, 36 + idx, 0.f); };
        pc->onMenu = [this] (int idx) { selectPad (idx); showPadMenu (idx); };
        pc->onDragOut = [this] (int idx)
        {
            const auto f = proc.exportPadWav (idx);
            if (f.existsAsFile())
                juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
        };
        addAndMakeVisible (*pc);
        pads[(size_t) i] = std::move (pc);
    }

    refreshPads();
    selectPad (0);
    setSize (kW, kH);
    startTimerHz (30);
}

TLDrumKloneEditor::~TLDrumKloneEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

//==============================================================================
void TLDrumKloneEditor::selectPad (int i)
{
    selected = juce::jlimit (0, tl::kNumPads - 1, i);
    for (int k = 0; k < tl::kNumPads; ++k)
    {
        pads[(size_t) k]->selected = (k == selected);
        pads[(size_t) k]->repaint();
    }
    bindControls();
    repaint();
}

void TLDrumKloneEditor::bindControls()
{
    for (auto& k : knobs) k.att.reset();
    muteAtt.reset();
    soloAtt.reset();
    chokeAtt.reset();

    static const char* ids[5] = { "level", "pan", "tune", "decay", "tone" };
    const juce::String n (selected);
    for (size_t k = 0; k < knobs.size(); ++k)
        knobs[k].att = std::make_unique<juce::SliderParameterAttachment> (*proc.apvts.getParameter (ids[k] + n),
                                                                          knobs[k].slider, nullptr);
    muteAtt = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter ("mute" + n), muteBtn, nullptr);
    soloAtt = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter ("solo" + n), soloBtn, nullptr);
    chokeAtt = std::make_unique<juce::ComboBoxParameterAttachment> (*proc.apvts.getParameter ("choke" + n), chokeBox, nullptr);
}

void TLDrumKloneEditor::refreshPads()
{
    for (int i = 0; i < tl::kNumPads; ++i)
    {
        const auto info = proc.getPad (i);
        pads[(size_t) i]->hasSample = info.has;
        pads[(size_t) i]->label = info.has ? juce::String (tl::typeShort (info.type)) : juce::String();
        pads[(size_t) i]->repaint();
    }
}

void TLDrumKloneEditor::showPadMenu (int i)
{
    juce::PopupMenu m;
    m.addSectionHeader ("PAD " + juce::String (i + 1) + " TYPE");
    const int cur = proc.getPad (i).type;
    for (int t = 0; t < tl::NumTypes; ++t)
        m.addItem (t + 1, tl::typeName (t), true, cur == t);
    m.addSeparator();
    m.addItem (100, "Clear pad");

    juce::Component::SafePointer<TLDrumKloneEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (pads[(size_t) i].get()),
                     [safe, i] (int r)
                     {
                         if (safe == nullptr || r == 0) return;
                         if (r == 100) safe->proc.clearPad (i);
                         else safe->proc.setPadType (i, r - 1);
                     });
}

void TLDrumKloneEditor::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a loop or song to clone", juce::File(),
                                                   "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
    juce::Component::SafePointer<TLDrumKloneEditor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (safe != nullptr && f.existsAsFile())
                                  safe->proc.loadSource (f);
                          });
}

bool TLDrumKloneEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;mp3;ogg"))
            return true;
    return false;
}

void TLDrumKloneEditor::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver = false;
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;mp3;ogg"))
        {
            proc.loadSource (juce::File (f));
            break;
        }
    repaint();
}

void TLDrumKloneEditor::timerCallback()
{
    for (int i = 0; i < tl::kNumPads; ++i)
    {
        auto& pc = *pads[(size_t) i];
        const float f = proc.padFlash[i].exchange (0.f);
        if (f > 0.f) { pc.flash = 1.f; pc.repaint(); }
        else if (pc.flash > 0.f)
        {
            pc.flash *= 0.82f;
            if (pc.flash < 0.02f) pc.flash = 0.f;
            pc.repaint();
        }
    }

    if (proc.getPadsVersion() != lastPadsVersion)
    {
        lastPadsVersion = proc.getPadsVersion();
        refreshPads();
        repaint (0, kStripY, kW, 60);
    }

    const int st = proc.getAnalysisState();
    if (st != lastState || proc.getViewVersion() != lastViewVersion || st == 1)
    {
        lastState = st;
        lastViewVersion = proc.getViewVersion();
        repaint (24, 76, kW - 48, 150);
    }
}

//==============================================================================
void TLDrumKloneEditor::resized()
{
    if (pads[tl::kNumPads - 1] == nullptr)
        return;

    loadBtn.setBounds (kW - 24 - 130, 18, 130, 30);

    const int py = kStripY;
    muteBtn.setBounds (44, py + 86, 72, 26);
    soloBtn.setBounds (124, py + 86, 72, 26);
    chokeBox.setBounds (112, py + 122, 84, 26);

    for (size_t k = 0; k < knobs.size(); ++k)
        knobs[k].slider.setBounds (270 + (int) k * 108, py + 26, 84, 84);
    sensSlider.setBounds (860, py + 26, 84, 84);

    for (int i = 0; i < tl::kNumPads; ++i)
        pads[(size_t) i]->setBounds (24 + i * 60, kPadY, 52, 84);
}

void TLDrumKloneEditor::paintDisplay (juce::Graphics& g, juce::Rectangle<int> r)
{
    g.setColour (juce::Colour (0xff050505));
    g.fillRoundedRectangle (r.toFloat(), 6.f);
    g.setColour (dragOver ? kOrange : juce::Colour (0xff4a4a4a));
    g.drawRoundedRectangle (r.toFloat().reduced (0.75f), 6.f, dragOver ? 2.5f : 1.5f);

    auto inner = r.reduced (14, 10);
    const int state = proc.getAnalysisState();
    const auto view = proc.getView();

    g.setFont (tlFont (14.f, true));

    if (state == 1)
    {
        g.setColour (kCream);
        g.drawText ("ANALYZING...  " + juce::String (juce::roundToInt (proc.getProgress() * 100.f)) + "%",
                    inner.removeFromTop (30), juce::Justification::centredLeft);
        auto bar = juce::Rectangle<float> ((float) inner.getX(), (float) r.getCentreY(), (float) inner.getWidth(), 10.f);
        g.setColour (juce::Colour (0xff222222));
        g.fillRoundedRectangle (bar, 4.f);
        g.setColour (kOrange);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.02f, 1.f, proc.getProgress())), 4.f);
        return;
    }

    if (state == 2)
    {
        g.setColour (juce::Colour (0xffff5a4a));
        g.drawText (proc.getError(), inner, juce::Justification::centred);
        return;
    }

    if (view == nullptr)
    {
        g.setColour (kCream);
        g.drawText ("DROP A LOOP, SONG OR DRUM BREAK HERE", inner.withTrimmedBottom (20), juce::Justification::centred);
        g.setFont (tlFont (12.f));
        g.setColour (juce::Colours::grey);
        g.drawText ("WAV  AIFF  FLAC  MP3  OGG   -   OR CLICK LOAD AUDIO", inner.withTrimmedTop (30), juce::Justification::centred);
        return;
    }

    g.setColour (kCream);
    g.drawText (view->fileName + "   -   " + juce::String (view->hitCount) + " HITS   -   "
                    + juce::String (view->soundCount) + " SOUNDS   -   " + juce::String (view->seconds, 1) + " s",
                inner.removeFromTop (20), juce::Justification::centredLeft);

    if (view->hitCount == 0)
    {
        g.setColour (juce::Colour (0xffff5a4a));
        g.drawText ("NO HITS FOUND - RAISE SENS AND RELEASE", inner, juce::Justification::centred);
        return;
    }

    auto legend = inner.removeFromBottom (14);
    auto wave = inner.reduced (0, 4);
    const float midY = (float) wave.getCentreY();
    const int w = wave.getWidth();
    const size_t np = view->peaks.size();

    g.setColour (kCream.withAlpha (0.55f));
    for (int x = 0; x < w; ++x)
    {
        const float a = view->peaks[(size_t) x * np / (size_t) std::max (1, w)] * (float) wave.getHeight() * 0.5f;
        g.drawVerticalLine (wave.getX() + x, midY - a, midY + a);
    }
    for (auto& m : view->marks)
    {
        g.setColour (tl::typeColour (m.type).withAlpha (0.8f));
        g.fillRect ((float) wave.getX() + (float) m.position * (float) w, (float) wave.getY(), 1.5f, (float) wave.getHeight());
    }

    g.setFont (tlFont (10.f, true));
    int lx = legend.getX();
    for (int t = 0; t < tl::NumTypes; ++t)
    {
        g.setColour (tl::typeColour (t));
        g.fillRect (lx, legend.getY() + 4, 8, 8);
        g.setColour (juce::Colours::lightgrey);
        g.drawText (tl::typeName (t), lx + 12, legend.getY(), 70, 14, juce::Justification::centredLeft);
        lx += 86;
    }
}

void TLDrumKloneEditor::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff343434), 0.f, 0.f, juce::Colour (0xff181818), 0.f, b.getHeight(), false));
    g.fillAll();

    // Cabecera
    g.setColour (kOrange);
    g.setFont (tlFont (32.f, true, true));
    g.drawText ("TL DRUMKLONE", 24, 10, 380, 40, juce::Justification::centredLeft);
    g.setColour (juce::Colours::white.withAlpha (0.75f));
    g.setFont (tlFont (13.f, false, true));
    g.drawText ("Drum Kit Cloner   -   Audio to Pads", 330, 18, 400, 30, juce::Justification::centredLeft);
    g.setColour (kOrange);
    g.fillRect (24, 58, kW - 48, 2);

    paintDisplay (g, { 24, 76, kW - 48, 150 });

    // Panel de controles
    const juce::Rectangle<int> strip (24, kStripY, kW - 48, 162);
    g.setColour (juce::Colour (0xff2b2b2b));
    g.fillRoundedRectangle (strip.toFloat(), 8.f);
    g.setColour (juce::Colour (0xff555555));
    g.drawRoundedRectangle (strip.toFloat().reduced (0.5f), 8.f, 1.f);

    const auto info = proc.getPad (selected);
    g.setColour (juce::Colours::white);
    g.setFont (tlFont (22.f, true));
    g.drawText ("PAD " + juce::String (selected + 1).paddedLeft ('0', 2) + "  -  " + (info.has ? info.name : juce::String ("EMPTY")),
                44, kStripY + 14, 220, 30, juce::Justification::centredLeft);
    g.setColour (juce::Colours::grey);
    g.setFont (tlFont (12.f));
    g.drawText ("MIDI  " + juce::MidiMessage::getMidiNoteName (36 + selected, true, true, 3) + "  (" + juce::String (36 + selected) + ")",
                44, kStripY + 46, 200, 20, juce::Justification::centredLeft);
    g.setColour (juce::Colours::white);
    g.setFont (tlFont (12.f, true));
    g.drawText ("CHOKE GROUP", 44, kStripY + 122, 66, 26, juce::Justification::centredLeft);

    g.setColour (juce::Colour (0xff555555));
    g.drawVerticalLine (250, (float) kStripY + 14, (float) kStripY + 148);
    g.drawVerticalLine (830, (float) kStripY + 14, (float) kStripY + 148);

    g.setColour (juce::Colours::white);
    g.setFont (tlFont (12.f, true));
    for (auto& k : knobs)
        g.drawText (k.label, k.slider.getX() - 10, k.slider.getBottom() + 4, k.slider.getWidth() + 20, 16, juce::Justification::centred);
    g.drawText ("SENS", sensSlider.getX() - 10, sensSlider.getBottom() + 4, sensSlider.getWidth() + 20, 16, juce::Justification::centred);
    g.setColour (juce::Colours::grey);
    g.setFont (tlFont (10.f));
    g.drawText ("re-analyzes on release", sensSlider.getX() - 20, sensSlider.getBottom() + 20, sensSlider.getWidth() + 40, 14, juce::Justification::centred);

    // Panel de pads
    const juce::Rectangle<int> padPanel (24, kPadY - 14, kW - 48, 132);
    g.setColour (juce::Colour (0xff202020));
    g.fillRoundedRectangle (padPanel.toFloat(), 8.f);
    g.setColour (juce::Colours::white.withAlpha (0.7f));
    g.setFont (tlFont (11.f, true));
    for (int i = 0; i < tl::kNumPads; ++i)
        g.drawText (juce::String (i + 1), 24 + i * 60, kPadY + 90, 52, 14, juce::Justification::centred);
    g.setColour (juce::Colours::grey);
    g.setFont (tlFont (10.f));
    g.drawText ("Click = play   |   Right-click = change type   |   Drag a pad to FL Studio / your DAW to export it as WAV",
                padPanel.withTrimmedTop (110), juce::Justification::centred);
}
