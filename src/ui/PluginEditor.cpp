#include "PluginEditor.h"

using namespace morphix;
using namespace morphix::ui;

static const char* sectionNames[] { "Effects", "Modulation", "Spectral", "Morph", "Routing", "Intelligence", "Performance", "Analysis" };

static juce::Path icon (int i)
{
    juce::Path p;
    switch (i)
    {
        case 0: for (int k = 0; k < 3; ++k) { p.startNewSubPath (3, 5 + k * 7.0f); p.lineTo (21, 5 + k * 7.0f); p.addEllipse (6 + (k % 2) * 9.0f, 3 + k * 7.0f, 4, 4); } break;
        case 1: p.startNewSubPath (2, 12); p.cubicTo (7, -4, 11, 8, 12, 12); p.cubicTo (13, 16, 17, 28, 22, 12); break;
        case 2: for (int k = 0; k < 6; ++k) { const float h[] { 6, 14, 20, 10, 16, 5 }; p.startNewSubPath (3 + k * 3.6f, 22); p.lineTo (3 + k * 3.6f, 22 - h[k]); } break;
        case 3: p.addEllipse (2, 6, 12, 12); p.addEllipse (10, 6, 12, 12); break;
        case 4: p.addEllipse (2, 9, 6, 6); p.addEllipse (16, 2, 6, 6); p.addEllipse (16, 16, 6, 6); p.startNewSubPath (8, 11); p.lineTo (16, 6); p.startNewSubPath (8, 13); p.lineTo (16, 18); break;
        case 5: p.addStar ({ 12, 12 }, 4, 3.5f, 11.0f); break;
        case 6: p.addRoundedRectangle (3, 3, 7, 7, 1.5f); p.addRoundedRectangle (14, 3, 7, 7, 1.5f); p.addRoundedRectangle (3, 14, 7, 7, 1.5f); p.addRoundedRectangle (14, 14, 7, 7, 1.5f); break;
        default: p.startNewSubPath (2, 13); p.lineTo (7, 13); p.lineTo (10, 4); p.lineTo (14, 21); p.lineTo (17, 13); p.lineTo (22, 13); break;
    }
    return p;
}

MorphixView::MorphixView (MorphixProcessor& p) : proc (p), browser (p)
{
    pages[0] = std::make_unique<EffectsPage> (p);
    pages[1] = std::make_unique<ModulationPage> (p);
    pages[2] = std::make_unique<PlannedPage> ("Spectral", "Phase 2", "Spectral freeze, smear and shift, plus eight independent bands. Three-band targeting is available now on every module.");
    pages[3] = std::make_unique<PlannedPage> ("Morph", "Phase 2", "Two processing chains with continuous and XY morphing.");
    pages[4] = std::make_unique<PlannedPage> ("Routing", "Phase 2", "Node-based parallel and split routing. Serial order can be changed now on the Effects page.");
    pages[5] = std::make_unique<PlannedPage> ("Intelligence", "Phase 3", "Sound detection, effect suggestions and text-to-preset generation.");
    pages[6] = std::make_unique<PlannedPage> ("Performance", "Phases 2-3", "Macros and scenes. Every control can already be automated from your DAW.");
    pages[7] = std::make_unique<AnalysisPage> (p, spectrum);
    for (auto& pg : pages) addChildComponent (*pg);
    for (int i = 0; i < 8; ++i)
    {
        nav[i].setTitle (sectionNames[i]);
        nav[i].setTooltip (sectionNames[i]);
        nav[i].setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
        nav[i].setColour (juce::TextButton::buttonOnColourId, juce::Colours::transparentBlack);
        nav[i].onClick = [this, i] { showSection (i); };
        addAndMakeVisible (nav[i]);
    }
    for (auto* b : { &prev, &next, &name, &undo, &redo, &ab, &copy, &settings, &help }) addAndMakeVisible (*b);
    bypass = std::make_unique<Toggle> (p.apvts, "bypass", "BYPASS", "Bypass all processing (latency stays compensated).", col::orange);
    mix = std::make_unique<Knob> (p.apvts, "mix", "Mix", col::cyan, "Global dry/wet.");
    output = std::make_unique<Knob> (p.apvts, "output", "Output", col::cyan, "Output gain.");
    addAndMakeVisible (*bypass); addAndMakeVisible (*mix); addAndMakeVisible (*output);

    prev.onClick = [this] { proc.stepPreset (-1); };
    next.onClick = [this] { proc.stepPreset (1); };
    name.onClick = [this] { showBrowser (true); };
    name.setTooltip ("Open the preset browser.");
    undo.onClick = [this] { proc.undo(); };
    redo.onClick = [this] { proc.redo(); };
    ab.onClick = [this] { proc.switchAB(); };
    ab.setTooltip ("Switch between A and B settings (not loudness matched).");
    copy.onClick = [this] { proc.copyAB(); };
    copy.setTooltip ("Copy the current settings to the other slot.");
    settings.onClick = [this] { settingsMenu(); };
    help.onClick = [this]
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::InfoIcon)
            .withTitle ("MORPHIX help")
            .withMessage ("Turn a module ON in the signal-flow row, then draw its curve.\n\n"
                          "Click: add point.  Drag: move.  Double-click: delete.  Drag a line: bend.  Shift: no grid.\n\n"
                          "Cmd/Ctrl+Z undo, Shift+Cmd/Ctrl+Z redo, left/right arrows change preset.\nHover any control for a tooltip.")
            .withButton ("Close", 1).withAssociatedComponent (this), nullptr);
    };
    addChildComponent (browser);
    setWantsKeyboardFocus (true);
    showSection (0);
}

void MorphixView::showSection (int s)
{
    section = juce::jlimit (0, 7, s);
    for (int i = 0; i < 8; ++i) { pages[i]->setVisible (i == section); nav[i].setToggleState (i == section, juce::dontSendNotification); }
    pages[section]->tick();
    repaint();
}

bool MorphixView::keyPressed (const juce::KeyPress& k)
{
    if (k.getModifiers().isCommandDown() && (k.getKeyCode() == 'Z' || k.getKeyCode() == 'z'))
    { if (k.getModifiers().isShiftDown()) proc.redo(); else proc.undo(); return true; }
    if (k == juce::KeyPress::leftKey) { proc.stepPreset (-1); return true; }
    if (k == juce::KeyPress::rightKey) { proc.stepPreset (1); return true; }
    if (k == juce::KeyPress::escapeKey && browser.isVisible()) { browser.setVisible (false); return true; }
    return false;
}

void MorphixView::settingsMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    m.addSectionHeader ("Drive oversampling (changes latency)");
    auto* param = proc.apvts.getParameter ("oversampling");
    const int now = juce::roundToInt (proc.apvts.getRawParameterValue ("oversampling")->load());
    const char* names[] { "Off", "2x", "4x", "8x" };
    for (int i = 0; i < 4; ++i) m.addItem (i + 1, names[i], true, i == now);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (settings),
        [safe = juce::Component::SafePointer<MorphixView> (this), param] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 ((float) (r - 1)));
            param->endChangeGesture();
        });
}

void MorphixView::tick()
{
    auto& m = proc.meters();
    for (int c = 0; c < 2; ++c)
    {
        inLvl[c] = juce::jmax (m.in[c].exchange (0.0f), inLvl[c] * 0.85f);
        outLvl[c] = juce::jmax (m.out[c].exchange (0.0f), outLvl[c] * 0.85f);
    }
    corr += 0.3f * (m.correlation.load() - corr);
    spectrum.pull (m);

    name.setButtonText (proc.presetName());
    ab.setButtonText (proc.isB() ? "B" : "A");
    copy.setButtonText (proc.isB() ? "B > A" : "A > B");
    if (! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) proc.commitIfDirty();
    undo.setEnabled (proc.canUndo()); redo.setEnabled (proc.canRedo());
    pages[section]->tick();
    repaint (0, getHeight() - 70, getWidth(), 70);
    repaint (getWidth() - 100, 0, 100, 68);
}

void MorphixView::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);
    g.setGradientFill ({ Colour (0xff171b25), 0, 0, Colour (0xff101319), 0, 68, false });
    g.fillRect (0, 0, getWidth(), 68);
    g.setColour (col::line); g.drawHorizontalLine (68, 0, (float) getWidth());

    // logo
    juce::Path mark;
    mark.startNewSubPath (20, 46); mark.lineTo (20, 22); mark.lineTo (30, 36); mark.lineTo (40, 22); mark.lineTo (40, 46);
    glowStroke (g, mark, col::blue, 2.6f);
    g.setColour (col::text); g.setFont (font (23.0f, true).withExtraKerningFactor (0.14f));
    g.drawText ("MORPHIX", 52, 17, 170, 24, juce::Justification::left);
    g.setColour (col::dim); g.setFont (font (8.5f, true).withExtraKerningFactor (0.12f));
    g.drawText ("AUDIO TRANSFORMATION ENGINE", 53, 42, 180, 12, juce::Justification::left);

    g.setColour (col::dim); g.setFont (font (10.0f, true));
    g.drawText ("CPU " + juce::String (proc.cpuLoad() * 100.0, 1) + "%", getWidth() - 96, 14, 80, 14, juce::Justification::right);

    // nav
    g.setColour (col::panel); g.fillRect (0, 69, 92, getHeight() - 69 - 70);
    for (int i = 0; i < 8; ++i)
    {
        auto r = nav[i].getBounds().toFloat();
        const bool sel = i == section, planned = i >= 2 && i <= 6;
        if (sel)
        {
            g.setColour (col::blue.withAlpha (0.14f)); g.fillRoundedRectangle (r.reduced (6, 2), 7);
            g.setColour (col::blue); g.fillRoundedRectangle (0, r.getY() + 10, 3, r.getHeight() - 20, 1.5f);
        }
        const auto c = sel ? col::cyan : col::dim.withAlpha (planned ? 0.55f : 1.0f);
        g.setColour (c);
        g.strokePath (icon (i), juce::PathStrokeType (1.6f), juce::AffineTransform::translation (r.getCentreX() - 12, r.getY() + 10));
        g.setFont (font (10.5f, true));
        g.drawText (sectionNames[i], r.withTrimmedTop (38).withHeight (14), juce::Justification::centred);
    }

    // bottom bar
    const float y = (float) getHeight() - 70;
    g.setColour (col::panel); g.fillRect (0.0f, y, (float) getWidth(), 70.0f);
    g.setColour (col::line); g.drawHorizontalLine ((int) y, 0, (float) getWidth());
    auto meter = [&] (float x, const juce::String& label, const float (&lvl)[2])
    {
        g.setColour (col::dim); g.setFont (font (10.0f, true));
        g.drawText (label, (int) x, (int) y + 8, 60, 12, juce::Justification::left);
        g.drawText (juce::Decibels::toString (juce::Decibels::gainToDecibels (juce::jmax (lvl[0], lvl[1])), 1),
                    (int) x + 80, (int) y + 8, 80, 12, juce::Justification::right);
        for (int c = 0; c < 2; ++c)
        {
            juce::Rectangle<float> r (x, y + 26 + c * 13, 160, 8);
            g.setColour (col::bg); g.fillRoundedRectangle (r, 3);
            const float n = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (lvl[c], -60.0f) + 60.0f) / 60.0f);
            g.setGradientFill ({ col::blue, x, 0, lvl[c] >= 1.0f ? col::orange : col::cyan, x + 160, 0, false });
            g.fillRoundedRectangle (r.withWidth (160 * n), 3);
        }
    };
    meter (18, "INPUT", inLvl);
    meter (196, "OUTPUT", outLvl);

    g.setColour (col::dim); g.setFont (font (10.0f, true));
    g.drawText ("STEREO CORRELATION", 378, (int) y + 8, 150, 12, juce::Justification::left);
    juce::Rectangle<float> cr (378, y + 30, 150, 8);
    g.setColour (col::bg); g.fillRoundedRectangle (cr, 3);
    g.setColour (col::line); g.drawVerticalLine ((int) cr.getCentreX(), y + 26, y + 42);
    g.setColour (corr < 0 ? col::orange : col::green);
    g.fillRoundedRectangle (cr.getX() + (corr + 1) * 0.5f * cr.getWidth() - 3, y + 27, 6, 14, 2);
    g.setColour (col::dim); g.setFont (font (9.0f));
    g.drawText ("-1", 378, (int) y + 46, 20, 12, juce::Justification::left);
    g.drawText ("+1", 508, (int) y + 46, 20, 12, juce::Justification::right);

    const double sr = proc.getSampleRate() > 0 ? proc.getSampleRate() : 44100.0;
    spectrum.draw (g, { 548, y + 8, (float) getWidth() - 548 - 210, 54 }, sr, col::violet);

    g.setFont (font (10.5f)); g.setColour (col::dim);
    const int x = getWidth() - 196;
    g.drawText ("Latency  " + juce::String (proc.getLatencySamples()) + " smp  (" + juce::String (1000.0 * proc.getLatencySamples() / sr, 2) + " ms)", x, (int) y + 8, 184, 14, juce::Justification::right);
    g.drawText (juce::String (sr / 1000.0, 1) + " kHz  |  " + (proc.getMainBusNumOutputChannels() == 1 ? "Mono" : "Stereo"), x, (int) y + 25, 184, 14, juce::Justification::right);
    g.drawText ("Gain reduction: no dynamics yet", x, (int) y + 42, 184, 14, juce::Justification::right);
}

void MorphixView::resized()
{
    prev.setBounds (262, 20, 28, 28);
    name.setBounds (294, 20, 230, 28);
    next.setBounds (528, 20, 28, 28);
    undo.setBounds (574, 20, 54, 28);
    redo.setBounds (632, 20, 54, 28);
    ab.setBounds (704, 20, 32, 28);
    copy.setBounds (740, 20, 52, 28);
    bypass->setBounds (812, 20, 74, 28);
    mix->setBounds (892, 2, 68, 64);
    output->setBounds (962, 2, 68, 64);
    settings.setBounds (1038, 30, 84, 26);
    help.setBounds (1128, 30, 30, 26);
    for (int i = 0; i < 8; ++i) nav[i].setBounds (0, 76 + i * 76, 92, 74);
    for (auto& p : pages) p->setBounds (104, 80, designW - 116, designH - 80 - 80);
    browser.setBounds (getLocalBounds());
}

MorphixEditor::MorphixEditor (MorphixProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&look);
    view = std::make_unique<MorphixView> (p);
    addAndMakeVisible (*view);
    view->setSize (MorphixView::designW, MorphixView::designH);
    sendLookAndFeelChange(); // controls built before attachment pick up the theme
    setResizable (true, true);
    setResizeLimits (885, 570, 1770, 1140);
    getConstrainer()->setFixedAspectRatio ((double) MorphixView::designW / MorphixView::designH);
    setSize (MorphixView::designW, MorphixView::designH);
    startTimerHz (30);
}

MorphixEditor::~MorphixEditor()
{
    stopTimer();
    view.reset();
    setLookAndFeel (nullptr);
}

void MorphixEditor::resized()
{
    if (view != nullptr)
        view->setTransform (juce::AffineTransform::scale ((float) getWidth() / MorphixView::designW));
}

void MorphixEditor::timerCallback() { view->tick(); }
