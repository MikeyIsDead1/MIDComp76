#include "PluginEditor.h"

using namespace crayon;

//==============================================================================
CrayonLookAndFeel::CrayonLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, paper);
    setColour (juce::PopupMenu::textColourId, ink);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xffffd966));
    setColour (juce::PopupMenu::highlightedTextColourId, ink);
    setColour (juce::AlertWindow::backgroundColourId, paper);
    setColour (juce::AlertWindow::textColourId, ink);
    setColour (juce::AlertWindow::outlineColourId, ink);
    setColour (juce::TextButton::textColourOffId, ink);
    setColour (juce::TextButton::textColourOnId, ink);
    setColour (juce::TooltipWindow::backgroundColourId, paper);
    setColour (juce::TooltipWindow::textColourId, ink);
    setColour (juce::TooltipWindow::outlineColourId, ink);
}

juce::Font CrayonLookAndFeel::getTextButtonFont (juce::TextButton&, int h) { return font ((float) h * 0.5f); }
juce::Font CrayonLookAndFeel::getPopupMenuFont() { return font (16.0f); }

void CrayonLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg,
                                              bool highlighted, bool down)
{
    auto p = wobblyRect (b.getLocalBounds().toFloat().reduced (2.0f), seedOf (&b), 1.5f);
    g.setColour (down ? bg.darker (0.2f) : (highlighted ? bg.brighter (0.15f) : bg));
    g.fillPath (p);
    scribble (g, p, ink, 2.4f);
}

//==============================================================================
namespace
{
using K = widgets::Knob;
std::vector<K::Tick> scale0to10() { std::vector<K::Tick> t; for (int i = 0; i <= 10; ++i) t.push_back ({ (float) i, juce::String (i) }); return t; }
std::vector<K::Tick> scale1to7()  { std::vector<K::Tick> t; for (int i = 1; i <= 7; ++i)  t.push_back ({ (float) i, juce::String (i) }); return t; }
juce::String dbText (float db) { return (db >= 0.0f ? "+" : "") + juce::String (db, 1) + " dB"; }
juce::String attackText (float pos)  { return juce::String ((int) std::lround (mc::attackSeconds (pos) * 1.0e6f)) + " us"; }
juce::String releaseText (float pos) { const float s = mc::releaseSeconds (pos); return s >= 1.0f ? juce::String (s, 2) + " s" : juce::String ((int) std::lround (s * 1000.0f)) + " ms"; }
}

MIDCompEditor::MIDCompEditor (MIDCompProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      inputKnob   (*p.apvts.getParameter ("input"),   &p.undoManager, "INPUT",   scale0to10(), [] (float v) { return dbText (mc::inputDb (v)); },  juce::Colour (0xffe8b80c)),
      outputKnob  (*p.apvts.getParameter ("output"),  &p.undoManager, "OUTPUT",  scale0to10(), [] (float v) { return dbText (mc::outputDb (v)); }, juce::Colour (0xffe8b80c)),
      attackKnob  (*p.apvts.getParameter ("attack"),  &p.undoManager, "ATTACK",  scale1to7(),  attackText,  juce::Colour (0xff3a7bd5)),
      releaseKnob (*p.apvts.getParameter ("release"), &p.undoManager, "RELEASE", scale1to7(),  releaseText, juce::Colour (0xff3a7bd5)),
      ratio20  (*p.apvts.getParameter ("ratio"), &p.undoManager, 3, "20", juce::Colour (0xffff9a8a), 4),
      ratio12  (*p.apvts.getParameter ("ratio"), &p.undoManager, 2, "12", juce::Colour (0xffff9a8a), 4),
      ratio8   (*p.apvts.getParameter ("ratio"), &p.undoManager, 1, "8",  juce::Colour (0xffff9a8a), 4),
      ratio4   (*p.apvts.getParameter ("ratio"), &p.undoManager, 0, "4",  juce::Colour (0xffff9a8a), 4),
      ratioAll (*p.apvts.getParameter ("ratio"), &p.undoManager, 4, "ALL", juce::Colour (0xffe0463c)),
      meterGR  (*p.apvts.getParameter ("meter"), &p.undoManager, 0, "GR",  juce::Colour (0xffffe14d)),
      meter8   (*p.apvts.getParameter ("meter"), &p.undoManager, 1, "+8",  juce::Colour (0xffffe14d)),
      meter4   (*p.apvts.getParameter ("meter"), &p.undoManager, 2, "+4",  juce::Colour (0xffffe14d)),
      meterOff (*p.apvts.getParameter ("meter"), &p.undoManager, 3, "OFF", juce::Colour (0xffffe14d)),
      powerBtn (*p.apvts.getParameter ("power"), &p.undoManager, "POWER ON", "POWER OFF", juce::Colour (0xff9be08a))
{
    setLookAndFeel (&lnf);

    for (auto* c : std::initializer_list<juce::Component*> { &undoBtn, &redoBtn, &prevBtn, &nextBtn, &menuBtn, &abBtn, &setupBtn, &saveBtn, &presetBar,
                                                              &inputKnob, &outputKnob, &attackKnob, &releaseKnob,
                                                              &ratio20, &ratio12, &ratio8, &ratio4, &ratioAll,
                                                              &meterGR, &meter8, &meter4, &meterOff, &vu, &powerBtn })
        addAndMakeVisible (*c);

    abBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xffffe08a));
    setupBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xffffb3b3));
    saveBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xffc9f0b0));

    undoBtn.setTooltip ("Undo");
    redoBtn.setTooltip ("Redo");
    prevBtn.setTooltip ("Previous preset");
    nextBtn.setTooltip ("Next preset");
    abBtn.setTooltip ("Copy this setup to the other one (A/B compare)");
    setupBtn.setTooltip ("Switch between setup A and setup B");
    saveBtn.setTooltip ("Save the current settings as a preset file");
    inputKnob.setTooltip ("Drive into the fixed threshold - more input = more compression (and level)");
    outputKnob.setTooltip ("Level after compression. Doesn't change the amount of compression; hotter = dirtier");
    attackKnob.setTooltip ("1 = slowest (800 us) ... 7 = fastest (20 us)");
    releaseKnob.setTooltip ("1 = slowest (1.1 s) ... 7 = fastest (50 ms)");
    ratioAll.setTooltip ("All buttons in: harder, lagging attack, grittier");

    undoBtn.onClick  = [this] { proc.getUndo().undo(); refresh(); };
    redoBtn.onClick  = [this] { proc.getUndo().redo(); refresh(); };
    prevBtn.onClick  = [this] { proc.stepPreset (-1); };
    nextBtn.onClick  = [this] { proc.stepPreset (1); };
    abBtn.onClick    = [this] { proc.copyToOtherSetup(); };
    setupBtn.onClick = [this] { proc.toggleSetup(); };
    saveBtn.onClick  = [this] { saveToFile(); };
    menuBtn.onClick  = [this] { showMainMenu(); };
    presetBar.onClick = [this] { showPresetMenu(); };

    proc.addChangeListener (this);
    refresh();
    setSize (1040, 440);
    startTimerHz (30);
}

MIDCompEditor::~MIDCompEditor()
{
    stopTimer();
    proc.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void MIDCompEditor::resized()
{
    const int W = getWidth();
    const int y = 6, h = 34;
    undoBtn.setBounds (66, y, 40, h);   redoBtn.setBounds (108, y, 40, h);
    prevBtn.setBounds (152, y, 40, h);  nextBtn.setBounds (194, y, 40, h);
    abBtn.setBounds (244, y, 72, h);    setupBtn.setBounds (320, y, 84, h);
    saveBtn.setBounds (408, y, 56, h);  menuBtn.setBounds (W - 58, y, 50, h);
    presetBar.setBounds (8, 46, W - 16, 38);

    // Everything on the faceplate is centred on this line (the middle of the panel, below its stripe)
    const int cy = 244;
    auto centred = [cy] (int x, int w, int contentH) { return juce::Rectangle<int> (x, cy - contentH / 2, w, contentH); };

    inputKnob.setBounds   (centred (20, 170, 218));
    ratio20.setBounds (200, 150, 62, 42);   ratio12.setBounds (200, 196, 62, 42);
    ratio8.setBounds  (200, 242, 62, 42);   ratio4.setBounds  (200, 288, 62, 42);
    ratioAll.setBounds (200, 336, 62, 34);
    vu.setBounds (centred (272, 320, 232));
    meterGR.setBounds  (602, 150, 62, 42);  meter8.setBounds (602, 196, 62, 42);
    meter4.setBounds   (602, 242, 62, 42);  meterOff.setBounds (602, 288, 62, 42);
    attackKnob.setBounds  (centred (682, 104, 152));
    releaseKnob.setBounds (centred (788, 104, 152));
    outputKnob.setBounds  (centred (896, 128, 176));
    powerBtn.setBounds (24, 398, 140, 34);
}

void MIDCompEditor::paint (juce::Graphics& g)
{
    g.fillAll (paper);

    g.setColour (juce::Colour (0xff6ea8e0).withAlpha (0.16f));    // exercise-book lines
    for (int y = 28; y < getHeight(); y += 28)
        g.drawLine (0.0f, (float) y, (float) getWidth(), (float) y, 1.0f);

    // logo
    auto logo = wobblyEllipse (juce::Rectangle<float> (46.0f, 46.0f).withCentre ({ 33.0f, 25.0f }), 11, 1.6f);
    g.setColour (juce::Colour (0xffe0463c).withAlpha (0.85f));
    g.fillPath (logo);
    scribble (g, logo, ink, 2.6f);
    wonkyText (g, "MID", 33.0f, 12.0f, 22.0f, paper, 21, true);

    // the faceplate: a blue-stripe style panel
    const int W = getWidth();
    const auto panel = juce::Rectangle<float> (8.0f, 92.0f, (float) W - 16.0f, 300.0f);
    auto pp = wobblyRect (panel, 61, 2.0f);
    g.setColour (juce::Colour (0xffcfe0f2));
    g.fillPath (pp);
    hatch (g, pp, juce::Colour (0xff6f9bc9).withAlpha (0.35f), 62, 11.0f);
    auto stripe = wobblyRect (juce::Rectangle<float> (panel.getX() + 4.0f, panel.getY() + 4.0f, panel.getWidth() - 8.0f, 11.0f), 63, 1.0f);
    g.setColour (juce::Colour (0xff3a7bd5));
    g.fillPath (stripe);
    scribble (g, stripe, ink, 2.0f);
    scribble (g, pp, ink, 4.0f);

    for (auto sc : { P (24.0f, 112.0f), P ((float) W - 24.0f, 112.0f), P (24.0f, 376.0f), P ((float) W - 24.0f, 376.0f) })   // screws
    {
        auto s = wobblyEllipse (juce::Rectangle<float> (14.0f, 14.0f).withCentre (sc), (int) sc.x + (int) sc.y, 0.6f);
        g.setColour (paper); g.fillPath (s); scribble (g, s, ink, 2.0f);
        scribble (g, wobblyLine ({ sc.x - 4.0f, sc.y + 3.0f }, { sc.x + 4.0f, sc.y - 3.0f }, (int) sc.y, 0.3f), ink, 1.8f);
    }

    wonkyText (g, "RATIO", 231.0f, 118.0f, 20.0f, ink, 71, true);
    wonkyText (g, "METER", 633.0f, 118.0f, 20.0f, ink, 72, true);
    for (float x : { 268.0f, 672.0f, 890.0f })
        scribble (g, wobblyLine ({ x, 126.0f }, { x, 362.0f }, (int) x), ink.withAlpha (0.3f), 2.0f);

    // footer
    wonkyText (g, "MIDComp76", (float) W - 180.0f, 388.0f, 34.0f, juce::Colour (0xffd8281c), 81, true);
    g.setColour (ink.withAlpha (0.65f));
    g.setFont (font (14.0f, false));
    g.drawText ("peak limiter / compressor", W - 330, 420, 316, 18, juce::Justification::centredRight);
}

void MIDCompEditor::refresh()
{
    presetBar.setText ((proc.isSetupB() ? "B: " : "A: ") + proc.getPresetName());
    setupBtn.setButtonText (proc.isSetupB() ? "Setup B" : "Setup A");
    abBtn.setButtonText (proc.isSetupB() ? "B -> A" : "A -> B");
    undoBtn.setEnabled (proc.getUndo().canUndo());
    redoBtn.setEnabled (proc.getUndo().canRedo());
}

void MIDCompEditor::timerCallback()
{
    // VU ballistics: ~300 ms to reach the reading, like a real VU meter
    const int mode = (int) std::lround (proc.apvts.getRawParameterValue ("meter")->load());
    float target = 0.0f;
    juce::String text = "OFF";
    switch (mode)
    {
        case mc::MeterGR: target = widgets::VUMeter::positionForVu (-proc.getGainReductionDb()); text = "GR"; break;
        case mc::Meter8:  target = widgets::VUMeter::positionForVu (proc.getOutputRmsDb() - mc::kVuRefPlus8); text = "+8 dBm"; break;
        case mc::Meter4:  target = widgets::VUMeter::positionForVu (proc.getOutputRmsDb() - mc::kVuRefPlus4); text = "+4 dBm"; break;
        default: break;
    }
    needle += (target - needle) * (1.0f - std::exp (-(1.0f / 30.0f) / 0.07f));
    vu.setNeedle (needle, text);

    undoBtn.setEnabled (proc.getUndo().canUndo());
    redoBtn.setEnabled (proc.getUndo().canRedo());
}

//==============================================================================
void MIDCompEditor::showError (const juce::String& msg)
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "MIDComp76", msg);
}

void MIDCompEditor::showPresetMenu()
{
    juce::PopupMenu m;
    const auto names = proc.getPresetNames();
    const int numFactory = proc.getNumFactoryPresets();
    for (int i = 0; i < names.size(); ++i)
    {
        if (i == numFactory) m.addSeparator();
        m.addItem (i + 1, names[i], true, names[i] == proc.getPresetName());
    }
    m.addSeparator();
    m.addItem (1000, "Load from file...");

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBar),
                     [safe = juce::Component::SafePointer<MIDCompEditor> (this)] (int r)
                     {
                         if (safe == nullptr || r == 0) return;
                         if (r == 1000) safe->loadFromFile();
                         else safe->proc.loadPresetByIndex (r - 1);
                     });
}

void MIDCompEditor::showMainMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Load preset file...");
    m.addItem (2, "Save preset file...");
    m.addItem (3, "Open preset folder");
    m.addSeparator();
    m.addItem (4, "Reset to default");
    m.addSeparator();
    m.addItem (5, "About MIDComp76");

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuBtn),
                     [safe = juce::Component::SafePointer<MIDCompEditor> (this)] (int r)
                     {
                         if (safe == nullptr) return;
                         if (r == 1) safe->loadFromFile();
                         if (r == 2) safe->saveToFile();
                         if (r == 3) { MIDCompProcessor::getUserPresetFolder().createDirectory(); MIDCompProcessor::getUserPresetFolder().revealToUser(); }
                         if (r == 4) safe->proc.resetToDefault();
                         if (r == 5)
                             juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "MIDComp76",
                                 "A crayon-drawn 1176-style peak limiter / compressor.\n\nInput drives the signal into a fixed threshold; Output sets the level afterwards. "
                                 "Attack and Release run fastest clockwise (7). Shift-click a ratio button for All buttons in.\n\n"
                                 "Double-click a knob to reset it.");
                     });
}

void MIDCompEditor::saveToFile()
{
    MIDCompProcessor::getUserPresetFolder().createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save preset as...", MIDCompProcessor::getUserPresetFolder(), "*.mc76preset");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<MIDCompEditor> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr || fc.getResult() == juce::File()) return;
                              const auto r = safe->proc.savePresetFile (fc.getResult());
                              if (r.failed()) safe->showError (r.getErrorMessage());
                          });
}

void MIDCompEditor::loadFromFile()
{
    MIDCompProcessor::getUserPresetFolder().createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Open a preset", MIDCompProcessor::getUserPresetFolder(), "*.mc76preset");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer<MIDCompEditor> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr || fc.getResult() == juce::File()) return;
                              const auto r = safe->proc.loadPresetFile (fc.getResult());
                              if (r.failed()) safe->showError (r.getErrorMessage());
                          });
}
