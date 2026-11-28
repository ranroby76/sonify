// D:\workspace\Fanan_web_hub\src\zodiak\ZodiakPanels.cpp
#include "ZodiakPanels.h"
#include "ZodiakLinkUi.h"

namespace zodiak::ui
{
    juce::String chanText (int param, float v)
    {
        const int i = (int) std::lround (v);
        switch (param)
        {
            case cpTranspose:   return (i > 0 ? "+" : "") + juce::String (i) + " st";
            case cpOctave:      return i == 0 ? juce::String ("0") : (i > 0 ? "+" : "") + juce::String (i) + " oct";
            case cpPan:         return std::abs (v) < 0.01f ? juce::String ("C") : (v < 0 ? "L" : "R") + juce::String ((int) std::lround (std::abs (v) * 100.0f));
            default: break;
        }
        const auto& pi = chanParamInfo (param);
        if (juce::String (pi.unit).isNotEmpty()) return valueText (v, pi.unit);
        return juce::String ((int) std::lround (v * 100.0f));
    }

    void bindKnob (ZodiakKnob& k, std::atomic<float>& value, float min, float max, float def, float skew, bool stepped,
                   std::function<juce::String (float)> text)
    {
        k.getNorm = [&value, min, max, skew] { return toNorm (value.load(), min, max, skew); };
        k.setNorm = [&value, min, max, skew, stepped] (float n)
        {
            float v = fromNorm (n, min, max, skew);
            if (stepped) v = std::round (v);
            value.store (v);
        };
        k.textFor = [min, max, skew, text] (float n) { return text (fromNorm (n, min, max, skew)); };
        k.rest    = toNorm (def, min, max, skew);
        k.bipolar = false;
        k.refresh();
    }

    //==========================================================================
    //  InsertPanel: a built-in VST FX, as the Live Show studio's effects page
    //==========================================================================
    namespace
    {
        juce::Colour effectColour (int kind)
        {
            switch (kind)
            {
                case inserts::kDrive:    return juce::Colour (0xFFFF8C42);
                case inserts::kWidth:    return juce::Colour (0xFF5CC8FF);
                case inserts::kLimiter:  return juce::Colour (0xFFFF5A63);
                case inserts::kWah:      return juce::Colour (0xFFB57BFF);
                default:                 return juce::Colour (0xFF46C27A);
            }
        }

        const char* effectAbout (int kind)
        {
            switch (kind)
            {
                case inserts::kDrive:    return "Soft saturation: the peaks stay where they were, the rest comes up, rounder";
                case inserts::kWidth:    return "The stereo image wider or narrower (mid and side): Bass Mono keeps the lows in the middle";
                case inserts::kLimiter:  return "Gain, then a peak limiter that never looks ahead: while it's on, nothing goes past its Ceiling";
                case inserts::kWah:      return "An auto-wah: the louder it plays, the higher it opens";
                default:                 return "A phaser: notches sweeping through the sound";
            }
        }

        const juce::Colour kPage (0xFF1D1E22), kDisplay (0xFF0B0C0F), kMuted (0xFF9AA0A8);
        constexpr int kKnobW = 96, kKnobH = 104, kDisplayW = 380, kDisplayH = 232, kMeterH = 30;

        const juce::String kMinus (juce::CharPointer_UTF8 ("\xe2\x88\x92"));

        juce::String reductionText (float db)
        {
            return db >= 0.05f ? kMinus + juce::String (db, 1) + " dB" : juce::String ("0 dB");
        }
    }

    InsertPanel::InsertPanel (inserts::BuiltIn& insert, std::atomic<bool>& insertOn)
        : fx (insert), on (insertOn), colour (effectColour (insert.getKind()))
    {
        const int k = fx.getKind();
        about = effectAbout (k);
        meterName = k == inserts::kDrive ? "Rounding" : k == inserts::kWidth ? "Correlation" : k == inserts::kLimiter ? "Reduction" : "";

        onBtn.setClickingTogglesState (true);
        onBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xFF2A2C31));
        onBtn.setColour (juce::TextButton::buttonOnColourId, colour.interpolatedWith (kPage, 0.62f));
        onBtn.setColour (juce::TextButton::textColourOffId, kMuted);
        onBtn.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        onBtn.setColour (juce::ComboBox::outlineColourId, colour);
        onBtn.setTooltip (juce::String (inserts::kindName (k)) + " on or off");
        onBtn.setToggleState (on.load(), juce::dontSendNotification);
        onBtn.onClick = [this] { on.store (onBtn.getToggleState()); repaint(); };
        addAndMakeVisible (onBtn);

        for (int i = 0; i < inserts::numParams (k); ++i)
        {
            const auto& ps = inserts::param (k, i);
            auto knob = std::make_unique<ZodiakKnob>();
            knob->name = ps.name;
            knob->live = true;
            knob->arcColour = colour;
            knob->nameHeight = 22.0f;
            knob->nameFont = 15.0f;
            const juce::String unit (ps.unit);
            bindKnob (*knob, fx.value (i), ps.min, ps.max, ps.def, ps.skew, false, [unit] (float v) { return valueText (v, unit); });
            knob->bipolar = ps.min < 0.0f && ps.max > 0.0f;
            knob->setTooltip (ps.name);
            addAndMakeVisible (*knob);
            knobs.push_back (std::move (knob));
        }

        histIn.fill (-100.0f);
        histRed.fill (0.0f);

        const bool shows = inserts::isLiveKind (k);
        const int perRow = knobs.size() == 4 ? 2 : (int) knobs.size();
        const int rows = ((int) knobs.size() + perRow - 1) / perRow;
        const int w = 28 + perRow * kKnobW + (shows ? 22 + kDisplayW : 0) + 28;
        const int h = 20 + 38 + 16 + juce::jmax (rows * kKnobH, shows ? kDisplayH : 0) + (shows ? 16 + kMeterH : 0) + 24;
        setSize (juce::jmax (560, w), h);
        startTimerHz (30);
    }

    InsertPanel::~InsertPanel()   { stopTimer(); }

    void InsertPanel::resized()
    {
        auto r = getLocalBounds().reduced (28, 0).withTrimmedTop (20).withTrimmedBottom (24);
        top = r.removeFromTop (38);
        onBtn.setBounds (top.withWidth (96));
        r.removeFromTop (16);
        const bool shows = inserts::isLiveKind (fx.getKind());
        if (shows) { meterRow = r.removeFromBottom (kMeterH); r.removeFromBottom (16); }
        const int perRow = knobs.size() == 4 ? 2 : (int) knobs.size();
        knobArea = r.removeFromLeft (perRow * kKnobW);
        if (shows) { r.removeFromLeft (22); display = r; }
        for (size_t i = 0; i < knobs.size(); ++i)
            knobs[i]->setBounds (knobArea.getX() + (int) i % perRow * kKnobW, knobArea.getY() + (int) i / perRow * kKnobH, kKnobW, kKnobH);
    }

    void InsertPanel::paint (juce::Graphics& g)
    {
        g.fillAll (kPage);
        g.setColour (kMuted);
        g.setFont (font (15.0f));
        g.drawFittedText (about, top.withTrimmedLeft (96 + 16), juce::Justification::centredLeft, 2, 0.9f);

        if (! display.isEmpty())
        {
            g.setColour (kDisplay);
            g.fillRoundedRectangle (display.toFloat(), 5.0f);
            paintDisplay (g, display.toFloat().reduced (8.0f));
            paintMeter (g);
        }
    }

    void InsertPanel::paintDisplay (juce::Graphics& g, juce::Rectangle<float> d) const
    {
        const bool lit = on.load();
        const auto v = [this] (int i) { return fx.value (i).load(); };
        const juce::Colour faint (0x12FFFFFF), dimLine (0x40FFFFFF);
        g.setFont (font (12.0f));

        switch (fx.getKind())
        {
            case inserts::kDrive:
            {
                // What comes out (up) for what goes in (across), against a straight line
                const float reach = 0.3f * std::pow (10.0f, juce::jlimit (0.0f, 24.0f, v (0)) / 20.0f);
                const float keep = 1.0f / std::tanh (reach);
                const float mix = juce::jlimit (0.0f, 1.0f, v (2) / 100.0f);
                const float out = std::pow (10.0f, v (3) / 20.0f);
                const float side = juce::jmin (d.getWidth(), d.getHeight());
                const auto sq = d.withSizeKeepingCentre (side, side);
                const auto toX = [sq] (float x) { return sq.getX() + (x + 1.0f) * 0.5f * sq.getWidth(); };
                const auto toY = [sq] (float y) { return sq.getBottom() - (juce::jlimit (-1.05f, 1.05f, y) + 1.0f) * 0.5f * sq.getHeight(); };
                g.setColour (faint);
                for (float at : { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f })
                {
                    g.drawLine (toX (at), toY (-1.0f), toX (at), toY (1.0f));
                    g.drawLine (toX (-1.0f), toY (at), toX (1.0f), toY (at));
                }
                g.setColour (dimLine);
                g.drawLine (toX (-1.0f), toY (-1.0f), toX (1.0f), toY (1.0f));
                juce::Path p;
                for (int i = 0; i <= 100; ++i)
                {
                    const float x = -1.0f + (float) i / 50.0f;
                    const float y = (x + (std::tanh (reach * x) * keep - x) * mix) * out;
                    if (i == 0) p.startNewSubPath (toX (x), toY (y)); else p.lineTo (toX (x), toY (y));
                }
                g.setColour (lit ? colour : juce::Colour (0x59FFFFFF));
                g.strokePath (p, juce::PathStrokeType (2.2f));
                break;
            }

            case inserts::kWidth:
            {
                // The goniometer: each moment's side across, its mid up, the newest brightest
                const auto c = d.getCentre();
                const float radius = juce::jmin (d.getWidth(), d.getHeight()) * 0.5f - 12.0f;
                const float diag = radius * juce::MathConstants<float>::sqrt2 * 0.5f;
                g.setColour (juce::Colour (0x14FFFFFF));
                g.drawEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f, 1.0f);
                g.drawLine (c.x, c.y - radius, c.x, c.y + radius);
                g.drawLine (c.x - radius, c.y, c.x + radius, c.y);
                const float dashes[] = { 3.0f, 4.0f };
                g.drawDashedLine ({ c.x - diag, c.y - diag, c.x + diag, c.y + diag }, dashes, 2);
                g.drawDashedLine ({ c.x + diag, c.y - diag, c.x - diag, c.y + diag }, dashes, 2);
                g.setColour (juce::Colour (0x59FFFFFF));
                g.drawText ("M", juce::Rectangle<float> (c.x - 10.0f, c.y - radius - 15.0f, 20.0f, 13.0f), juce::Justification::centred, false);
                g.drawText ("L", juce::Rectangle<float> (c.x - diag - 22.0f, c.y - diag - 8.0f, 14.0f, 13.0f), juce::Justification::centred, false);
                g.drawText ("R", juce::Rectangle<float> (c.x + diag + 8.0f, c.y - diag - 8.0f, 14.0f, 13.0f), juce::Justification::centred, false);
                float loudest = 0.05f;
                for (size_t i = 0; i < mids.size(); ++i) loudest = juce::jmax (loudest, std::abs (mids[i]), std::abs (sides[i]));
                const float scale = radius / (loudest * 1.15f);
                const auto dot = lit ? colour : juce::Colour (0xFFC8C8C8);
                const int count = (int) mids.size();
                for (int i = 0; i < count; ++i)
                {
                    g.setColour (dot.withAlpha (0.15f + 0.75f * (float) i / (float) count));
                    g.fillRect (c.x - sides[(size_t) i] * scale - 1.0f, c.y - mids[(size_t) i] * scale - 1.0f, 2.0f, 2.0f);
                }
                break;
            }

            case inserts::kLimiter:
            {
                // The last ten seconds: in (dim), out (bright), pulled down (red, from the top);
                // the dashed line its Ceiling
                constexpr float kTop = 6.0f, kBottom = -36.0f;
                const float perDb = d.getHeight() / (kTop - kBottom);
                const auto toY = [d, perDb] (float db) { return d.getY() + (kTop - juce::jlimit (kBottom, kTop, db)) * perDb; };
                for (int db = 0; db > (int) kBottom; db -= 6)
                {
                    const float y = toY ((float) db);
                    g.setColour (db == 0 ? juce::Colour (0x29FFFFFF) : faint);
                    g.drawHorizontalLine ((int) y, d.getX(), d.getRight());
                    g.setColour (juce::Colour (0x4DFFFFFF));
                    g.drawText (db == 0 ? juce::String ("0 dB") : kMinus + juce::String (-db),
                                juce::Rectangle<float> (d.getX() + 4.0f, y - 14.0f, 60.0f, 13.0f), juce::Justification::centredLeft, false);
                }
                const float step = d.getWidth() / (float) (kHistory - 1);
                const auto at = [this] (int i) { return (size_t) ((histAt + i) % kHistory); };
                const auto area = [&] (bool output, juce::Colour fill)
                {
                    juce::Path p;
                    p.startNewSubPath (d.getX(), d.getBottom());
                    for (int i = 0; i < kHistory; ++i)
                    {
                        const auto j = at (i);
                        p.lineTo (d.getX() + (float) i * step, toY (output ? histIn[j] - histRed[j] : histIn[j]));
                    }
                    p.lineTo (d.getRight(), d.getBottom());
                    p.closeSubPath();
                    g.setColour (fill);
                    g.fillPath (p);
                };
                area (false, juce::Colour (0x4046C27A));
                area (true,  juce::Colour (0xB346C27A));
                juce::Path red;
                red.startNewSubPath (d.getX(), d.getY());
                for (int i = 0; i < kHistory; ++i) red.lineTo (d.getX() + (float) i * step, d.getY() + juce::jmin (d.getHeight(), histRed[at (i)] * perDb));
                red.lineTo (d.getRight(), d.getY());
                red.closeSubPath();
                g.setColour (juce::Colour (0x8CFF5A63));
                g.fillPath (red);
                if (lit)
                {
                    const float y = toY (v (1));
                    const float dashes[] = { 5.0f, 4.0f };
                    g.setColour (juce::Colour (0xD9FF5A63));
                    g.drawDashedLine ({ d.getX(), y, d.getRight(), y }, dashes, 2, 1.2f);
                }
                break;
            }

            default: break;
        }
    }

    void InsertPanel::paintMeter (juce::Graphics& g) const
    {
        if (meterRow.isEmpty()) return;
        auto r = meterRow;
        g.setColour (kMuted);
        g.setFont (font (15.0f));
        g.drawText (meterName, r.removeFromLeft (110), juce::Justification::centredLeft, false);
        const auto valueArea = r.removeFromRight (90);
        r.removeFromRight (10);
        const auto bar = r.reduced (0, 9).toFloat();
        g.setColour (juce::Colour (0xFF26282D));
        g.fillRoundedRectangle (bar, 3.0f);

        const bool corr = fx.getKind() == inserts::kWidth;
        float to = 0.0f;
        bool over = false;
        juce::String text;
        if (corr)
        {
            const float c = juce::jlimit (-1.0f, 1.0f, correlation);
            to = (c + 1.0f) * 0.5f;
            over = c < 0.0f;
            text = (c > 0.005f ? juce::String ("+") : c < -0.005f ? kMinus : juce::String()) + juce::String (std::abs (c), 2);
        }
        else
        {
            to = juce::jlimit (0.0f, 1.0f, meterShown / (fx.getKind() == inserts::kDrive ? 18.0f : 24.0f));
            over = fx.getKind() == inserts::kLimiter && meterShown > 0.5f;
            text = reductionText (meterShown);
        }
        if (to > 0.001f)
        {
            g.setColour (over ? juce::Colour (0xFFFF5A63) : colour);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * to), 3.0f);
        }
        if (corr)
        {
            g.setColour (juce::Colour (0x8CFFFFFF));
            g.drawVerticalLine ((int) bar.getCentreX(), bar.getY(), bar.getBottom());
        }
        g.setColour (juce::Colour (0xFFE8EAED));
        g.drawText (text, valueArea, juce::Justification::centredRight, false);
    }

    void InsertPanel::timerCallback()
    {
        for (auto& k : knobs) k->refresh();
        if (onBtn.getToggleState() != on.load()) { onBtn.setToggleState (on.load(), juce::dontSendNotification); repaint(); }

        auto* lfx = fx.liveEffects();
        if (lfx == nullptr) return;
        switch (fx.getKind())
        {
            case inserts::kDrive:    meterShown = juce::jmax (lfx->takeDriveSaturation(), meterShown - 0.6f); break;
            case inserts::kLimiter:
            {
                const float red = lfx->takeLimiterReduction();
                meterShown = juce::jmax (red, meterShown - 0.6f);
                histIn[(size_t) histAt] = lfx->takeInputPeak();
                histRed[(size_t) histAt] = red;
                histAt = (histAt + 1) % kHistory;
                break;
            }
            case inserts::kWidth:
                correlation = lfx->getCorrelation();
                lfx->readStereo (mids.data(), sides.data(), (int) mids.size());
                break;
            default: break;
        }
        repaint (display.expanded (2).getUnion (meterRow));
    }

    //==========================================================================
    //  DynEqPanel: the Live Show's dynamic EQ, in Zodiak's window.  The bells
    //  on the left, side by side: each its switch, its key meter and its five
    //  knobs (Q, Threshold, Ratio, Attack, Release), as a die's five.  The
    //  curve on the right, at full height, as the studio's: as it is (the
    //  dashed line) in the middle, up to +25 dB at the top, silence at the
    //  bottom; each bell's ring its Gain, its triangle its Duck (as low as the
    //  key takes it), the dot where it is now.  Drag either: across for its
    //  frequency, up or down for its level; the wheel on one sets its width;
    //  double-click the ring: as it is; the triangle: no ducking.
    //==========================================================================
    namespace
    {
        constexpr float kLowHz = 60.0f, kHighHz = 12000.0f;    // the bells' range

        const juce::Colour kBellColour[4] = { juce::Colour (0xFFFF9D5C), juce::Colour (0xFF5CC8FF),
                                              juce::Colour (0xFFE8D36A), juce::Colour (0xFFFF7CC8) };

        float volDb (float place)   { return juce::Decibels::gainToDecibels (LiveShow::trackVolumeGain (place), -100.0f); }

        /** A level in dB as a track's Volume has it (0 silence, 0.5 as it is, 1 for 25 dB up). */
        float dbPlace (float db)
        {
            if (db <= -99.0f) return 0.0f;
            if (db >= 0.0f)   return 0.5f + 0.5f * juce::jmin (1.0f, db / 25.0f);
            return 0.5f * std::sqrt (juce::Decibels::decibelsToGain (db));
        }

        /** A bell at this gain, as heard at hz: x + (g - 1) * its band (the studio's). */
        float bellDb (float g, float hz, float centre, float q)
        {
            const float r = hz / centre;
            const float re = 1.0f - r * r, im = r / juce::jmax (0.05f, q);
            const float d = re * re + im * im;
            const float bandRe = im * im / d, bandIm = im * re / d;
            const float hRe = 1.0f + (g - 1.0f) * bandRe, hIm = (g - 1.0f) * bandIm;
            return 10.0f * std::log10 (juce::jmax (1.0e-12f, hRe * hRe + hIm * hIm));
        }

        constexpr int kDieFields[5] = { 2, 5, 6, 7, 8 };     // Q, Thresh, Ratio, Attack, Release
        const char* const kDieNames[5] = { "Q", "Thresh", "Ratio", "Attack", "Release" };
    }

    DynEqPanel::DynEqPanel (ZodiakProcessor& p, int channel, int nodeUid) : proc (p), ch (channel), uid (nodeUid)
    {
        auto* n = node();
        if (n == nullptr) return;

        for (int b = 0; b < kBells; ++b)
        {
            auto& c = cards[(size_t) b];
            c.colour = kBellColour[b];
            const int onParam = bellParam (b, fOn);
            c.on.setButtonText ("Bell " + juce::String (b + 1));
            c.on.setClickingTogglesState (true);
            c.on.setColour (juce::TextButton::buttonColourId, juce::Colour (0xFF2A2C31));
            c.on.setColour (juce::TextButton::buttonOnColourId, c.colour.interpolatedWith (juce::Colour (0xFF1D1E22), 0.55f));
            c.on.setColour (juce::TextButton::textColourOffId, win::dim);
            c.on.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
            c.on.setTooltip ("This bell on or off (off: as it came)");
            c.on.onClick = [this, onParam, raw = &c.on] { setValue (onParam, raw->getToggleState() ? 1.0f : 0.0f); };
            addAndMakeVisible (c.on);
            linkTarget (c.on, proc, link::Target::node (ch, uid, onParam, n->paramId (onParam)));

            for (int f = 0; f < 5; ++f)
            {
                const int param = bellParam (b, kDieFields[f]);
                const auto* info = graph::builtInParam (graph::ntDynEq, param);
                if (info == nullptr) continue;
                auto k = std::make_unique<ZodiakKnob>();
                k->name = kDieNames[f];
                k->live = true;
                k->arcColour = c.colour;
                k->nameHeight = 18.0f;
                k->nameFont = 13.0f;
                k->setTooltip (info->name);
                bindKnob (*k, n->values[(size_t) param], info->min, info->max, info->def, info->skew, false,
                          [param] (float v) { return graph::builtInText (graph::ntDynEq, param, v); });
                addAndMakeVisible (*k);
                linkTarget (*k, proc, link::Target::node (ch, uid, param, info->id));
                c.knobs.push_back (std::move (k));
            }
        }

        setRepaintsOnMouseActivity (false);
        startTimerHz (30);
    }

    DynEqPanel::~DynEqPanel()   { stopTimer(); }

    graph::Node* DynEqPanel::node() const   { return proc.engine().graph (ch).find (uid); }

    float DynEqPanel::value (int p) const
    {
        auto* n = node();
        return n != nullptr ? n->get (p) : 0.0f;
    }

    void DynEqPanel::setValue (int p, float v)
    {
        if (auto* n = node()) n->set (p, v);
    }

    float DynEqPanel::xOf (float hz) const noexcept
    {
        const float t = std::log (juce::jlimit (kLowHz, kHighHz, hz) / kLowHz) / std::log (kHighHz / kLowHz);
        return plot.getX() + t * plot.getWidth();
    }

    float DynEqPanel::hzOf (float x) const noexcept
    {
        const float t = juce::jlimit (0.0f, 1.0f, (x - plot.getX()) / juce::jmax (1.0f, plot.getWidth()));
        return kLowHz * std::pow (kHighHz / kLowHz, t);
    }

    float DynEqPanel::yOf (float place) const noexcept
    {
        return plot.getBottom() - juce::jlimit (0.0f, 1.0f, place) * plot.getHeight();
    }

    float DynEqPanel::placeOf (float y) const noexcept
    {
        return juce::jlimit (0.0f, 1.0f, (plot.getBottom() - y) / juce::jmax (1.0f, plot.getHeight()));
    }

    float DynEqPanel::yOfDb (float db) const noexcept   { return yOf (dbPlace (db)); }

    // The bells one after another: as set (each at its Gain), or as heard now
    // (each as the key has taken it down)
    float DynEqPanel::responseDb (float hz, bool live) const
    {
        auto* n = node();
        if (n == nullptr) return 0.0f;
        const auto* d = n->dynEq();
        const bool on = n->on.load();
        float total = 0.0f;
        for (int b = 0; b < kBells; ++b)
        {
            if (! on || value (bellParam (b, fOn)) < 0.5f) continue;
            float g = LiveShow::trackVolumeGain (value (bellParam (b, fGain)));
            if (live) g = d != nullptr ? juce::Decibels::decibelsToGain (d->gainDb (b), -100.0f) : 1.0f;
            if (std::abs (g - 1.0f) < 1.0e-5f) continue;
            total += bellDb (g, hz, value (bellParam (b, fFreq)), value (bellParam (b, fQ)));
        }
        return total;
    }

    // The handle under the pointer: a bell's ring (Gain) or triangle (Duck);
    // both, where one sits on the other (the first move decides: up its Gain,
    // down its Duck)
    DynEqPanel::Hit DynEqPanel::hitAt (juce::Point<float> at) const
    {
        Hit best;
        float bestD = 22.0f;
        for (int b = 0; b < kBells; ++b)
        {
            const float x = xOf (value (bellParam (b, fFreq)));
            const float ringY = yOf (value (bellParam (b, fGain))), duckY = yOf (value (bellParam (b, fDuck)));
            const bool together = std::abs (duckY - ringY) < 6.0f;
            for (int h = 0; h < 2; ++h)
            {
                const juce::Point<float> hp (x, h == 0 ? ringY : duckY);
                if (const float dist = hp.getDistanceFrom (at); dist < bestD)
                {
                    bestD = dist;
                    best = { b, together ? hBoth : (h == 0 ? hGain : hDuck), hp };
                }
            }
        }
        return best;
    }

    void DynEqPanel::setGain (int bell, float place)
    {
        const float gain = juce::jlimit (0.0f, 1.0f, std::abs (place - 0.5f) < 0.008f ? 0.5f : place);
        setValue (bellParam (bell, fGain), gain);
        if (value (bellParam (bell, fDuck)) > gain) setValue (bellParam (bell, fDuck), gain);    // the Duck never above it
    }

    void DynEqPanel::setDuck (int bell, float place)
    {
        setValue (bellParam (bell, fDuck), juce::jmin (value (bellParam (bell, fGain)), juce::jlimit (0.0f, 1.0f, place)));
    }

    void DynEqPanel::paint (juce::Graphics& g)
    {
        g.fillAll (win::bg);
        auto* n = node();
        if (n == nullptr) return;
        const auto* d = n->dynEq();
        const bool nodeOn = n->on.load();

        // The bells' cards
        for (int b = 0; b < kBells; ++b)
        {
            const auto& c = cards[(size_t) b];
            const bool on = value (bellParam (b, fOn)) >= 0.5f;
            const auto box = c.area.toFloat();
            g.setColour (juce::Colour (0xFF1D1E22));
            g.fillRoundedRectangle (box, 7.0f);
            g.setColour (on ? c.colour.withAlpha (0.55f) : juce::Colour (0xFF2C2E34));
            g.drawRoundedRectangle (box.reduced (0.5f), 7.0f, 1.2f);

            // Its key: how loud the key is in its band, against its threshold
            g.setColour (juce::Colour (0xFF26282D));
            g.fillRoundedRectangle (c.meter, 2.0f);
            const float key = d != nullptr ? d->keyDb (b) : -100.0f;
            const float thr = value (bellParam (b, fThresh));
            const auto at = [&c] (float db) { return c.meter.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 70.0f) / 70.0f); };
            g.setColour (key > thr ? c.colour : c.colour.withAlpha (0.35f));
            g.fillRoundedRectangle (c.meter.withWidth (at (key)), 2.0f);
            g.setColour (win::text);
            g.drawVerticalLine ((int) (c.meter.getX() + at (thr)), c.meter.getY() - 2.0f, c.meter.getBottom() + 2.0f);
        }

        // The curve: octaves across; levels up and down, as it is (0 dB) in the middle
        g.setColour (juce::Colour (0xFF0B0C0F));
        g.fillRoundedRectangle (plot.expanded (4.0f, 4.0f).withTrimmedBottom (-14.0f), 6.0f);
        g.setFont (font (12.0f));
        for (float hz : { 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        {
            const float x = xOf (hz);
            g.setColour (juce::Colour (0x10FFFFFF));
            g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
            g.setColour (juce::Colour (0x59FFFFFF));
            g.drawText (hz >= 1000.0f ? juce::String ((int) (hz / 1000.0f)) + "k" : juce::String ((int) hz),
                        juce::Rectangle<float> (x + 3.0f, plot.getBottom() + 1.0f, 40.0f, 14.0f), juce::Justification::centredLeft, false);
        }
        const juce::String minus (juce::CharPointer_UTF8 ("\xe2\x88\x92"));
        for (float db : { 24.0f, 12.0f, -6.0f, -12.0f, -24.0f, -100.0f })
        {
            const float y = yOfDb (db);
            g.setColour (juce::Colour (0x10FFFFFF));
            g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
            g.setColour (juce::Colour (0x4DFFFFFF));
            const auto label = db <= -99.0f ? minus + juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x9e"))
                                            : (db > 0.0f ? juce::String ("+") : minus) + juce::String ((int) std::abs (db));
            g.drawText (label, juce::Rectangle<float> (plot.getX() + 4.0f, db == 24.0f ? y + 2.0f : y - 15.0f, 50.0f, 13.0f),
                        juce::Justification::centredLeft, false);
        }
        {
            const float y = yOfDb (0.0f);
            const float dashes[] = { 5.0f, 5.0f };
            g.setColour (juce::Colour (0x7346C27A));
            g.drawDashedLine ({ plot.getX(), y, plot.getRight(), y }, dashes, 2, 1.0f);
            g.setColour (juce::Colour (0x8C7DFFB0));
            g.drawText ("0 dB", juce::Rectangle<float> (plot.getX() + 4.0f, y - 15.0f, 50.0f, 13.0f), juce::Justification::centredLeft, false);
        }

        // As set (dim), and as heard now (green: the key pulling the bells down)
        for (int pass = 0; pass < 2; ++pass)
        {
            juce::Path p;
            for (float x = plot.getX(); x <= plot.getRight(); x += 2.0f)
            {
                const float y = yOfDb (responseDb (hzOf (x), pass == 1));
                if (x == plot.getX()) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            g.setColour (pass == 0 ? juce::Colour (0x38FFFFFF) : (nodeOn ? juce::Colour (0xFF7DFFB0) : juce::Colour (0x4DFFFFFF)));
            g.strokePath (p, juce::PathStrokeType (pass == 0 ? 1.6f : 2.2f));
        }

        // Each bell: its ring (Gain) and its triangle (Duck), the line between them
        // as far as the key may take it, and the dot where it is now
        for (int b = 0; b < kBells; ++b)
        {
            const bool on = value (bellParam (b, fOn)) >= 0.5f;
            const float x = xOf (value (bellParam (b, fFreq)));
            const float ringY = yOf (value (bellParam (b, fGain))), duckY = yOf (value (bellParam (b, fDuck)));
            const float nowY = yOfDb (nodeOn && on && d != nullptr ? d->gainDb (b) : 0.0f);
            const auto c = kBellColour[b];
            const bool held = drag.bell == b, near = hoverBell == b;

            if (duckY - ringY > 1.0f)
            {
                g.setColour (c.withAlpha (on ? 0.55f : 0.2f));
                g.drawLine (x, ringY, x, duckY, 2.0f);
            }
            g.setColour (c.withAlpha (on ? 1.0f : 0.45f));
            const float ring = 11.0f, line = held || near ? 2.6f : 2.0f;
            g.drawEllipse (x - ring, ringY - ring, ring * 2.0f, ring * 2.0f, line);
            g.setFont (font (12.0f, true));
            g.drawText (juce::String (b + 1), juce::Rectangle<float> (x - ring, ringY - ring, ring * 2.0f, ring * 2.0f), juce::Justification::centred, false);

            const float s = 9.0f;
            juce::Path tri;
            tri.addTriangle (x - s, duckY - s * 0.6f, x + s, duckY - s * 0.6f, x, duckY + s * 0.8f);
            g.strokePath (tri, juce::PathStrokeType (line, juce::PathStrokeType::mitered));

            g.fillEllipse (x - 4.5f, nowY - 4.5f, 9.0f, 9.0f);
        }
    }

    void DynEqPanel::resized()
    {
        auto r = getLocalBounds().reduced (4, 4);

        // The cards: the five knobs as a die's (a corner each, one in the middle)
        constexpr int gap = 10, pad = 8, headH = 30, meterH = 8;
        const int bodyH = r.getHeight() - 2 * pad - headH - 6 - meterH - 8;
        int k = juce::jlimit (52, 84, (int) ((float) bodyH / 2.5f));
        k = juce::jmin (k, juce::jmax (44, (int) (((float) r.getWidth() * 0.55f - 3.0f * gap - 8.0f * pad) / 10.0f)));
        const int cardW = (int) std::round ((float) k * 2.5f) + 2 * pad;

        for (int b = 0; b < kBells; ++b)
        {
            auto& c = cards[(size_t) b];
            c.area = r.removeFromLeft (cardW);
            r.removeFromLeft (gap);
            auto in = c.area.reduced (pad);
            c.on.setBounds (in.removeFromTop (headH));
            in.removeFromTop (6);
            c.meter = in.removeFromTop (meterH).toFloat();
            in.removeFromTop (8);

            const int W = in.getWidth(), H = in.getHeight();
            const juce::Point<int> spot[5] = { { 0, 0 }, { W - k, 0 }, { (W - k) / 2, (H - k) / 2 }, { 0, H - k }, { W - k, H - k } };
            for (size_t i = 0; i < c.knobs.size() && i < 5; ++i)
                c.knobs[i]->setBounds (in.getX() + spot[i].x, in.getY() + spot[i].y, k, k);
        }

        // The curve: the rest, at full height
        r.removeFromLeft (8);
        plot = r.toFloat().reduced (6.0f, 0.0f).withTrimmedTop (8.0f).withTrimmedBottom (20.0f);
    }

    void DynEqPanel::mouseMove (const juce::MouseEvent& e)
    {
        const auto hit = plot.expanded (12.0f).contains (e.position) ? hitAt (e.position) : Hit {};
        setMouseCursor (hit.bell >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
        if (hit.bell != hoverBell) { hoverBell = hit.bell; repaint (plot.expanded (16.0f).getSmallestIntegerContainer()); }
    }

    void DynEqPanel::mouseDown (const juce::MouseEvent& e)
    {
        drag = plot.expanded (12.0f).contains (e.position) ? hitAt (e.position) : Hit {};
        // Held where it was grabbed: the handle moves as far as the pointer does
        dragFromY = e.position.y;
        grabOffset = drag.at - e.position;
        repaint();
    }

    void DynEqPanel::mouseDrag (const juce::MouseEvent& e)
    {
        if (drag.bell < 0) return;
        if (drag.handle == hBoth && std::abs (e.position.y - dragFromY) >= 3.0f)
            drag.handle = e.position.y < dragFromY ? hGain : hDuck;

        const auto at = e.position + grabOffset;
        setValue (bellParam (drag.bell, fFreq), (float) juce::roundToInt (juce::jlimit (kLowHz, kHighHz, hzOf (at.x))));
        if (drag.handle == hGain)      setGain (drag.bell, placeOf (at.y));
        else if (drag.handle == hDuck) setDuck (drag.bell, placeOf (at.y));
        repaint();
    }

    void DynEqPanel::mouseUp (const juce::MouseEvent&)
    {
        drag = {};
        repaint();
    }

    void DynEqPanel::mouseDoubleClick (const juce::MouseEvent& e)
    {
        const auto hit = hitAt (e.position);
        if (hit.bell < 0) return;
        const int b = hit.bell;
        // The ring: as it is (its Duck kept as far below as it was); the triangle: no ducking
        if (hit.handle == hDuck) setDuck (b, value (bellParam (b, fGain)));
        else
        {
            const float gain = value (bellParam (b, fGain)), duck = value (bellParam (b, fDuck));
            const float below = duck >= gain ? 0.0f : volDb (gain) - volDb (duck);
            setGain (b, 0.5f);
            setDuck (b, dbPlace (-below));
        }
        repaint();
    }

    void DynEqPanel::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
    {
        const auto hit = hitAt (e.position);
        if (hit.bell < 0 || w.deltaY == 0.0f) return;
        const int p = bellParam (hit.bell, fQ);
        setValue (p, juce::jlimit (0.3f, 6.0f, value (p) * (w.deltaY > 0.0f ? 1.08f : 1.0f / 1.08f)));
        repaint();
    }

    void DynEqPanel::timerCallback()
    {
        if (node() == nullptr) return;
        for (int b = 0; b < kBells; ++b)
        {
            auto& c = cards[(size_t) b];
            const bool on = value (bellParam (b, fOn)) >= 0.5f;
            if (c.on.getToggleState() != on) { c.on.setToggleState (on, juce::dontSendNotification); repaint (c.area); }
            for (auto& k : c.knobs) k->refresh();
            repaint (c.meter.expanded (3.0f).getSmallestIntegerContainer());
        }
        repaint (plot.expanded (16.0f, 16.0f).withTrimmedBottom (-20.0f).getSmallestIntegerContainer());
    }
}
