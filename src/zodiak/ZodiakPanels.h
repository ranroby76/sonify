// D:\workspace\Fanan_web_hub\src\zodiak\ZodiakPanels.h
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include <memory>
#include <vector>
#include "ZodiakWidgets.h"
#include "ZodiakChrome.h"
#include "PluginProcessor.h"


//==============================================================================
//  ZodiakPanels.h  —  the small windows and parts Zodiak's pages share:
//
//      SwitchButton    an effect's ON / OFF, in letters that can be read
//      InsertPanel     a master's built-in VST FX's window (its e), as the Live Show's effects
//      DynEqPanel      the Dyn EQ node's settings: the Live Show's dynamic EQ,
//                      its four bells on the curve (dragged: where and how loud),
//                      each point's knobs, the key meters
//
//  Message thread only.
//==============================================================================

namespace zodiak::ui
{
    //==========================================================================
    //  An effect's switch: ON (lit) or OFF, in letters that can be read
    //==========================================================================
    class SwitchButton final : public juce::Button
    {
    public:
        SwitchButton() : juce::Button ("switch")     { setClickingTogglesState (true); }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto b = getLocalBounds().toFloat().reduced (2.0f);
            const bool on = getToggleState();
            g.setColour (on ? win::led.withMultipliedBrightness (down ? 0.8f : 1.0f) : (over ? win::well.brighter (0.08f) : win::well));
            g.fillRoundedRectangle (b, 8.0f);
            g.setColour (on ? win::led.brighter (0.3f) : juce::Colour (0xFF4A4F57));
            g.drawRoundedRectangle (b.reduced (0.8f), 8.0f, 1.6f);
            g.setColour (on ? juce::Colours::black : win::label);
            g.setFont (font (26.0f, true));
            g.drawText (on ? "ON" : "OFF", getLocalBounds(), juce::Justification::centred, false);
        }
    };

    //==========================================================================
    //  A master's built-in VST FX, as the Live Show studio's effects page has
    //  it: its switch and what it does on top, its knobs, beside them its
    //  display (Drive: its curve; Stereo Width: the goniometer; Limiter: its
    //  last ten seconds), under them its meter
    //==========================================================================
    class InsertPanel final : public juce::Component,
                              private juce::Timer
    {
    public:
        InsertPanel (inserts::BuiltIn& insert, std::atomic<bool>& insertOn);
        ~InsertPanel() override;

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        void timerCallback() override;
        void paintDisplay (juce::Graphics&, juce::Rectangle<float>) const;
        void paintMeter (juce::Graphics&) const;

        inserts::BuiltIn& fx;
        std::atomic<bool>& on;
        const juce::Colour colour;
        juce::TextButton onBtn { "On" };
        juce::String about, meterName;
        std::vector<std::unique_ptr<ZodiakKnob>> knobs;
        juce::Rectangle<int> top, knobArea, display, meterRow;

        // What the meters show (falling back gently, so they can be read)
        float meterShown = 0.0f, correlation = 1.0f;
        std::array<float, LiveShow::MasterEffects::stereoPoints> mids {}, sides {};
        static constexpr int kHistory = 300;                     // ten seconds at 30 a second
        std::array<float, kHistory> histIn {}, histRed {};
        int histAt = 0;
    };

    //==========================================================================
    //  The Dyn EQ's settings: its four bells side by side on the left (each its
    //  switch, its key meter and five knobs as a die's five), the curve on the
    //  right at full height, where each bell's ring is its Gain and its
    //  triangle its Duck, both dragged across for its frequency
    //==========================================================================
    class DynEqPanel final : public juce::Component,
                             private juce::Timer
    {
    public:
        DynEqPanel (ZodiakProcessor& p, int channel, int nodeUid);
        ~DynEqPanel() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    private:
        static constexpr int kBells = 4;
        static constexpr int kBellFields = 9;             // On Freq Q Gain Duck Thresh Ratio Attack Release
        enum Field { fOn = 0, fFreq, fQ, fGain, fDuck, fThresh, fRatio, fAttack, fRelease };
        enum Handle { hNone = -1, hGain = 0, hDuck = 1, hBoth = 2 };

        struct Card
        {
            juce::TextButton on;
            std::vector<std::unique_ptr<ZodiakKnob>> knobs;    // Q, Thresh, Ratio, Attack, Release
            juce::Rectangle<int> area;
            juce::Rectangle<float> meter;
            juce::Colour colour;
        };

        struct Hit { int bell = -1; Handle handle = hNone; juce::Point<float> at; };

        graph::Node* node() const;
        float value (int p) const;
        void  setValue (int p, float v);
        static int bellParam (int bell, int field) noexcept   { return bell * kBellFields + field; }

        float xOf (float hz) const noexcept;
        float hzOf (float x) const noexcept;
        float yOf (float place) const noexcept;        // a level as a track's Volume has it (0 silence, 0.5 as it is)
        float placeOf (float y) const noexcept;
        float yOfDb (float db) const noexcept;
        float responseDb (float hz, bool live) const;
        Hit   hitAt (juce::Point<float> at) const;
        void  setGain (int bell, float place);
        void  setDuck (int bell, float place);

        void timerCallback() override;

        ZodiakProcessor& proc;
        const int ch, uid;
        std::array<Card, kBells> cards;
        juce::Rectangle<float> plot;
        Hit drag;
        float dragFromY = 0.0f;
        juce::Point<float> grabOffset;
        int hoverBell = -1;
    };

    //==========================================================================
    //  The text of a channel setting
    //==========================================================================
    juce::String chanText (int param, float v);

    /** A knob on one setting (an atomic), in its 0..1. */
    void bindKnob (ZodiakKnob& k, std::atomic<float>& value, float min, float max, float def, float skew, bool stepped,
                   std::function<juce::String (float)> text);
}
