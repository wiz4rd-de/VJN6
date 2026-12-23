// Engine constants (SPEC §7). Every (D) decided and (M) measured constant is one named value here,
// tagged with its provenance, so that a hardware measurement can replace it without touching logic
// (SPEC preface, §15.4). (SN) service-literature and (CA) circuit-analysis values are listed too, tagged,
// for completeness; they are never retuned. Retuned values are recorded in DECISIONS.md.
#pragma once

#include <cmath>

namespace vjn6::k {

// ---------------------------------------------------------------- R-E1 rates and control
constexpr int kControlStep60 = 32;          // spec: control step in host samples (glossary)
constexpr double kDecimatorStopDb = 100.0;  // spec: half-band stop-band attenuation (minimum)
constexpr double kCornerClampRatio = 0.45;  // spec: filter corners clamped to 0.45 x their rate

// ---------------------------------------------------------------- R-E2 levels (1.0 = 6 V peak)
constexpr double kSawPeak = 1.0;           // (SN) 12 Vp-p
constexpr double kPulsePeak = 1.0;         // (SN) 12 Vp-p
constexpr double kSubMax = 1.0;            // (D) sub maximum level, equals the saw
constexpr double kNoiseRms = 0.11;         // (SN, D) white noise RMS at NOISE = 10 (4 Vp-p, crest factor 3)
constexpr double kSelfOscPeak60 = 0.33;    // (SN) 4 Vp-p
constexpr double kOutputRefDbfs = -24.0;   // (D) single-voice output reference

// ---------------------------------------------------------------- R-E3 DCO
constexpr double kDutyCentre = 0.50;       // (SN) 50 % at CV 0
constexpr double kDutySpan = 0.45;         // (SN) 95 % at max CV
// (SN, Juno-6 p. 11) the PWM switch gets the LFO biased to 0..+7.5 V (R52-R54), the range of MANUAL (7.5 V),
// so the triangle -1..+1 becomes 0..1 and the duty never goes below 50 %.
constexpr double pwmLfoCv(double lfo) { return 0.5 * (lfo + 1.0); }
constexpr double kPitchMinHz60 = 8.0;      // spec: pitch clamp, lower end
// Band-limiting kernel (latitude, §14): Kaiser-windowed sinc in host samples.
constexpr double kBlepHalfHost = 8.0;     // half-length in host samples
constexpr double kBlepCutoffHost = 0.47;  // -6 dB point relative to the host rate
constexpr double kBlepBeta = 6.0;
constexpr double kDcBlockHz = 0.35;        // (CA Juno-106: 10 uF into 44.9 kOhm; D: used here)
constexpr double kTuneCentsPerStep = 50.0 / 64.0;  // (SN) +-50 cents

// ---------------------------------------------------------------- R-E4 HPF (CA, single schematic reading)
constexpr double kHpf60Pos1Hz = 122.0;     // (CA)
constexpr double kHpf60Pos2Hz = 269.0;     // (CA)
constexpr double kHpf60Pos3Hz = 571.0;     // (CA)
constexpr double kShelfPole1Hz = 59.4;     // (CA) bass boost: the Juno-106's position 0 low shelf
constexpr double kShelfPole2Hz = 72.3;     // (CA)
constexpr double kShelfZero1Hz = 72.0;     // (CA)
constexpr double kShelfZero2Hz = 170.0;    // (CA)
constexpr double kShelfHfGainDb = 1.4;     // (CA) +1.4 dB at HF (+10.5 dB at DC follows)

// ---------------------------------------------------------------- R-E5 VCF
constexpr double kVsat = 1.06;             // (CA) stage saturation voltage in units
constexpr double kVfb = 0.59;              // (CA) feedback OTA saturation in units
constexpr double kKmax60 = 4.35;           // (D) resonance law maximum
constexpr double kResExponent = 1.5;       // (D) k = k_max * r^1.5
constexpr double kQComp = 0.23;            // (D) g_in = 1 + 0.23 k, fitted to KR-106 data
// c_cal: derived, measured on this solver (DECISIONS.md "c_cal"). Index [oversample == 4].
constexpr double kCcal60[2] = {1.0917, 1.0917};   // (derived, measured) 2x / 4x
constexpr double kCutoffBase60Hz = 28.1;   // (SN/CA) 60 cutoff at FREQ 0, note 60
constexpr double kCutoffSpan60Oct = 10.5;  // (SN/CA) 60 FREQ slider span
constexpr double kEnvDepth60Oct = 10.0;    // (SN)
constexpr double kLfoDepth60Oct = 6.0;     // (SN)
constexpr double kBendVcf60Oct = 4.0;      // (SN)
constexpr double kVcfMinHz = 5.0;          // spec: c_cal*fc lower clamp

// ---------------------------------------------------------------- R-E6 VCA
constexpr double kGateRampS = 0.0015;      // (D) GATE ramp time

// ---------------------------------------------------------------- R-E7 envelope
constexpr double kAttackMin60 = 0.001;     // (SN)
constexpr double kAttackMax60 = 3.0;       // (SN)
constexpr double kDecRelMin60 = 0.002;     // (SN)
constexpr double kDecRelMax60 = 12.0;      // (SN)
constexpr double kEnvLawExponent = 2.0;    // (D) slider -> time square law
constexpr double kAttackTarget60 = 1.5;    // (D) IR3R01 attack charges toward 1.5, ends at 1.0
constexpr double kEnvTimeConstants = 5.0;  // (D) a slider time is five time constants (decay/release)
constexpr double kFreeLevel = 0.001;       // spec: voice free below this level in release

// ---------------------------------------------------------------- R-E8 LFO
constexpr double kLfoMin60Hz = 0.3;        // (SN)
constexpr double kLfoRatio60 = 66.7;       // (SN) 0.3 .. 20 Hz
constexpr double kLfoDelayMax60S = 2.0;    // (SN)
constexpr double kLfoDelayRampS = 0.2;     // (D) delay fade-in ramp
constexpr double kLfoDcoCents60 = 300.0;   // (SN)
// (D) DCO LFO slider law: cents = 300 * x^1.5, x = 0..1 (DECISIONS.md "DCO LFO slider curve"). The Juno-60's own law
// is a dead zone up to about slider 1, then a straight line; this follows it without the dead zone.
inline double dcoLfoCents(double x) { return kLfoDcoCents60 * x * std::sqrt(x); }

// ---------------------------------------------------------------- R-E9 chorus
constexpr double kChorusCentreMs = 3.3;    // (M) I and II
constexpr double kChorusSwingMs = 1.9;     // (M)
constexpr double kChorusRateIHz = 0.513;   // (M)
constexpr double kChorusRateIIHz = 0.863;  // (M)
constexpr double kChorusCentreI2Ms = 3.4;  // (M) I+II
constexpr double kChorusSwingI2Ms = 0.2;   // (M)
constexpr double kChorusRateI2Hz = 9.5;    // (M)
constexpr int kBbdStages = 256;            // (CA) MN3009
constexpr double kBbdGainDb = 2.3;         // (M)
constexpr double kInPoleHz = 7410.0;       // (M) input filter real pole
constexpr double kInBq1Hz = 9690.0;        // (M)
constexpr double kInBq1Q = 0.55;           // (M)
constexpr double kInBq2Hz = 10340.0;       // (M)
constexpr double kInBq2Q = 1.24;           // (M)
constexpr double kOutPoleHz = 28100.0;     // (M) output filter real pole
constexpr double kOutBq1Hz = 8870.0;       // (M)
constexpr double kOutBq1Q = 0.54;          // (M)
constexpr double kOutBq2Hz = 10380.0;      // (M)
constexpr double kOutBq2Q = 1.24;          // (M)
constexpr double kWetHpHz = 20.0;          // (D) wet-path high-pass
constexpr double kWetGain = 1.12;          // (M) G, output-referred wet/dry 1.46 / BBD gain
constexpr double kChorusNoiseOrigDbfs = -57.0;  // (M)
constexpr double kChorusNoiseHalfDbfs = -63.0;  // (D) HALF setting
constexpr double kNoiseShelfHz = 2000.0;   // (D)
constexpr double kNoiseShelfDb = 12.0;     // (D)

// ---------------------------------------------------------------- R-E10 output
constexpr double kOutputGain = 0.063;      // (D) -24 dB, the single-voice reference

// ---------------------------------------------------------------- R-E11 voices
constexpr int kVoices = 6;                 // spec
constexpr int kNoteLow = 24;               // (SN Juno-106; D here)
constexpr int kNoteHigh = 108;             // (SN Juno-106; D here)
constexpr double kPortaMaxS = 3.0;         // (D) portamento 3 s x (t/127)^2
constexpr double kPortaExponent = 2.0;     // (D)
constexpr double kBendDco60Cents = 700.0;  // (SN)
constexpr double kArpMinHz = 1.5;          // (SN)
constexpr double kArpRatio = 33.3;         // (SN) 1.5 .. 50 steps/s
constexpr double kArpGate = 0.5;           // (D) arpeggio gate length
constexpr int kArpClocksPerStep = 6;       // spec: every 6th F8
constexpr double kClockTimeoutS = 0.5;     // spec: MIDI clock running window

// ---------------------------------------------------------------- R-E12 variation
constexpr double kVarSawAmp = 0.04;        // (SN) 12 +- 1 Vp-p
constexpr double kVarDuty = 0.015;         // (SN) 47-52 %
constexpr double kVarCutoffCents = 15.0;   // (SN + D) trim tolerance plus drift
constexpr double kVarVcaDb = 0.5;          // (D)
constexpr double kVarEnvTime = 0.05;       // (D)
constexpr unsigned kSeedVariation = 0x564A4E36u;  // spec
constexpr unsigned kSeedDcoNoise = 0x4E4F4953u;   // spec
constexpr unsigned kSeedChorusL = 0x43484C31u;    // spec
constexpr unsigned kSeedChorusR = 0x43484C32u;    // spec

// ---------------------------------------------------------------- R-E13
constexpr double kDenormOffset = 1e-20;    // spec

}  // namespace vjn6::k
