MIDComp76 - crayon-drawn 1176-style peak limiter / compressor VST3 (JUCE 8)
==========================================================================

THE FACEPLATE (left to right)
- INPUT (0-10): drives the signal into the compressor's FIXED threshold - more input = more compression.
- RATIO buttons 20 / 12 / 8 / 4, plus ALL ("all buttons in": Shift-click any ratio button, or click ALL).
- VU meter, with METER buttons GR / +8 / +4 / OFF (gain reduction, or output level with 0 VU at +8 / +4).
- ATTACK and RELEASE (1-7): 7 = FASTEST (clockwise), like the hardware. Attack 20 us - 800 us, release 50 ms - 1.1 s.
- OUTPUT (0-10): level after compression; doesn't change the amount of compression.
- POWER (bottom left) = bypass. Toolbar + preset bar: undo/redo, previous/next preset, A->B, Setup A/B, Save, menu.
  Double-click a knob to reset it. Hover for tooltips. Shift while dragging = fine.

PRESETS - "best settings", and where they come from
Ratio / Attack / Release are the overlap between published 1176 guidance (Making a Scene "How to use an 1176",
Nail The Mix's 1176 article, Black Octopus Sound, Sweetwater/UA tips):
  Guitar Bus      4:1   attack 3.5 (~170 us)   release 6   (~84 ms)    target ~3 dB gain reduction on the loud hits
  Bass Bus        4:1   attack 3.5             release 4.5 (~170 ms)   target ~4 dB
  Instrument Bus  4:1   attack 2   (~430 us)   release 4   (~235 ms)   target ~2.5 dB (gentle glue for keys / synths / percussion)
  Default Preset  4:1   attack 3, release 5 - the usual "start here" setting - target ~3 dB
The 1176's slowest attack is only 800 us, so "slow attack" means low attack numbers (1-3); a bus preset leaves the
transient through while the release rides the body of the notes.
INPUT and OUTPUT can't be universal - they depend on how hot your track is. They were calibrated on synthetic
guitar / bass / instrument material peaking around -10 dBFS (a normal tracking level): Input gives the target
gain reduction above and Output keeps the loudness within ~0.3 dB of bypass. On your material: load the preset,
then turn INPUT until the GR meter shows about the target dB on the loudest parts, and trim OUTPUT to taste.
(The preset leaves the METER selector alone.)  Your own presets are .mc76preset files (Documents\MIDComp76\Presets).

HOW IT'S MODELLED (published 1176 behaviour)
- Fixed threshold (internal), soft knee (6 dB). Threshold rises with the ratio button (4:1 lowest, 20:1 highest,
  7 dB apart, as quoted by Sound On Sound), so Input does the work.
- Peak detector, stereo-linked (the louder channel drives both).
- Attack 20-800 us, release 50 ms-1.1 s. Program-dependent release: fast after transients, up to 2.5x slower after
  sustained heavy reduction (as the UA documentation describes).
- ALL buttons in: ratio 18:1 (between 12 and 20), compresses earlier, attack lags (x3 slower) and the output stage
  is grittier. Harder Output = more distortion, as on the hardware.
- Colour: a bias-shaped soft saturation on the input amp and on the output stage (adds even + odd harmonics).
- Verified in tests (static curve within 0.1 dB of the maths for all five ratio buttons).

CHOICES THE SPECS DON'T FIX (constants at the top of Source/PluginProcessor.h): the exact dBFS the threshold sits at,
the knee width, the "All" settings, the slow-release factor, the amount of colour, and the 0-10 dial calibration.
Input/Output dials are 0-10 with these ranges: Input -24..+12 dB, Output -24..+24 dB.
NOTE: the supplied PDF is a scanned manual (only its revision log is machine-readable), so the faceplate layout
follows the classic 1176 arrangement described in reviews; send a screenshot of the panel from the PDF if you
want the controls moved to match it exactly.

INSTALL (no coding) - same as MIDDrum / MIDEsser
1. Create a NEW repository on GitHub called MIDComp76 and upload everything inside this folder (including the
   hidden .github folder - if Actions asks you to "set up a workflow yourself", paste in the contents of
   .github/workflows/build-windows.yml).
2. Actions tab > "Build MIDComp76 (Windows VST3)" > wait ~10 min > download "MIDComp76-VST3-Windows".
3. Copy the MIDComp76.vst3 FOLDER into C:\Program Files\Common Files\VST3, then Re-scan in REAPER.

TESTED (Linux, headless; Tests/EngineTest.cpp, 44 checks)
Static curve for every ratio button, below-threshold transparency, attack 1 vs 7, release 1 vs 7, program-dependent
release, All-buttons distortion, stereo link, Input vs Output behaviour, meters, silence/extreme settings/mono, the
three bus presets on matching material, A/B, undo/redo, preset files, host state, editor. The Windows build itself has
not been compiled by the author, and it hasn't been compared by ear against a real 1176 - tell me what's different.
