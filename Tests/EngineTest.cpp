// Headless test: compressor behaviour vs the published 1176 specs, presets, A/B, undo, state.
// Run with MIDCOMP_CALIBRATE=1 to print the Input/Output dial positions that hit each preset's target.
#include "PluginProcessor.h"
#include "Crayon.h"
#include <cstdio>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf ("FAIL  %s  (line %d)\n", #cond, __LINE__); ++failures; } else std::printf ("ok    %s\n", #cond); } while (0)

static const double FS = 48000.0;
static double db (double a) { return 20.0 * std::log10 (juce::jmax (a, 1.0e-9)); }

using Sig = std::vector<float>;

static Sig tone (double f, double amp, double seconds)
{
    const int n = (int) (FS * seconds);
    Sig v ((size_t) n);
    for (int i = 0; i < n; ++i) v[(size_t) i] = (float) (amp * std::sin (2.0 * 3.14159265358979 * f * (double) i / FS));
    return v;
}
static void addInto (Sig& dst, const Sig& src, size_t at, double gain)
{
    for (size_t i = 0; i < src.size() && at + i < dst.size(); ++i) dst[at + i] += (float) (gain * src[i]);
}
static void normalisePeak (Sig& s, double peakDb)
{
    float pk = 0; for (float v : s) pk = juce::jmax (pk, std::abs (v));
    const float g = (float) std::pow (10.0, peakDb / 20.0) / pk;
    for (auto& v : s) v *= g;
}
static double rmsDb (const Sig& s, size_t from)
{
    double ms = 0; for (size_t i = from; i < s.size(); ++i) ms += (double) s[i] * s[i];
    return 10.0 * std::log10 (ms / (double) (s.size() - from) + 1.0e-12);
}
static double peakDb (const Sig& s, size_t from, size_t to)
{
    float pk = 0; for (size_t i = from; i < juce::jmin (to, s.size()); ++i) pk = juce::jmax (pk, std::abs (s[i]));
    return db (pk);
}
static double toneLevel (const Sig& x, double f, size_t from, size_t to)
{
    double I = 0, Q = 0;
    for (size_t i = from; i < to; ++i)
    {
        const double ph = 2.0 * 3.14159265358979 * f * (double) i / FS;
        I += x[i] * std::sin (ph);  Q += x[i] * std::cos (ph);
    }
    return 2.0 / (double) (to - from) * std::sqrt (I * I + Q * Q);
}

// ---- synthetic test material (all normalised to peak at -10 dBFS, a typical tracking level) ----
static Sig makeGuitar (double seconds, int seed)
{
    juce::Random rnd (seed);
    Sig out ((size_t) (FS * seconds), 0.0f);
    const double chords[4][3] = { { 82.41, 123.47, 164.81 }, { 110.0, 164.81, 220.0 }, { 146.83, 220.0, 293.66 }, { 98.0, 146.83, 196.0 } };
    double t = 0.1;
    while (t < seconds - 0.6)
    {
        const auto& ch = chords[rnd.nextInt (4)];
        const bool muted = rnd.nextFloat() < 0.3f;
        const double vel = 0.5 + 0.5 * rnd.nextFloat();
        for (int s = 0; s < 3; ++s)
        {
            const double decay = muted ? 0.12 : 0.6;
            Sig n ((size_t) (FS * 0.9));
            for (size_t i = 0; i < n.size(); ++i)
            {
                const double tt = (double) i / FS;
                double v = 0; for (int k = 1; k <= 6; ++k) v += std::sin (2.0 * 3.14159265358979 * ch[s] * k * tt) / k * std::exp (-tt / (decay / std::sqrt ((double) k)));
                n[i] = (float) v;
            }
            addInto (out, n, (size_t) ((t + 0.008 * s) * FS), vel);
        }
        t += 0.3 + 0.4 * rnd.nextFloat();
    }
    normalisePeak (out, -10.0);
    return out;
}
static Sig makeBass (double seconds, int seed)
{
    juce::Random rnd (seed);
    Sig out ((size_t) (FS * seconds), 0.0f);
    const double notes[6] = { 41.2, 49.0, 55.0, 61.74, 73.42, 82.41 };
    double t = 0.1;
    while (t < seconds - 0.6)
    {
        const double f = notes[rnd.nextInt (6)], vel = 0.6 + 0.4 * rnd.nextFloat();
        Sig n ((size_t) (FS * 0.7));
        for (size_t i = 0; i < n.size(); ++i)
        {
            const double tt = (double) i / FS;
            double v = 0; const double amp[4] = { 1.0, 0.5, 0.25, 0.12 };
            for (int k = 1; k <= 4; ++k) v += amp[k - 1] * std::sin (2.0 * 3.14159265358979 * f * k * tt) * std::exp (-tt / (0.5 / k));
            n[i] = (float) v;
        }
        addInto (out, n, (size_t) (t * FS), vel);
        t += 0.25 + 0.25 * rnd.nextFloat();
    }
    normalisePeak (out, -10.0);
    return out;
}
static Sig makeInstrumentBus (double seconds, int seed)
{
    juce::Random rnd (seed);
    Sig out ((size_t) (FS * seconds), 0.0f);
    // pad chords, plucked notes and percussive clicks
    for (double t = 0.0; t < seconds - 2.0; t += 2.0)
        for (double f : { 220.0, 277.18, 329.63 })
        {
            Sig n ((size_t) (FS * 2.5));
            for (size_t i = 0; i < n.size(); ++i)
            {
                const double tt = (double) i / FS, env = juce::jmin (1.0, tt / 0.3) * std::exp (-juce::jmax (0.0, tt - 1.2) / 0.5);
                n[i] = (float) (env * std::sin (2.0 * 3.14159265358979 * f * tt));
            }
            addInto (out, n, (size_t) (t * FS), 0.35);
        }
    for (double t = 0.2; t < seconds - 0.5; t += 0.2 + 0.1 * rnd.nextFloat())
    {
        const double f = 330.0 + 500.0 * rnd.nextFloat(), vel = 0.4 + 0.6 * rnd.nextFloat();
        Sig n ((size_t) (FS * 0.4));
        for (size_t i = 0; i < n.size(); ++i) n[i] = (float) (std::sin (2.0 * 3.14159265358979 * f * (double) i / FS) * std::exp (-(double) i / FS / 0.12));
        addInto (out, n, (size_t) (t * FS), vel);
    }
    for (double t = 0.0; t < seconds - 0.2; t += 0.5)
    {
        Sig n ((size_t) (FS * 0.05));
        for (size_t i = 0; i < n.size(); ++i) n[i] = (rnd.nextFloat() * 2.0f - 1.0f) * (float) std::exp (-(double) i / FS / 0.012);
        addInto (out, n, (size_t) (t * FS), 0.6);
    }
    normalisePeak (out, -10.0);
    return out;
}

// ---- helpers ----
static void setParam (MIDCompProcessor& p, const char* id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}
static float getParam (MIDCompProcessor& p, const char* id) { auto* prm = p.apvts.getParameter (id); return prm->convertFrom0to1 (prm->getValue()); }

struct Run { Sig L, R; std::vector<float> grPerBlock; };
static Run process (MIDCompProcessor& p, const Sig& L, const Sig& R, int block = 64, bool mono = false)
{
    p.prepareToPlay (FS, block);
    Run o; o.L.resize (L.size()); o.R.resize (L.size());
    juce::AudioBuffer<float> b (mono ? 1 : 2, block);
    juce::MidiBuffer m;
    for (size_t pos = 0; pos < L.size(); pos += (size_t) block)
    {
        const int n = (int) juce::jmin ((size_t) block, L.size() - pos);
        b.setSize (mono ? 1 : 2, n, false, false, true);
        for (int i = 0; i < n; ++i) { b.setSample (0, i, L[pos + (size_t) i]); if (! mono) b.setSample (1, i, R[pos + (size_t) i]); }
        p.processBlock (b, m);
        for (int i = 0; i < n; ++i) { o.L[pos + (size_t) i] = b.getSample (0, i); if (! mono) o.R[pos + (size_t) i] = b.getSample (1, i); }
        o.grPerBlock.push_back (p.getGainReductionDb());
    }
    return o;
}
static std::unique_ptr<MIDCompProcessor> make() { auto p = std::make_unique<MIDCompProcessor>(); p->setRateAndBufferSizeDetails (FS, 64); return p; }

// settings: ratio idx, attack, release, input pos, output pos
static void configure (MIDCompProcessor& p, int ratio, float a, float r, float in, float out)
{
    setParam (p, "ratio", (float) ratio); setParam (p, "attack", a); setParam (p, "release", r);
    setParam (p, "input", in); setParam (p, "output", out);
}
struct Measure { double maxGr, levelChange; };
static Measure measurePreset (int ratio, float a, float r, float in, float out, const Sig& sig)
{
    auto p = make();
    configure (*p, ratio, a, r, in, out);
    auto o = process (*p, sig, sig);
    const size_t skip = (size_t) (0.5 * FS);
    return { (double) p->takeGainReductionPeak(), rmsDb (o.L, skip) - rmsDb (sig, skip) };
}

//==============================================================================
int main()
{
    juce::ScopedJuceInitialiser_GUI init;

    const Sig guitar = makeGuitar (8.0, 1), bass = makeBass (8.0, 2), inst = makeInstrumentBus (8.0, 3);

    // ---------------- calibration mode ----------------
    if (std::getenv ("MIDCOMP_CALIBRATE") != nullptr)
    {
        struct Job { const char* name; int idx; const Sig* sig; double targetGr; };
        const Job jobs[] = { { "Default Preset", 0, &inst, 3.0 }, { "Guitar Bus", 1, &guitar, 3.0 }, { "Bass Bus", 2, &bass, 4.0 }, { "Instrument Bus", 3, &inst, 2.5 } };
        for (auto& j : jobs)
        {
            const auto& fp = mc::kFactoryPresets[j.idx];
            double lo = 0, hi = 10;
            for (int it = 0; it < 18; ++it)       // peak GR rises with Input
            {
                const double mid = 0.5 * (lo + hi);
                (measurePreset (fp.ratio, fp.attack, fp.release, (float) mid, 5.0f, *j.sig).maxGr < j.targetGr ? lo : hi) = mid;
            }
            const double in = 0.5 * (lo + hi);
            lo = 0; hi = 10;
            for (int it = 0; it < 18; ++it)       // loudness rises with Output
            {
                const double mid = 0.5 * (lo + hi);
                (measurePreset (fp.ratio, fp.attack, fp.release, (float) in, (float) mid, *j.sig).levelChange < 0.0 ? lo : hi) = mid;
            }
            const double outp = 0.5 * (lo + hi);
            const auto chk = measurePreset (fp.ratio, fp.attack, fp.release, (float) std::round (in * 10) / 10, (float) std::round (outp * 10) / 10, *j.sig);
            std::printf ("CAL  %-16s input %.1f  output %.1f   -> peak GR %.2f dB (target %.1f), loudness change %+.2f dB\n",
                         j.name, std::round (in * 10) / 10, std::round (outp * 10) / 10, chk.maxGr, j.targetGr, chk.levelChange);
        }
        return 0;
    }

    // 1. Power off = pass-through
    {
        auto p = make(); setParam (*p, "power", 0.0f);
        auto sig = tone (440, 0.5, 1.0);
        auto o = process (*p, sig, sig);
        double maxDiff = 0; for (size_t i = (size_t) (0.1 * FS); i < sig.size(); ++i) maxDiff = juce::jmax (maxDiff, (double) std::abs (o.L[i] - sig[i]));
        CHECK (maxDiff < 1.0e-6);
    }

    // 2. below the threshold it leaves the signal alone (unity: Input 0 dB, Output 0 dB)
    {
        auto p = make(); configure (*p, mc::R4, 3.0f, 5.0f, 24.0f / 3.6f, 5.0f);
        auto sig = tone (1000, std::pow (10.0, -45.0 / 20.0), 1.5);
        auto o = process (*p, sig, sig);
        const size_t a = (size_t) (0.5 * FS), b = sig.size();
        CHECK (std::abs (db (toneLevel (o.L, 1000, a, b)) - db (toneLevel (sig, 1000, a, b))) < 0.3);
        CHECK (p->getGainReductionDb() < 0.05f);
    }

    // 3. static compression curve: steady-state gain reduction for each ratio button (1 kHz tone at -12 dBFS, no gain)
    {
        struct Case { int ratio; double expectedGr; };
        for (auto c : { Case { mc::R4, 9.0 }, Case { mc::R8, 7.9 }, Case { mc::R12, 6.6 }, Case { mc::R20, 4.75 }, Case { mc::RAll, 7.55 } })
        {
            auto p = make(); configure (*p, c.ratio, 4.0f, 3.0f, 24.0f / 3.6f, 5.0f);
            const double amp = std::pow (10.0, -12.0 / 20.0);
            auto sig = tone (1000, amp, 2.0);
            auto o = process (*p, sig, sig);
            const size_t a = (size_t) (1.2 * FS), b = sig.size();
            const double red = db (toneLevel (sig, 1000, a, b)) - db (toneLevel (o.L, 1000, a, b));
            std::printf ("      ratio idx %d: measured reduction %.2f dB, expected %.2f dB\n", c.ratio, red, c.expectedGr);
            CHECK (std::abs (red - c.expectedGr) < 1.0);
        }
    }

    // 4. attack: knob 1 (800 us) lets much more of a sudden burst through than knob 7 (20 us)
    {
        auto burst = tone (2000, 0.9, 0.3);
        Sig sig (burst.size() + (size_t) (0.1 * FS), 0.0f);
        addInto (sig, burst, (size_t) (0.05 * FS), 1.0);
        auto peakFirst = [&] (float attack)
        {
            auto p = make(); configure (*p, mc::R4, attack, 4.0f, 8.0f, 5.0f);
            auto o = process (*p, sig, sig);
            const size_t at = (size_t) (0.05 * FS);
            return peakDb (o.L, at, at + (size_t) (0.0004 * FS));
        };
        const double slow = peakFirst (1.0f), fast = peakFirst (7.0f);
        std::printf ("      first 0.4 ms of a loud burst: attack 1 -> %.1f dB, attack 7 -> %.1f dB\n", slow, fast);
        CHECK (slow - fast > 3.0);
    }

    // 5. release: knob 7 (50 ms) recovers far faster than knob 1 (1.1 s)
    {
        auto burst = tone (1000, 0.5, 0.4);
        Sig sig (burst.size() + (size_t) (1.5 * FS), 0.0f);
        addInto (sig, burst, 0, 1.0);
        auto remaining = [&] (float release)       // gain reduction left 300 ms after the burst, as a fraction of the peak
        {
            auto p = make(); configure (*p, mc::R4, 4.0f, release, 8.0f, 5.0f);
            auto o = process (*p, sig, sig, 64);
            const size_t endBlock = burst.size() / 64, probe = endBlock + (size_t) (0.3 * FS) / 64;
            return (double) o.grPerBlock[probe] / (double) o.grPerBlock[endBlock - 2];
        };
        const double fastRel = remaining (7.0f), slowRel = remaining (1.0f);
        std::printf ("      GR left after 300 ms: release 7 -> %.0f%%, release 1 -> %.0f%%\n", fastRel * 100, slowRel * 100);
        CHECK (fastRel < 0.1 && slowRel > 0.6);
    }

    // 6. program-dependent release: after a long loud passage it lets go more slowly than after a short one
    {
        auto remainingAfter = [&] (double burstSeconds)
        {
            auto burst = tone (1000, 0.5, burstSeconds);
            Sig sig (burst.size() + (size_t) (1.0 * FS), 0.0f);
            addInto (sig, burst, 0, 1.0);
            auto p = make(); configure (*p, mc::R4, 4.0f, 4.0f, 8.0f, 5.0f);
            auto o = process (*p, sig, sig, 64);
            const size_t endBlock = burst.size() / 64, probe = endBlock + (size_t) (0.15 * FS) / 64;
            return (double) o.grPerBlock[probe] / (double) o.grPerBlock[endBlock - 2];
        };
        const double shortB = remainingAfter (0.05), longB = remainingAfter (1.5);
        std::printf ("      GR left 150 ms after a 50 ms burst: %.0f%%, after a 1.5 s passage: %.0f%%\n", shortB * 100, longB * 100);
        CHECK (longB > shortB + 0.1);
    }

    // 7. 'All buttons in' is dirtier: more harmonic distortion than 20:1 at the same level, and the attack lags
    {
        auto thd = [&] (int ratio)
        {
            auto p = make(); configure (*p, ratio, 4.0f, 4.0f, 24.0f / 3.6f, 5.0f);
            auto sig = tone (1000, std::pow (10.0, -8.0 / 20.0), 2.0);
            auto o = process (*p, sig, sig);
            const size_t a = (size_t) (1.2 * FS), b = sig.size();
            const double f1 = toneLevel (o.L, 1000, a, b);
            return db (std::sqrt (std::pow (toneLevel (o.L, 2000, a, b), 2) + std::pow (toneLevel (o.L, 3000, a, b), 2))) - db (f1);
        };
        const double t20 = thd (mc::R20), tAll = thd (mc::RAll);
        std::printf ("      harmonics rel. fundamental: 20:1 %.1f dB, All %.1f dB\n", t20, tAll);
        CHECK (tAll > t20 + 3.0);
    }

    // 8. stereo link: loud left channel pulls the quiet right channel down by the same amount
    {
        auto L = tone (1000, 0.5, 1.5), R = tone (1000, 0.05, 1.5);
        auto p = make(); configure (*p, mc::R4, 4.0f, 4.0f, 8.0f, 5.0f);
        auto o = process (*p, L, R);
        const size_t a = (size_t) (0.8 * FS), b = L.size();
        const double redL = db (toneLevel (L, 1000, a, b)) - db (toneLevel (o.L, 1000, a, b));
        const double redR = db (toneLevel (R, 1000, a, b)) - db (toneLevel (o.R, 1000, a, b));
        CHECK (redL > 3.0 && std::abs (redL - redR) < 0.7);
    }

    // 9. Output does not change how much it compresses; Input does
    {
        auto run1 = [&] (float in, float out)
        {
            auto p = make(); configure (*p, mc::R4, 4.0f, 4.0f, in, out);
            process (*p, inst, inst);
            return (double) p->takeGainReductionPeak();
        };
        const double a = run1 (5.0f, 2.0f), b = run1 (5.0f, 8.0f), c = run1 (8.0f, 5.0f);
        CHECK (std::abs (a - b) < 0.1 && c > a + 3.0);
    }

    // 10. meters: GR and output level are reported
    {
        auto p = make(); configure (*p, mc::R4, 4.0f, 4.0f, 8.0f, 5.0f);
        auto sig = tone (1000, 0.5, 1.0);
        process (*p, sig, sig);
        CHECK (p->getGainReductionDb() > 3.0f);
        CHECK (p->getOutputRmsDb() > -40.0f && p->getOutputRmsDb() < 0.0f);
    }

    // 11. robustness: silence, extreme settings, mono
    {
        Sig z ((size_t) FS, 0.0f);
        auto p = make();
        auto o = process (*p, z, z);
        bool ok = true; for (float v : o.L) if (! std::isfinite (v) || std::abs (v) > 1.0e-6f) ok = false;
        CHECK (ok);

        auto q = make(); configure (*q, mc::RAll, 7.0f, 1.0f, 10.0f, 10.0f);
        auto o2 = process (*q, guitar, guitar);
        bool fin = true; float pk = 0; for (float v : o2.L) { if (! std::isfinite (v)) fin = false; pk = juce::jmax (pk, std::abs (v)); }
        CHECK (fin && pk < 8.0f);

        MIDCompProcessor m;
        juce::AudioProcessor::BusesLayout lay; lay.inputBuses.add (juce::AudioChannelSet::mono()); lay.outputBuses.add (juce::AudioChannelSet::mono());
        CHECK (m.setBusesLayout (lay));
        m.setRateAndBufferSizeDetails (FS, 64);
        configure (m, mc::R4, 4.0f, 4.0f, 8.0f, 5.0f);
        auto sig = tone (1000, 0.5, 1.0);
        auto o3 = process (m, sig, sig, 64, true);
        CHECK (m.getGainReductionDb() > 3.0f && std::isfinite (o3.L.back()));
    }

    // 12. factory presets: names, settings, and that each does its job on matching material
    {
        auto p = make();
        const auto names = p->getPresetNames();
        CHECK (names[0] == "Default Preset" && names[1] == "Guitar Bus" && names[2] == "Bass Bus" && names[3] == "Instrument Bus");

        p->loadPresetByIndex (1);
        CHECK (p->getPresetName() == "Guitar Bus" && (int) getParam (*p, "ratio") == mc::R4 && std::abs (getParam (*p, "attack") - 3.5f) < 0.01f && std::abs (getParam (*p, "release") - 6.0f) < 0.01f);
        p->loadPresetByIndex (2);
        CHECK (p->getPresetName() == "Bass Bus" && std::abs (getParam (*p, "attack") - 3.5f) < 0.01f && std::abs (getParam (*p, "release") - 4.5f) < 0.01f);
        p->loadPresetByIndex (3);
        CHECK (p->getPresetName() == "Instrument Bus" && std::abs (getParam (*p, "attack") - 2.0f) < 0.01f && std::abs (getParam (*p, "release") - 4.0f) < 0.01f);
        p->stepPreset (1);
        CHECK (p->getPresetName() == "Default Preset" || p->getPresetNames().size() > 4);

        struct Job { int idx; const Sig* sig; double target; };
        for (auto j : { Job { 1, &guitar, 3.0 }, Job { 2, &bass, 4.0 }, Job { 3, &inst, 2.5 } })
        {
            const auto& fp = mc::kFactoryPresets[j.idx];
            auto m = measurePreset (fp.ratio, fp.attack, fp.release, fp.input, fp.output, *j.sig);
            std::printf ("      %-15s peak GR %.2f dB (target %.1f), loudness change %+.2f dB\n", fp.name, m.maxGr, j.target, m.levelChange);
            CHECK (std::abs (m.maxGr - j.target) < 1.0);
            CHECK (std::abs (m.levelChange) < 1.0);
        }
    }

    // 13. A/B compare
    {
        auto p = make();
        setParam (*p, "input", 2.0f);
        p->toggleSetup();
        CHECK (p->isSetupB() && std::abs (getParam (*p, "input") - mc::kFactoryPresets[0].input) < 0.01f);      // B starts as the default
        setParam (*p, "input", 8.0f);
        p->toggleSetup();
        CHECK (! p->isSetupB() && std::abs (getParam (*p, "input") - 2.0f) < 0.01f);
        p->copyToOtherSetup();
        p->toggleSetup();
        CHECK (p->isSetupB() && std::abs (getParam (*p, "input") - 2.0f) < 0.01f);
    }

    // 14. preset files, undo/redo, host state
    {
        auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mc76_test");
        tmp.deleteRecursively(); tmp.createDirectory();

        auto p = make();
        configure (*p, mc::R12, 5.5f, 2.5f, 6.0f, 4.0f);
        CHECK (p->savePresetFile (tmp.getChildFile ("My Comp")).wasOk() && p->getPresetName() == "My Comp");
        auto q = make();
        CHECK (q->loadPresetFile (tmp.getChildFile ("My Comp.mc76preset")).wasOk());
        CHECK ((int) getParam (*q, "ratio") == mc::R12 && std::abs (getParam (*q, "attack") - 5.5f) < 0.02f && std::abs (getParam (*q, "output") - 4.0f) < 0.02f);
        tmp.getChildFile ("bad.mc76preset").replaceWithText ("nope");
        CHECK (q->loadPresetFile (tmp.getChildFile ("bad.mc76preset")).failed());
        tmp.deleteRecursively();

        auto u = make();
        juce::ParameterAttachment att (*u->apvts.getParameter ("input"), [] (float) {}, &u->undoManager);
        att.beginGesture(); att.setValueAsPartOfGesture (8.0f); att.endGesture();
        for (int i = 0; i < 8; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);   // JUCE flushes params to the tree on a timer
        CHECK (std::abs (getParam (*u, "input") - 8.0f) < 0.02f && u->getUndo().canUndo());
        u->getUndo().undo();
        for (int i = 0; i < 4; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK (std::abs (getParam (*u, "input") - mc::kFactoryPresets[0].input) < 0.02f);
        u->getUndo().redo();
        for (int i = 0; i < 4; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK (std::abs (getParam (*u, "input") - 8.0f) < 0.02f);

        auto s1 = make();
        configure (*s1, mc::R8, 2.2f, 6.1f, 7.7f, 3.3f);
        s1->toggleSetup();
        configure (*s1, mc::RAll, 6.0f, 1.5f, 1.0f, 9.0f);
        juce::MemoryBlock st; s1->getStateInformation (st);
        auto s2 = make();
        s2->setStateInformation (st.getData(), (int) st.getSize());
        CHECK (s2->isSetupB() && (int) getParam (*s2, "ratio") == mc::RAll && std::abs (getParam (*s2, "release") - 1.5f) < 0.02f);
        s2->toggleSetup();
        CHECK ((int) getParam (*s2, "ratio") == mc::R8 && std::abs (getParam (*s2, "input") - 7.7f) < 0.02f);
    }

    // 14b. every crayon rectangle outline must be a single closed sub-path (Direct2D fills multi-edge paths as nothing)
    {
        auto subPaths = [] (const juce::Path& path)
        {
            int count = 0;
            for (juce::Path::Iterator it (path); it.next();)
                if (it.elementType == juce::Path::Iterator::startNewSubPath) ++count;
            return count;
        };
        const auto r = crayon::wobblyRect ({ 10.0f, 10.0f, 200.0f, 120.0f }, 5, 2.0f);
        CHECK (subPaths (r) == 1);
        CHECK (subPaths (crayon::wobblyEllipse ({ 0.0f, 0.0f, 50.0f, 50.0f }, 3)) == 1);
        juce::Image img (juce::Image::ARGB, 240, 160, true);
        { juce::Graphics g (img); g.setColour (juce::Colours::red); g.fillPath (r); }
        CHECK (img.getPixelAt (110, 70).getRed() > 200);           // the middle of the shape really is filled
    }

    // 15. editor constructs (+ optional snapshot of the faceplate with the needle in motion)
    {
        auto p = make();
        p->loadPresetByIndex (1);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
        CHECK (ed != nullptr && ed->getWidth() == 1040);
        if (auto* path = std::getenv ("MIDCOMP_SNAPSHOT"))
        {
            setParam (*p, "input", 6.5f);
            process (*p, guitar, guitar, 512);
            for (int i = 0; i < 12; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds());
            juce::File out (path); out.deleteFile();
            juce::PNGImageFormat png; juce::FileOutputStream os (out); png.writeImageToStream (img, os);
        }
    }

    std::printf ("\n%s (%d failures)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
    return failures;
}
