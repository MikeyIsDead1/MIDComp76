#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>

namespace mc
{
//==============================================================================
// Control mappings. The 1176 has no printed values; these are the published ranges.
//   Attack  20 - 800 microseconds, release 50 ms - 1.1 s, both FASTEST fully clockwise (faceplate 1..7).
//   Input / Output are 0..10 dials (calibrated here: see inputDb / outputDb).
//==============================================================================
inline float inputDb (float pos)  { return -24.0f + 3.6f * pos; }       // 0..10  ->  -24 .. +12 dB into the fixed threshold
inline float outputDb (float pos) { return -24.0f + 4.8f * pos; }       // 0..10  ->  -24 .. +24 dB
inline float attackSeconds (float pos)  { return 800.0e-6f * std::pow (20.0f / 800.0f, (pos - 1.0f) / 6.0f); }   // 1 = 800 us, 7 = 20 us
inline float releaseSeconds (float pos) { return 1.1f * std::pow (0.05f / 1.1f, (pos - 1.0f) / 6.0f); }          // 1 = 1.1 s,  7 = 50 ms

enum Ratio { R4 = 0, R8, R12, R20, RAll };
enum MeterMode { MeterGR = 0, Meter8, Meter4, MeterOff };

// ---- Design choices (the 1176 is an analogue circuit; these are set from the published behaviour) ----
constexpr float kThresholdAt4  = -24.0f;   // dBFS at 4:1. SOS quotes the hardware's internal threshold as -32 dBm at 4:1 ...
constexpr float kThresholdSpan = 7.0f;     // ... rising to -25 dBm at 20:1, i.e. 7 dB higher; 8:1 and 12:1 are spaced logarithmically
constexpr float kKneeDb        = 6.0f;     // the 1176 is a soft-knee design
constexpr float kAllRatio      = 18.0f;    // 'All buttons in': between 12:1 and 20:1
constexpr float kAllThresholdOffset = -3.0f;   // ... compresses earlier (bias points change)
constexpr float kAllAttackFactor    = 3.0f;    // ... with a lag on the attack of initial transients
constexpr float kReleaseSlowFactor  = 2.5f;    // program-dependent release: up to 2.5x slower after sustained reduction
constexpr float kVuRefPlus4 = -18.0f, kVuRefPlus8 = -14.0f;   // dBFS that read 0 VU in the +4 / +8 meter positions

inline float ratioValue (int idx)
{
    static const float r[5] = { 4.0f, 8.0f, 12.0f, 20.0f, kAllRatio };
    return r[juce::jlimit (0, 4, idx)];
}
inline float thresholdDb (int idx)
{
    if (idx >= RAll) return kThresholdAt4 + kThresholdSpan + kAllThresholdOffset;
    const float t = std::log (ratioValue (idx) / 4.0f) / std::log (20.0f / 4.0f);
    return kThresholdAt4 + kThresholdSpan * t;
}

struct FactoryPreset { const char* name; int ratio; float attack, release, input, output; };
extern const FactoryPreset kFactoryPresets[4];
} // namespace mc

//==============================================================================
class MIDCompProcessor : public juce::AudioProcessor,
                         public juce::ChangeBroadcaster
{
public:
    MIDCompProcessor();
    ~MIDCompProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MIDComp76"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.2; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //== meters (read by the editor) ===========================================
    float getGainReductionDb() const { return grNow.load(); }      // average over the last block, dB (>= 0)
    float getOutputRmsDb() const     { return outRmsNow.load(); }  // average over the last block, dBFS
    float takeGainReductionPeak()    { return grPeak.exchange (0.0f); }

    //== presets / A-B / undo ===================================================
    juce::StringArray getPresetNames() const;
    int  getNumFactoryPresets() const { return 4; }
    void loadPresetByIndex (int index);
    void stepPreset (int delta);
    juce::Result savePresetFile (const juce::File&);
    juce::Result loadPresetFile (const juce::File&);
    static juce::File getUserPresetFolder();
    juce::String getPresetName() const { return presetName[(size_t) activeSetup]; }
    void resetToDefault();

    bool isSetupB() const { return activeSetup == 1; }
    void toggleSetup();
    void copyToOtherSetup();

    juce::UndoManager& getUndo() { return undoManager; }

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void applyParams (int ratio, float attack, float release, float input, float output);

    // audio state
    double sampleRate = 44100.0;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> inGain, outGain;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> wetMix;
    float grDb = 0.0f, sustain = 0.0f;
    float dcX[2] { 0, 0 }, dcY[2] { 0, 0 };

    std::atomic<float>* inputP = nullptr; std::atomic<float>* outputP = nullptr; std::atomic<float>* attackP = nullptr;
    std::atomic<float>* releaseP = nullptr; std::atomic<float>* ratioP = nullptr; std::atomic<float>* powerP = nullptr;

    std::atomic<float> grNow { 0.0f }, outRmsNow { -200.0f }, grPeak { 0.0f };

    juce::ValueTree setupSlot[2];
    juce::String presetName[2] { "Default Preset", "Default Preset" };
    int activeSetup = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MIDCompProcessor)
};
