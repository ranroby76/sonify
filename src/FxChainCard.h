// D:\workspace\Fanan_web_hub\src\FxChainCard.h
//
// The FX chain's card (MainFxChain.cpp): a plugin's screen lent from its window to a native
// window over its card in the page.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Plugin.h"

/** The whole of a native window drawn again now, its plugin's own child windows too (a VST3's
    editor draws in a window of its own inside it). MainFxChain.cpp. */
void fxChainRedrawWindow (void* nativeWindow);

//==============================================================================
/** One card's screen: what a plugin's window shows, lent to a native window of its own over the
    card (a child window of Sonify's, above the page). The window keeps its plugin; this only
    holds what it shows, and gives it back as it found it. */
class FxChainCard final : public juce::Component,
                          private juce::ComponentListener
{
public:
    FxChainCard (Plugin& p, juce::DocumentWindow& w, bool owns, bool fits)
        : plugin (&p), window (&w), ownsContent (owns), fitsContent (fits), drawsOwn (p.drawsOwnScreen())
    {
        setOpaque (true);
        setWantsKeyboardFocus (false);
        addAndMakeVisible (holder);

        content = w.getContentComponent();

        if (content != nullptr)
        {
            natural = content->getBounds().withZeroOrigin();
            w.setContentNonOwned (content, false);   // so taking it out doesn't delete it
            w.clearContentComponent();
            holder.addAndMakeVisible (*content);
            content->setTopLeftPosition (0, 0);
        }

        w.addComponentListener (this);
    }

    ~FxChainCard() override
    {
        giveBack();
    }

    bool isLent() const noexcept                   { return content != nullptr; }
    juce::Rectangle<int> getNaturalSize() const    { return natural; }
    Plugin* getPlugin() const noexcept             { return plugin; }

    /** Over its card: area (the card's screen, in the page's pixels) cut to visible (the row's
        part on view, the page's pixels too); scale its size. */
    void place (juce::Component& page, juce::Rectangle<int> area, juce::Rectangle<int> visible, float scale)
    {
        auto* peer = page.getPeer();
        const auto shown = area.getIntersection (visible);

        if (content == nullptr || peer == nullptr || shown.isEmpty())
        {
            setVisible (false);
            return;
        }

        if (! isOnDesktop() || parentWindow != peer->getNativeHandle())
        {
            removeFromDesktop();
            addToDesktop (0, peer->getNativeHandle());
            parentWindow = peer->getNativeHandle();
        }

        auto* top = page.getTopLevelComponent();
        const auto inWindow = top->getLocalArea (&page, shown);
        const auto cardInWindow = top->getLocalArea (&page, area);
        const bool appearing = ! isVisible();
        const bool moved = inWindow != getBounds() || cardInWindow - inWindow.getPosition() != holder.getBounds();
        setBounds (inWindow);
        holder.setBounds (cardInWindow - inWindow.getPosition());
        setScale (scale);
        setVisible (true);
        toFront (false);   // above the page, every time

        // A window laid over the page doesn't draw by itself until something on it changes (the
        // screen stayed black until the mouse moved over it): drawn now as it comes or moves, and
        // again as its window settles (the page's own drawing can cover it meanwhile).
        if (appearing || moved)
        {
            redrawAll();

            if (appearing)
                for (const int ms : { 60, 200, 600 })
                    juce::Timer::callAfterDelay (ms, [safe = juce::Component::SafePointer<FxChainCard> (this)]
                    {
                        if (safe != nullptr && safe->isVisible())
                            safe->redrawAll();
                    });
        }
    }

    void redrawAll()
    {
        repaint();

        if (auto* own = getPeer())
        {
            own->performAnyPendingRepaintsNow();
            fxChainRedrawWindow (own->getNativeHandle());
        }
    }

    void hideCard()   { setVisible (false); }

    /** What it showed, back in its window (hidden, as it was), at its own size. */
    void giveBack()
    {
        if (window != nullptr)
            window->removeComponentListener (this);

        if (content == nullptr)
            return;

        setScale (1.0f);
        holder.removeChildComponent (content);
        content->setBounds (natural);

        if (window != nullptr)
        {
            if (ownsContent)
                window->setContentOwned (content, fitsContent);
            else
                window->setContentNonOwned (content, fitsContent);
        }
        else if (ownsContent)
        {
            delete content.getComponent();
        }

        content = nullptr;
        setVisible (false);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff17181b));
    }

private:
    void setScale (float s)
    {
        if (content == nullptr || std::abs (s - shownScale) < 0.0005f)
            return;

        shownScale = s;

        // A plugin's own editor (a VST3's) draws itself: it's told the scale and sizes itself
        // to it. Sonify's own screens and JUCE plugins are drawn smaller.
        if (drawsOwn)
        {
            if (auto* editor = dynamic_cast<juce::AudioProcessorEditor*> (content.getComponent()))
                editor->setScaleFactor (s);
        }
        else
        {
            content->setTransform (juce::AffineTransform::scale (s));
        }
    }

    // Its window going (its plugin is): an editor the window owned goes now, while its plugin
    // is still here (a window's own parts have gone with it already).
    void componentBeingDeleted (juce::Component&) override
    {
        window = nullptr;

        if (content != nullptr && ownsContent)
        {
            holder.removeChildComponent (content);
            delete content.getComponent();
        }

        content = nullptr;
        setVisible (false);
    }

    struct Holder final : juce::Component {};

    Plugin* plugin = nullptr;
    juce::Component::SafePointer<juce::DocumentWindow> window;
    juce::Component::SafePointer<juce::Component> content;
    Holder holder;
    juce::Rectangle<int> natural;
    bool ownsContent = false, fitsContent = false, drawsOwn = false;
    float shownScale = 1.0f;
    void* parentWindow = nullptr;
};
