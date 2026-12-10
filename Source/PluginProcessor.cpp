#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace mc
{
// Factory presets. Ratio / Attack / Release come from published 1176 guidance for each source (see README);
// Input and Output were calibrated with the test harness so the Input dial gives the target amount of gain
// reduction on material peaking around -10 dBFS, and Output matches loudness with the plugin bypassed.
const FactoryPreset kFactoryPresets[4] = {
    { "Default Preset", R4, 3.0f, 5.0f, 4.1f, 7.1f },
    { "Guitar Bus",     R4, 3.5f, 6.0f, 4.0f, 7.1f },
    { "Bass Bus",       R4, 3.5f, 4.5f, 4.3f, 7.1f },
    { "Instrument Bus", R4, 2.0f, 4.0f, 4.0f, 7.2f }
};
} // namespace mc

using namespace mc;

namespace
{
// Soft saturation with unit small-signal gain and zero output for zero input. The bias gives it even harmonics too
// (like a class-A amplifier); the tanh gives the odd ones.
inline float shape (float x, float d, float b) noexcept
{
    const float tb = std::tanh (d * b);
    return (std::tanh (d * (x + b)) - tb) / (d * (1.0f - tb * tb));
}
} // namespace

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout MIDCompProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "input", 1 }, "Input", juce::NormalisableRange<float> (0.0f, 10.0f, 0.01f), kFactoryPresets[0].input));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "output", 1 }, "Output", juce::NormalisableRange<float> (0.0f, 10.0f, 0.01f), kFactoryPresets[0].output));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "attack", 1 }, "Attack", juce::NormalisableRange<float> (1.0f, 7.0f, 0.01f), kFactoryPresets[0].attack));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "release", 1 }, "Release", juce::NormalisableRange<float> (1.0f, 7.0f, 0.01f), kFactoryPresets[0].release));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "ratio", 1 }, "Ratio", juce::StringArray { "4:1", "8:1", "12:1", "20:1", "All" }, (int) kFactoryPresets[0].ratio));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "meter", 1 }, "Meter", juce::StringArray { "GR", "+8", "+4", "Off" }, 0));
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "power", 1 }, "Power", true));
    return layout;
}

MIDCompProcessor::MIDCompProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "PARAMS", createLayout())
{
    inputP   = apvts.getRawParameterValue ("input");
    outputP  = apvts.getRawParameterValue ("output");
    attackP  = apvts.getRawParameterValue ("attack");
    releaseP = apvts.getRawParameterValue ("release");
    ratioP   = apvts.getRawParameterValue ("ratio");
    powerP   = apvts.getRawParameterValue ("power");

    setupSlot[0] = setupSlot[1] = apvts.copyState();
}

bool MIDCompProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) && out == l.getMainInputChannelSet();
}

juce::AudioProcessorEditor* MIDCompProcessor::createEditor() { return new MIDCompEditor (*this); }

//==============================================================================
// DSP
//==============================================================================
void MIDCompProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    inGain.reset (sr, 0.02);   inGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (inputDb (inputP->load())));
    outGain.reset (sr, 0.02);  outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputDb (outputP->load())));
    wetMix.reset (sr, 0.01);   wetMix.setCurrentAndTargetValue (powerP->load() > 0.5f ? 1.0f : 0.0f);
    grDb = 0.0f; sustain = 0.0f;
    for (int c = 0; c < 2; ++c) dcX[c] = dcY[c] = 0.0f;
}

void MIDCompProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int nCh = juce::jmin (2, buffer.getNumChannels());
    const int numSamples = buffer.getNumSamples();
    if (nCh == 0 || numSamples == 0) return;

    // ---- per-block settings ----
    const int   ratioIdx = juce::jlimit (0, 4, (int) std::lround (ratioP->load()));
    const bool  allIn    = ratioIdx == RAll;
    const float ratio    = ratioValue (ratioIdx);
    const float thresh   = thresholdDb (ratioIdx);
    const float slope    = 1.0f - 1.0f / ratio;

    const float attackT   = attackSeconds (attackP->load()) * (allIn ? kAllAttackFactor : 1.0f);
    const float attackA   = 1.0f - std::exp (-1.0f / (attackT * (float) sampleRate));
    const float releaseT  = releaseSeconds (releaseP->load());
    const float releaseRate = 1.0f / (releaseT * (float) sampleRate);
    const float sustainRate = 1.0f / (0.25f * (float) sampleRate);

    const float dIn = 0.6f, bIn = 0.12f;                                   // input amplifier colour
    const float dOut = allIn ? 1.6f : 0.8f, bOut = allIn ? 0.2f : 0.15f;   // output stage: gets dirtier as Output goes up, and in All mode

    inGain.setTargetValue (juce::Decibels::decibelsToGain (inputDb (inputP->load())));
    outGain.setTargetValue (juce::Decibels::decibelsToGain (outputDb (outputP->load())));
    wetMix.setTargetValue (powerP->load() > 0.5f ? 1.0f : 0.0f);

    float* d[2] = { buffer.getWritePointer (0), nCh > 1 ? buffer.getWritePointer (1) : nullptr };
    double msSum = 0.0;
    float grSum = 0.0f, grMax = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        const float gi = inGain.getNextValue(), go = outGain.getNextValue(), wm = wetMix.getNextValue();

        float dry[2] { 0, 0 }, xin[2] { 0, 0 }, peak = 0.0f;
        for (int c = 0; c < nCh; ++c)
        {
            dry[c] = d[c][i];
            xin[c] = dry[c] * gi;
            peak = juce::jmax (peak, std::abs (xin[c]));     // stereo-linked peak detector: the louder channel drives both
        }

        // ---- gain computer: fixed threshold, soft knee, selectable ratio ----
        const float level = peak > 1.0e-6f ? 20.0f * std::log10 (peak) : -120.0f;
        const float over = level - thresh;
        float target = 0.0f;
        if (2.0f * over > kKneeDb)        target = slope * over;
        else if (2.0f * over > -kKneeDb)  { const float t = over + kKneeDb * 0.5f; target = slope * t * t / (2.0f * kKneeDb); }

        // ---- attack / program-dependent release (dB domain) ----
        if (target > grDb)
            grDb += (target - grDb) * attackA;
        else
        {
            const float slow = 1.0f + (kReleaseSlowFactor - 1.0f) * sustain;   // fast after transients, slower after sustained reduction
            grDb += (target - grDb) * (releaseRate / slow);
            if (grDb < 1.0e-4f) grDb = 0.0f;
        }
        sustain += (juce::jmin (1.0f, grDb * 0.1f) - sustain) * sustainRate;

        const float g = grDb > 1.0e-3f ? std::exp (-grDb * 0.11512925f) : 1.0f;

        // ---- audio path: input amp -> gain-reduction element -> output stage ----
        for (int c = 0; c < nCh; ++c)
        {
            float s = shape (xin[c], dIn, bIn) * g * go;
            s = shape (s, dOut, bOut);
            const float y = s - dcX[c] + 0.9995f * dcY[c];      // DC blocker (the bias in the colour stages)
            dcX[c] = s; dcY[c] = y;

            const float out = dry[c] + (y - dry[c]) * wm;       // Power switch, click-free
            d[c][i] = out;
            msSum += (double) out * (double) out;
        }

        grSum += grDb;
        grMax = juce::jmax (grMax, grDb);
    }

    grNow.store (grSum / (float) numSamples);
    outRmsNow.store ((float) (10.0 * std::log10 (msSum / (double) (numSamples * nCh) + 1.0e-12)));
    if (grMax > grPeak.load()) grPeak.store (grMax);
}

//==============================================================================
// Presets, A/B, state
//==============================================================================
void MIDCompProcessor::applyParams (int ratio, float attack, float release, float input, float output)
{
    auto set = [this] (const char* id, float denormalised)
    {
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (denormalised));
    };
    set ("ratio", (float) ratio);
    set ("attack", attack);
    set ("release", release);
    set ("input", input);
    set ("output", output);
    set ("power", 1.0f);          // the Meter selector is left alone: it's a viewing choice, not part of the sound
}

juce::File MIDCompProcessor::getUserPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("MIDComp76").getChildFile ("Presets");
}

juce::StringArray MIDCompProcessor::getPresetNames() const
{
    juce::StringArray names;
    for (auto& p : kFactoryPresets) names.add (p.name);

    auto files = getUserPresetFolder().findChildFiles (juce::File::findFiles, false, "*.mc76preset");
    files.sort();
    for (auto& f : files) names.add (f.getFileNameWithoutExtension());
    return names;
}

void MIDCompProcessor::loadPresetByIndex (int index)
{
    if (juce::isPositiveAndBelow (index, 4))
    {
        undoManager.beginNewTransaction();
        const auto& p = kFactoryPresets[index];
        applyParams (p.ratio, p.attack, p.release, p.input, p.output);
        presetName[(size_t) activeSetup] = p.name;
        sendChangeMessage();
        return;
    }

    auto files = getUserPresetFolder().findChildFiles (juce::File::findFiles, false, "*.mc76preset");
    files.sort();
    const int u = index - 4;
    if (juce::isPositiveAndBelow (u, files.size()))
        loadPresetFile (files[u]);
}

void MIDCompProcessor::stepPreset (int delta)
{
    const auto names = getPresetNames();
    const int n = names.size();
    int idx = names.indexOf (presetName[(size_t) activeSetup]);
    idx = idx < 0 ? (delta > 0 ? 0 : n - 1) : (idx + delta + n) % n;
    loadPresetByIndex (idx);
}

void MIDCompProcessor::resetToDefault() { loadPresetByIndex (0); }

juce::Result MIDCompProcessor::savePresetFile (const juce::File& file)
{
    auto target = file.withFileExtension ("mc76preset");
    target.getParentDirectory().createDirectory();
    auto xml = apvts.copyState().createXml();
    if (xml == nullptr || ! xml->writeTo (target))
        return juce::Result::fail ("Couldn't write " + target.getFullPathName());

    presetName[(size_t) activeSetup] = target.getFileNameWithoutExtension();
    sendChangeMessage();
    return juce::Result::ok();
}

juce::Result MIDCompProcessor::loadPresetFile (const juce::File& file)
{
    auto xml = juce::parseXML (file);
    if (xml == nullptr) return juce::Result::fail (file.getFileName() + " isn't a MIDComp76 preset");

    auto tree = juce::ValueTree::fromXml (*xml);
    if (! tree.hasType (apvts.state.getType())) return juce::Result::fail (file.getFileName() + " isn't a MIDComp76 preset");

    undoManager.beginNewTransaction();
    apvts.replaceState (tree);
    presetName[(size_t) activeSetup] = file.getFileNameWithoutExtension();
    sendChangeMessage();
    return juce::Result::ok();
}

void MIDCompProcessor::toggleSetup()
{
    setupSlot[activeSetup] = apvts.copyState();
    activeSetup ^= 1;
    undoManager.beginNewTransaction();
    apvts.replaceState (setupSlot[activeSetup]);
    sendChangeMessage();
}

void MIDCompProcessor::copyToOtherSetup()
{
    setupSlot[1 - activeSetup] = apvts.copyState();
    presetName[1 - activeSetup] = presetName[activeSetup];
    sendChangeMessage();
}

void MIDCompProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    setupSlot[activeSetup] = apvts.copyState();

    juce::ValueTree root ("MIDCOMP76");
    root.setProperty ("setup", activeSetup, nullptr);
    root.setProperty ("nameA", presetName[0], nullptr);
    root.setProperty ("nameB", presetName[1], nullptr);

    juce::ValueTree a ("SETUP_A"), b ("SETUP_B");
    a.addChild (setupSlot[0].createCopy(), -1, nullptr);
    b.addChild (setupSlot[1].createCopy(), -1, nullptr);
    root.addChild (a, -1, nullptr);
    root.addChild (b, -1, nullptr);

    if (auto xml = root.createXml()) copyXmlToBinary (*xml, dest);
}

void MIDCompProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName ("MIDCOMP76")) return;

    auto root = juce::ValueTree::fromXml (*xml);
    auto a = root.getChildWithName ("SETUP_A").getChild (0);
    auto b = root.getChildWithName ("SETUP_B").getChild (0);
    if (! a.isValid() || ! b.isValid()) return;

    setupSlot[0] = a;
    setupSlot[1] = b;
    activeSetup = juce::jlimit (0, 1, (int) root.getProperty ("setup", 0));
    presetName[0] = root.getProperty ("nameA", "Default Preset").toString();
    presetName[1] = root.getProperty ("nameB", "Default Preset").toString();

    apvts.replaceState (setupSlot[activeSetup]);
    undoManager.clearUndoHistory();
    sendChangeMessage();
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MIDCompProcessor();
}
