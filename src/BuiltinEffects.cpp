// D:\workspace\Fanan_web_hub\src\BuiltinEffects.cpp

#include "BuiltinEffects.h"
#include "BuiltinPlugins.h"
#include "GrexFx.h"
#include "SpaceLifter5.h"

#include <cmath>
#include <complex>

namespace
{
    Plugin::Descriptor descriptorFor (const char* id, const char* name, const juce::StringArray& features)
    {
        Plugin::Descriptor descriptor;
        descriptor.id = id;
        descriptor.name = name;
        descriptor.vendor = "Sonify";
        descriptor.version = "1.0";
        descriptor.features = features;
        return descriptor;
    }

    float percent (double value) noexcept   { return static_cast<float> (value / 100.0); }

    /** A knob in Hz as the Grex effects take it: 0..1 on 20 * 1000^x (20 Hz to 20 kHz). */
    float hzToNorm (double hz) noexcept     { return static_cast<float> (std::log (juce::jmax (20.0, hz) / 20.0) / std::log (1000.0)); }

    //==============================================================================
    // Sonify Chorus: Grex's BBD chorus, voiced like a Juno's.
    namespace ChorusParam   { enum : uint32_t { rate = 1, depth, mix, output }; }

    class ChorusPlugin final : public BuiltinPlugin
    {
    public:
        ChorusPlugin()
            : BuiltinPlugin (descriptorFor (Builtins::chorusId, "Sonify Chorus", { "audio-effect", "chorus", "stereo" }),
                             {
                                 { ChorusParam::rate,   "Rate",   0.15,  3.0,  0.6, "Hz", 2 },
                                 { ChorusParam::depth,  "Depth",  0.0, 100.0, 50.0, "%",  0 },
                                 { ChorusParam::mix,    "Mix",    0.0, 100.0, 60.0, "%",  0 },
                                 { ChorusParam::output, "Output", -12.0, 12.0,  0.0, "dB", 1 }
                             })
        {
        }

        const char* getPanelName() const noexcept override   { return "chorus"; }

    private:
        void prepareAudio (double rate, int) override   { chorus.prepare (rate); }
        void update() noexcept override
        {
            rate01 = static_cast<float> ((valueOf (ChorusParam::rate) - 0.15) / (3.0 - 0.15));
            depth01 = percent (valueOf (ChorusParam::depth));
            mix01 = percent (valueOf (ChorusParam::mix));
            output = static_cast<float> (juce::Decibels::decibelsToGain (valueOf (ChorusParam::output)));
        }

        void processAudio (float* left, float* right, int numSamples) noexcept override
        {
            chorus.process (left, right, numSamples, rate01, depth01, mix01, getSampleRate());
            applyGain (left, right, numSamples, output);
        }

        static void applyGain (float* left, float* right, int n, float gain) noexcept
        {
            if (std::abs (gain - 1.0f) < 1.0e-6f)
                return;

            juce::FloatVectorOperations::multiply (left, gain, n);
            juce::FloatVectorOperations::multiply (right, gain, n);
        }

        GrexFx::ChorusFx chorus;
        float rate01 = 0.0f, depth01 = 0.5f, mix01 = 0.6f, output = 1.0f;
    };

    //==============================================================================
    // Sonify Phaser: four all-pass stages swept by an LFO, with feedback.
    namespace PhaserParam   { enum : uint32_t { rate = 1, depth, feedback, mix }; }

    class PhaserPlugin final : public BuiltinPlugin
    {
    public:
        PhaserPlugin()
            : BuiltinPlugin (descriptorFor (Builtins::phaserId, "Sonify Phaser", { "audio-effect", "phaser", "stereo" }),
                             {
                                 { PhaserParam::rate,     "Rate",     0.05, 4.0,  0.5, "Hz", 2 },
                                 { PhaserParam::depth,    "Depth",    0.0, 100.0, 80.0, "%", 0 },
                                 { PhaserParam::feedback, "Feedback", 0.0,  90.0, 50.0, "%", 0 },
                                 { PhaserParam::mix,      "Mix",      0.0, 100.0, 50.0, "%", 0 }
                             })
        {
        }

        const char* getPanelName() const noexcept override   { return "phaser"; }

    private:
        void prepareAudio (double rate, int) override   { phaser.prepare (rate); }
        void update() noexcept override
        {
            rate01 = static_cast<float> ((valueOf (PhaserParam::rate) - 0.05) / (4.0 - 0.05));
            depth01 = percent (valueOf (PhaserParam::depth));
            feedback01 = percent (valueOf (PhaserParam::feedback));
            mix01 = percent (valueOf (PhaserParam::mix));
        }

        void processAudio (float* left, float* right, int numSamples) noexcept override
        {
            phaser.process (left, right, numSamples, rate01, depth01, feedback01, mix01, getSampleRate());
        }

        GrexFx::PhaserFx phaser;
        float rate01 = 0.1f, depth01 = 0.8f, feedback01 = 0.5f, mix01 = 0.5f;
    };

    //==============================================================================
    // Sonify Auto-Wah: a resonant band-pass that the playing (and an LFO) sweeps.
    namespace WahParam   { enum : uint32_t { sensitivity = 1, frequency, resonance, rate, lfoDepth, mix }; }

    /** The wah: the playing's level (and the LFO) rocks a narrow, ringing band-pass from Frequency up
        about two and a half octaves, as a foot rocks a wah pedal. What makes it a wah and not a filter:
        - the sweep is musical: it follows the level in dB (Sensitivity sets where it starts to open:
          -30 dB at 50 %, -50 dB at 100 %; 30 dB more opens it all the way), and the band moves by
          octaves, not by Hz;
        - the band is narrow (a Q of 2 to 16) and rings well above the rest of the sound (+10 to
          +20 dB): the "quack", with a little of the sound below it kept for body. A soft clip
          keeps that peak in hand;
        - the sweep has its own glide, so the follower's ripple doesn't buzz in it. */
    class EnvelopeWah
    {
    public:
        void prepare (double rate) noexcept   { sampleRate = rate; reset(); }

        void reset() noexcept
        {
            for (auto& s : state) s = {};
            env = control = 0.0f;
            phase = 0.0;
        }

        /** sensitivity, lfoDepth, resonance and mix 0..1; rateHz the LFO; baseHz the sweep's bottom. */
        void process (float* left, float* right, int n, float sensitivity, float rateHz, float lfoDepth,
                      float baseHz, float resonance, float mix) noexcept
        {
            const auto sr = static_cast<float> (sampleRate);
            const float attack = std::exp (-1.0f / (0.004f * sr));
            const float release = std::exp (-1.0f / (0.090f * sr));
            const float glide = std::exp (-1.0f / (0.010f * sr));
            const float opensAt = -10.0f - 40.0f * sensitivity;     // dB where the sweep starts
            const float q = 2.0f + std::pow (juce::jlimit (0.0f, 1.0f, resonance), 1.3f) * 14.0f;
            const float k = 1.0f / q;
            const float peak = (1.0f + 0.6f * q) * k;       // the band-pass's tap peaks at 1/k
            const float top = juce::jmin (0.45f * sr, 12000.0f);
            const float dryAmount = std::cos (mix * juce::MathConstants<float>::halfPi);
            const float wetAmount = std::sin (mix * juce::MathConstants<float>::halfPi);
            const double step = rateHz / sampleRate;

            for (int i = 0; i < n; ++i)
            {
                const float level = std::abs (0.5f * (left[i] + right[i]));
                env = level + (level > env ? attack : release) * (env - level);

                const float byLevel = sensitivity > 0.0f
                                    ? juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (env, -120.0f) - opensAt) / 30.0f) : 0.0f;
                const float byLfo = lfoDepth * 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * static_cast<float> (phase)));
                phase += step;
                if (phase >= 1.0) phase -= 1.0;

                const float target = 1.0f - (1.0f - byLevel) * (1.0f - byLfo);       // either one opens it
                control = target + glide * (control - target);

                const float fc = juce::jlimit (40.0f, top, baseHz * std::exp2 (octaves * control));
                const float g = std::tan (juce::MathConstants<float>::pi * fc / sr);
                const float a1 = 1.0f / (1.0f + g * (g + k));

                left[i] = left[i] * dryAmount + soften (wah (state[0], left[i], g, k, a1, peak)) * wetAmount;
                right[i] = right[i] * dryAmount + soften (wah (state[1], right[i], g, k, a1, peak)) * wetAmount;
            }
        }

    private:
        struct Svf { float s1 = 0.0f, s2 = 0.0f; };

        /** The band (lifted by peak) and a little of what's under it (the body a pedal keeps). */
        static float wah (Svf& s, float x, float g, float k, float a1, float peak) noexcept
        {
            const float hp = (x - (g + k) * s.s1 - s.s2) * a1;
            const float bp = g * hp + s.s1;
            s.s1 = g * hp + bp;
            const float lp = g * bp + s.s2;
            s.s2 = g * bp + lp;
            return bp * peak + lp * 0.18f;
        }

        /** A tanh, near enough (and cheap): unity for small signals, rounding the quack's loudest peaks. */
        static float soften (float x) noexcept
        {
            x = juce::jlimit (-4.5f, 4.5f, x / 1.5f);
            return 1.5f * x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
        }

        static constexpr float octaves = 2.6f;
        double sampleRate = 48000.0, phase = 0.0;
        Svf state[2];
        float env = 0.0f, control = 0.0f;
    };

    class AutoWahPlugin final : public BuiltinPlugin
    {
    public:
        AutoWahPlugin()
            : BuiltinPlugin (descriptorFor (Builtins::autoWahId, "Sonify Auto-Wah", { "audio-effect", "filter", "stereo" }),
                             {
                                 { WahParam::sensitivity, "Sensitivity", 0.0,  100.0,  50.0, "%",  0 },
                                 { WahParam::frequency,   "Frequency",  80.0, 1500.0, 400.0, "Hz", 0 },
                                 { WahParam::resonance,   "Resonance",   0.0,  100.0,  60.0, "%",  0 },
                                 { WahParam::rate,        "LFO Rate",    0.05,   8.0,   1.0, "Hz", 2 },
                                 { WahParam::lfoDepth,    "LFO Depth",   0.0,  100.0,   0.0, "%",  0 },
                                 { WahParam::mix,         "Mix",         0.0,  100.0, 100.0, "%",  0 }
                             })
        {
        }

        const char* getPanelName() const noexcept override   { return "autowah"; }

    private:
        void prepareAudio (double rate, int) override   { wah.prepare (rate); }
        void update() noexcept override {}

        void processAudio (float* left, float* right, int numSamples) noexcept override
        {
            wah.process (left, right, numSamples, percent (valueOf (WahParam::sensitivity)), static_cast<float> (valueOf (WahParam::rate)),
                         percent (valueOf (WahParam::lfoDepth)), static_cast<float> (valueOf (WahParam::frequency)),
                         percent (valueOf (WahParam::resonance)), percent (valueOf (WahParam::mix)));
        }

        EnvelopeWah wah;
    };

    //==============================================================================
    // Sonify Delay: ping-pong, in time with the song (a note value) or in milliseconds.
    namespace DelayParam   { enum : uint32_t { sync = 1, division, time, feedback, damping, lowCut, dry, wet }; }

    // The note values, in quarter notes: 1/1, 1/2, 1/4, 1/8, 1/16, dotted 1/4 and 1/8, triplet 1/4 and 1/8.
    constexpr double divisions[] { 4.0, 2.0, 1.0, 0.5, 0.25, 1.5, 0.75, 2.0 / 3.0, 1.0 / 3.0 };

    class DelayPlugin final : public BuiltinPlugin
    {
    public:
        DelayPlugin()
            : BuiltinPlugin (descriptorFor (Builtins::delayId, "Sonify Delay", { "audio-effect", "delay", "stereo" }),
                             {
                                 { DelayParam::sync,     "Sync",       0.0,     1.0,    1.0, "",   0, true, false, true, nullptr, { "Free", "Song" } },
                                 { DelayParam::division, "Note",       0.0,     8.0,    6.0, "",   0, true, false, true, nullptr,
                                   { "1/1", "1/2", "1/4", "1/8", "1/16", "1/4 dotted", "1/8 dotted", "1/4 triplet", "1/8 triplet" } },
                                 { DelayParam::time,     "Time",      10.0,  2400.0,  375.0, "ms", 0 },
                                 { DelayParam::feedback, "Feedback",   0.0,    95.0,   45.0, "%",  0 },
                                 { DelayParam::damping,  "Damping",  500.0, 20000.0, 5000.0, "Hz", 0 },
                                 { DelayParam::lowCut,   "Low Cut",   20.0,  1000.0,   20.0, "Hz", 0, false, false, true, "min" },
                                 { DelayParam::dry,      "Dry",        0.0,   100.0,  100.0, "%",  0 },
                                 { DelayParam::wet,      "Wet",        0.0,   100.0,   35.0, "%",  0 }
                             })
        {
        }

        const char* getPanelName() const noexcept override   { return "delay"; }

    private:
        void prepareAudio (double rate, int) override   { delay.prepare (rate); }
        void update() noexcept override {}

        void processAudio (float* left, float* right, int numSamples) noexcept override
        {
            const auto rate = getSampleRate();
            double seconds = valueOf (DelayParam::time) / 1000.0;

            if (valueOf (DelayParam::sync) > 0.5)
            {
                const auto index = juce::jlimit (0, 8, static_cast<int> (std::lround (valueOf (DelayParam::division))));
                seconds = divisions[index] * 60.0 / getBlockTempo();
            }

            delay.process (left, right, numSamples, static_cast<float> (juce::jlimit (0.001, 2.4, seconds) * rate),
                           percent (valueOf (DelayParam::feedback)), percent (valueOf (DelayParam::wet)), rate,
                           percent (valueOf (DelayParam::dry)), static_cast<float> (valueOf (DelayParam::damping)),
                           static_cast<float> (valueOf (DelayParam::lowCut)));
        }

        GrexFx::StereoDelayFx delay;
    };

    //==============================================================================
    /** Two ducking bells' response in dB at hz (a bell subtracts a band-pass: 1 - a * bp), each
        as deep as it dips now: the Ducker's curve. */
    double duckBellsDb (const std::array<SonifyDsp::Biquad, 2>& bells, const std::array<double, 2>& amounts, double hz, double rate)
    {
        double db = 0.0;
        const auto w = 2.0 * juce::MathConstants<double>::pi * hz / rate;
        const std::complex<double> z1 = std::polar (1.0, -w), z2 = std::polar (1.0, -2.0 * w);

        for (size_t band = 0; band < 2; ++band)
        {
            if (amounts[band] <= 0.0)
                continue;

            const auto& f = bells[band];
            const auto bp = (f.b0 + f.b1 * z1 + f.b2 * z2) / (1.0 + f.a1 * z1 + f.a2 * z2);
            db += 20.0 * std::log10 (juce::jmax (1.0e-6, std::abs (1.0 - amounts[band] * bp)));
        }

        return db;
    }

    //==============================================================================
    // Space Lifter 5: a clean algorithmic reverb for long halls and spaces (SpaceLifter5.h, from
    // the NebulaVerb project, tuned against measured halls). Eight types, a shimmer (a pitch
    // shift in its feedback) and a gate on its tail. Its own id: songs made with Space Lifter 4
    // don't load into it. Its window is the NebulaVerb faceplate itself (NebulaFaceplate.*, the
    // same source the NebulaVerb VST3 draws with), opened by SpaceLifter5Screen.cpp.
    namespace SL5Param
    {
        enum : uint32_t
        {
            type = 1, mix, preDelay, decay, modulation, earlyLate, lowCut, highCut, damping,
            shimmer, feedback, shift, split,
            gate, threshold, attack, hold, release,
            bypass
        };
    }

    class SpaceLifter5Plugin final : public BuiltinPlugin
    {
    public:
        SpaceLifter5Plugin()
            : BuiltinPlugin (descriptorFor (Builtins::spaceLifter5Id, "Space Lifter 5", { "audio-effect", "reverb", "stereo" }), specs())
        {
        }

        const char* getPanelName() const noexcept override   { return "spacelifter5"; }

    private:
        static std::vector<Spec> specs()
        {
            std::vector<const char*> types;
            for (const auto& t : SpaceLifter5::typeTable())
                types.push_back (t.name);

            return {
                { SL5Param::type,       "Type",          0.0,     7.0,     2.0, "",   0, true, false, true, nullptr, types },
                { SL5Param::mix,        "Mix",           0.0,   100.0,    30.0, "%",  0 },
                { SL5Param::preDelay,   "Pre-Delay",     0.0,   500.0,    20.0, "ms", 0 },
                { SL5Param::decay,      "Decay",         0.2,    30.0,     3.6, "s",  2 },
                { SL5Param::modulation, "Modulation",    0.0,   100.0,    35.0, "%",  0 },
                { SL5Param::earlyLate,  "Early-Late",    0.0,   100.0,    55.0, "%",  0 },
                { SL5Param::lowCut,     "Low Cut",      20.0,  1000.0,    20.0, "Hz", 0, false, false, true, "min" },
                { SL5Param::highCut,    "High Cut",   1000.0, 20000.0, 20000.0, "Hz", 0, false, false, true, "max" },
                { SL5Param::damping,    "Damping",       0.0,   100.0,    50.0, "%",  0 },

                { SL5Param::shimmer,    "Shimmer",       0.0,     1.0,     0.0, "",   0, true, false, true, nullptr, { "Off", "On" } },
                { SL5Param::feedback,   "Feedback",      0.0,   100.0,    40.0, "%",  0 },
                { SL5Param::shift,      "Shift",       -24.0,    24.0,    12.0, "st", 0, true },
                { SL5Param::split,      "Split",       100.0,  4000.0,   400.0, "Hz", 0 },

                { SL5Param::gate,       "Gate",          0.0,     1.0,     0.0, "",   0, true, false, true, nullptr, { "Off", "On" } },
                { SL5Param::threshold,  "Threshold",   -60.0,     0.0,   -30.0, "dB", 1 },
                { SL5Param::attack,     "Attack",        0.1,   100.0,     2.0, "ms", 1 },
                { SL5Param::hold,       "Hold",          0.0,  1000.0,   250.0, "ms", 0 },
                { SL5Param::release,    "Release",      10.0,  2000.0,   150.0, "ms", 0 },

                { SL5Param::bypass,     "Bypass",        0.0,     1.0,     0.0, "",   0, true, false, true, nullptr, { "Off", "On" } }
            };
        }

        static int choice (double value) noexcept   { return static_cast<int> (std::lround (value)); }

        void prepareAudio (double rate, int) override
        {
            update();
            engine.prepare (rate);
        }

        void update() noexcept override
        {
            SpaceLifter5::Params p;
            p.type        = juce::jlimit (0, SpaceLifter5::kNumTypes - 1, choice (valueOf (SL5Param::type)));
            p.mix         = percent (valueOf (SL5Param::mix));
            p.predelayMs  = static_cast<float> (valueOf (SL5Param::preDelay));
            p.decaySec    = static_cast<float> (valueOf (SL5Param::decay));
            p.modulation  = percent (valueOf (SL5Param::modulation));
            p.earlyLate   = percent (valueOf (SL5Param::earlyLate));
            p.lowCutHz    = static_cast<float> (valueOf (SL5Param::lowCut));
            p.highCutHz   = static_cast<float> (valueOf (SL5Param::highCut));
            p.damping     = percent (valueOf (SL5Param::damping));
            p.shimmer     = valueOf (SL5Param::shimmer) > 0.5;
            p.feedback    = percent (valueOf (SL5Param::feedback));
            p.shiftSemis  = static_cast<float> (valueOf (SL5Param::shift));
            p.splitHz     = static_cast<float> (valueOf (SL5Param::split));
            p.gate        = valueOf (SL5Param::gate) > 0.5;
            p.thresholdDb = static_cast<float> (valueOf (SL5Param::threshold));
            p.attackMs    = static_cast<float> (valueOf (SL5Param::attack));
            p.holdMs      = static_cast<float> (valueOf (SL5Param::hold));
            p.releaseMs   = static_cast<float> (valueOf (SL5Param::release));
            p.bypass      = valueOf (SL5Param::bypass) > 0.5;      // the faceplate's lever: the wet fades out, the dry stays
            engine.setParams (p);    // the engine glides to them itself
        }

        void processAudio (float* left, float* right, int numSamples) noexcept override
        {
            const juce::ScopedNoDenormals noDenormals;
            engine.process (left, right, numSamples);
        }

        SpaceLifter5::Engine engine;
    };

    //==============================================================================
    // Sonify Sweetener: Grex's four-stage dynamics. Soften (the attack, softer or sharper), Peak
    // (the hits that poke out of their body), Tame (brightness ducked when it bites), Round
    // (warm saturation).
    namespace SweetParam
    {
        enum : uint32_t { mix = 1, softenOn, softenDepth, softenTime, peakOn, peakCeiling, peakRatio,
                          tameOn, tameDepth, tameFreq, roundOn, roundDrive, roundMix };
    }

    class SweetenerPlugin final : public BuiltinPlugin
    {
    public:
        SweetenerPlugin()
            : BuiltinPlugin (descriptorFor (Builtins::sweetenerId, "Sonify Sweetener", { "audio-effect", "compressor", "distortion", "stereo" }),
                             {
                                 { SweetParam::mix,         "Mix",           0.0,  100.0,  100.0, "%",  0 },
                                 { SweetParam::softenOn,    "Soften",        0.0,    1.0,    1.0, "",   0, true, false, true, nullptr, { "Off", "On" } },
                                 { SweetParam::softenDepth, "Soften Amount", -100.0, 100.0,  35.0, "%",  0 },
                                 { SweetParam::softenTime,  "Soften Time",   1.0,  150.0,    8.0, "ms", 0 },
                                 { SweetParam::peakOn,      "Peak",          0.0,    1.0,    1.0, "",   0, true, false, true, nullptr, { "Off", "On" } },
                                 { SweetParam::peakCeiling, "Peak Ceiling",  3.0,   24.0,   12.0, "dB", 1 },
                                 { SweetParam::peakRatio,   "Peak Ratio",    1.0,   20.0,    4.0, ":1", 1 },
                                 { SweetParam::tameOn,      "Tame",          0.0,    1.0,    1.0, "",   0, true, false, true, nullptr, { "Off", "On" } },
                                 { SweetParam::tameDepth,   "Tame Depth",    0.0,   12.0,    6.0, "dB", 1 },
                                 { SweetParam::tameFreq,    "Tame Freq",  1500.0, 8000.0, 4000.0, "Hz", 0 },
                                 { SweetParam::roundOn,     "Round",         0.0,    1.0,    1.0, "",   0, true, false, true, nullptr, { "Off", "On" } },
                                 { SweetParam::roundDrive,  "Round Drive",   0.0,  100.0,   40.0, "%",  0 },
                                 { SweetParam::roundMix,    "Round Mix",     0.0,  100.0,  100.0, "%",  0 }
                             })
        {
        }

        const char* getPanelName() const noexcept override   { return "sweetener"; }
        juce::StringArray getDisplaySources() const override  { return { "sweet.soften", "sweet.peak", "sweet.tame", "sweet.round" }; }

        float readSource (const juce::String& source) const noexcept override
        {
            // Each stage's work, 0 to 12 dB.
            const auto shown = [] (float db) { return juce::jlimit (0.0f, 1.0f, std::abs (db) / 12.0f); };

            if (source == "sweet.soften")   return shown (sweetener.getSoftenGrDb());
            if (source == "sweet.peak")     return shown (sweetener.getPeakGrDb());
            if (source == "sweet.tame")     return shown (sweetener.getTameGrDb());
            if (source == "sweet.round")    return shown (sweetener.getRoundGrDb());
            return BuiltinPlugin::readSource (source);
        }

    private:
        void prepareAudio (double rate, int) override   { sweetener.prepare (rate); }

        void update() noexcept override
        {
            params.enabled = true;
            params.mix = percent (valueOf (SweetParam::mix));
            params.softenOn = valueOf (SweetParam::softenOn) > 0.5;
            params.softenDepth = percent (valueOf (SweetParam::softenDepth));
            params.softenMs = static_cast<float> (valueOf (SweetParam::softenTime));
            params.peakOn = valueOf (SweetParam::peakOn) > 0.5;
            params.peakCeilDb = static_cast<float> (valueOf (SweetParam::peakCeiling));
            params.peakRatio = static_cast<float> (valueOf (SweetParam::peakRatio));
            params.tameOn = valueOf (SweetParam::tameOn) > 0.5;
            params.tameDepthDb = static_cast<float> (valueOf (SweetParam::tameDepth));
            params.tameFreqHz = static_cast<float> (valueOf (SweetParam::tameFreq));
            params.roundOn = valueOf (SweetParam::roundOn) > 0.5;
            params.roundDrive = percent (valueOf (SweetParam::roundDrive));
            params.roundMix = percent (valueOf (SweetParam::roundMix));

            // Tuned for everyday tracks, not only a drum kit (GrexFx.h, Params): TAME starts when
            // 5% of the sound sits above its frequency (a bright synth is about 14%, a cymbal
            // more than half) and is at full depth by 30%; ROUND leans (even harmonics, warmth)
            // and puts back the level it took.
            params.tameKnee = 0.05f;
            params.tameFull = 0.3f;
            params.roundEven = 0.35f;
            params.roundMakeup = true;
        }

        void processAudio (float* left, float* right, int numSamples) noexcept override
        {
            sweetener.process (left, right, numSamples, params);
        }

        GrexFx::SweetenerFx sweetener;
        GrexFx::SweetenerFx::Params params;
    };

    //==============================================================================
    // Sonify Ducker: Grex's two-band ducker. Each band dips where the sidechain plays loud in its
    // range (a vocal sent to it carves its room out of the guitars), as deep as its Depth allows.
    namespace DuckParam
    {
        enum : uint32_t { on1 = 1, freq1, q1, depth1, threshold1, ratio1, attack1, release1,
                          on2, freq2, q2, depth2, threshold2, ratio2, attack2, release2 };
    }

    class DuckerPlugin final : public BuiltinPlugin
    {
    public:
        DuckerPlugin()
            : BuiltinPlugin (descriptorFor (Builtins::duckerId, "Sonify Ducker", { "audio-effect", "equalizer", "compressor", "stereo" }),
                             {
                                 { DuckParam::on1,        "Low On",        0.0,     1.0,    1.0, "",   0, true, false, true, nullptr, { "Off", "On" } },
                                 { DuckParam::freq1,      "Low Freq",     40.0, 16000.0,  450.0, "Hz", 0 },
                                 { DuckParam::q1,         "Low Q",         0.3,     8.0,    1.2, "",   2 },
                                 { DuckParam::depth1,     "Low Depth",     0.0,    24.0,    6.0, "dB", 1 },
                                 { DuckParam::threshold1, "Low Threshold", -60.0,    0.0,  -30.0, "dB", 1 },
                                 { DuckParam::ratio1,     "Low Ratio",     1.0,    20.0,    4.0, ":1", 1 },
                                 { DuckParam::attack1,    "Low Attack",    0.5,   200.0,    8.0, "ms", 1 },
                                 { DuckParam::release1,   "Low Release",  20.0,  1000.0,  180.0, "ms", 0 },
                                 { DuckParam::on2,        "High On",       0.0,     1.0,    1.0, "",   0, true, false, true, nullptr, { "Off", "On" } },
                                 { DuckParam::freq2,      "High Freq",    40.0, 16000.0, 2600.0, "Hz", 0 },
                                 { DuckParam::q2,         "High Q",        0.3,     8.0,    1.4, "",   2 },
                                 { DuckParam::depth2,     "High Depth",    0.0,    24.0,    6.0, "dB", 1 },
                                 { DuckParam::threshold2, "High Threshold", -60.0,   0.0,  -30.0, "dB", 1 },
                                 { DuckParam::ratio2,     "High Ratio",    1.0,    20.0,    4.0, ":1", 1 },
                                 { DuckParam::attack2,    "High Attack",   0.5,   200.0,    4.0, "ms", 1 },
                                 { DuckParam::release2,   "High Release", 20.0,  1000.0,  140.0, "ms", 0 }
                             })
        {
            ducker.setEnabled (true);
        }

        bool hasSidechain() const noexcept override           { return true; }
        const char* getPanelName() const noexcept override   { return "ducker"; }
        juce::StringArray getDisplaySources() const override  { return { "duck.gr1", "duck.gr2", "duck.key1", "duck.key2" }; }
        juce::StringArray getCurveSources() const override    { return { "duck.curve" }; }

        float readSource (const juce::String& source) const noexcept override
        {
            if (source == "duck.gr1" || source == "duck.gr2")
                return juce::jlimit (0.0f, 1.0f, ducker.getGainReductionDb (source.getLastCharacter() == '1' ? 0 : 1) / 24.0f);

            // The key's level against the threshold: -60 to 0 dB across the meter.
            if (source == "duck.key1" || source == "duck.key2")
                return juce::jlimit (0.0f, 1.0f, (ducker.getSidechainLevelDb (source.getLastCharacter() == '1' ? 0 : 1) + 60.0f) / 60.0f);

            return BuiltinPlugin::readSource (source);
        }

        void readCurve (const juce::String& source, float* destination, int numSamples) override
        {
            if (source != "duck.curve")
                return BuiltinPlugin::readCurve (source, destination, numSamples);

            // Each band as deep as it dips now (a bell: x - (1 - g) * bandpass(x)).
            constexpr double rate = 48000.0;
            std::array<SonifyDsp::Biquad, 2> bells {};
            std::array<double, 2> amounts {};

            for (int band = 0; band < 2; ++band)
            {
                const auto base = band == 0 ? DuckParam::on1 : DuckParam::on2;

                if (valueOf (base) < 0.5)
                    continue;

                bells[static_cast<size_t> (band)] = SonifyDsp::Biquad::bandPass (rate, valueOf (base + 1), valueOf (base + 2));
                amounts[static_cast<size_t> (band)] = 1.0 - juce::Decibels::decibelsToGain (-static_cast<double> (ducker.getGainReductionDb (band)));
            }

            drawResponse (destination, numSamples, 24.0, [&] (double hz) { return duckBellsDb (bells, amounts, hz, rate); });
        }

    private:
        void prepareAudio (double rate, int maxBlockSize) override
        {
            ducker.prepare (rate);
            prepareSidechain (maxBlockSize);
        }

        void update() noexcept override
        {
            for (int band = 0; band < 2; ++band)
            {
                const auto base = band == 0 ? DuckParam::on1 : DuckParam::on2;
                ducker.setBandEnabled (band, valueOf (base) > 0.5);
                ducker.setFreq (band, static_cast<float> (valueOf (base + 1)));
                ducker.setQ (band, static_cast<float> (valueOf (base + 2)));
                ducker.setDepthDb (band, static_cast<float> (valueOf (base + 3)));
                ducker.setThresholdDb (band, static_cast<float> (valueOf (base + 4)));
                ducker.setRatio (band, static_cast<float> (valueOf (base + 5)));
                ducker.setAttackMs (band, static_cast<float> (valueOf (base + 6)));
                ducker.setReleaseMs (band, static_cast<float> (valueOf (base + 7)));
            }
        }

        void processAudio (float* left, float* right, int numSamples) noexcept override
        {
            // The key: what the sidechain brings (silent while nothing sends to it).
            float* styleChannels[] { left, right };
            juce::AudioBuffer<float> style (styleChannels, 2, numSamples);

            if (getSidechainCapacity() >= numSamples)
            {
                float* keyChannels[] { getSidechainChannel (0), getSidechainChannel (1) };
                const juce::AudioBuffer<float> key (keyChannels, 2, numSamples);
                ducker.process (style, key);
            }
        }

        GrexFx::StyleDucker ducker;
    };

    const std::vector<Plugin::Descriptor>& effectDescriptors()
    {
        static const std::vector<Plugin::Descriptor> all {
            ChorusPlugin().getDescriptor(), PhaserPlugin().getDescriptor(), AutoWahPlugin().getDescriptor(),
            SpaceLifter5Plugin().getDescriptor(), DelayPlugin().getDescriptor(), SweetenerPlugin().getDescriptor(),
            DuckerPlugin().getDescriptor(), TestSynths::describe()
        };

        return all;
    }
}

//==============================================================================
const std::vector<Plugin::Descriptor>& BuiltinEffects::describe()
{
    return effectDescriptors();
}

juce::String BuiltinEffects::categoryOf (const juce::String& id)
{
    if (id == Builtins::chorusId || id == Builtins::phaserId)   return "Modulation";
    if (id == Builtins::autoWahId)                              return "Filter";
    if (id == Builtins::spaceLifter5Id)                         return "Reverb";
    if (id == Builtins::delayId)                                return "Delay";
    if (id == Builtins::sweetenerId || id == Builtins::duckerId) return "Dynamics";
    if (id == Builtins::testSynthId)                            return "Synth";
    return {};
}

std::unique_ptr<Plugin> BuiltinEffects::create (const juce::String& id)
{
    if (id == Builtins::chorusId)      return std::make_unique<ChorusPlugin>();
    if (id == Builtins::phaserId)      return std::make_unique<PhaserPlugin>();
    if (id == Builtins::autoWahId)     return std::make_unique<AutoWahPlugin>();
    if (id == Builtins::spaceLifter5Id) return std::make_unique<SpaceLifter5Plugin>();
    if (id == Builtins::delayId)       return std::make_unique<DelayPlugin>();
    if (id == Builtins::sweetenerId)   return std::make_unique<SweetenerPlugin>();
    if (id == Builtins::duckerId)      return std::make_unique<DuckerPlugin>();
    if (id == Builtins::testSynthId)   return TestSynths::create();
    return nullptr;
}
