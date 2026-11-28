// D:\workspace\Fanan_web_hub\src\MainFxChain.cpp
//
// The FX chain (the studio's fifth bottom panel, beside the Editor, the Audio Editor and the
// Console; hub-fxchain.js): the selected channel's MIDI FX and inserts in a row, each showing its
// own screen, smaller so it fits the panel's height; more than fit scroll sideways.
//
// The page lays the row out (a card a device, scrolled sideways) and draws what it can itself:
// the MIDI FX's controls. A plugin whose screen is a window of Sonify's lends what that window
// shows to a native window laid over its card (as the Creator's studio is laid over the page),
// drawn smaller: Sonify's own panels and JUCE plugins by a transform, a VST3's editor by its own
// scale factor. While it's lent its window stays hidden; it goes back to its window when its
// card goes (another channel selected, the panel closed, the plugin removed) or the window opens
// (Hub.openScreen: openPluginScreen takes it back first).
//
// Page events:
//   fxChainInfo {channel}      Sonify answers fxChain {channel, frozen, items: [{slot, kind, width,
//                              height}]}: kind "lent" (shown on its card, at width x height),
//                              "window" (its own window is open: the card offers to bring it here),
//                              "page" (a WCLAP's page, or the generic controls: opened in their
//                              window) or "outside" (a screen Sonify can't borrow, a native CLAP's)
//   fxChainPlace {channel, clip {x, y, width, height}, cards: [{slot, x, y, width, height, scale}]}
//                              where the cards' screens go (the page's pixels); the row's visible
//                              part (clip) cuts them. No cards: none shown, all given back.
//                              hidden: the screens hidden but kept lent (a menu or a dialog of the
//                              page over them, another studio in front).
//   fxChainHere {channel, slot}   its window closed, its screen on its card instead.
//   fxChainShown {channel}     the channel the panel shows now (-1: closed). A plugin put on that
//                              channel then shows on its card, not in a window of its own.

#include "MainComponent.h"
#include "FxChainCard.h"

#include <set>

namespace
{
    template <typename Handler>
    std::function<void (const juce::var&)> afterFxChainEvent (MainComponent* owner, Handler handler)
    {
        // As every page event: after WebView2's own callback has returned (see afterEvent).
        return [safe = juce::Component::SafePointer<MainComponent> (owner), handler = std::move (handler)] (const juce::var& event)
        {
            juce::MessageManager::callAsync ([safe, handler, event]
            {
                if (safe != nullptr)
                    handler (event);
            });
        };
    }

    juce::Rectangle<int> rectOf (const juce::var& v)
    {
        return { static_cast<int> (v.getProperty ("x", 0)), static_cast<int> (v.getProperty ("y", 0)),
                 static_cast<int> (v.getProperty ("width", 0)), static_cast<int> (v.getProperty ("height", 0)) };
    }
}

/** The cards lent now, by slot, for one channel. */
struct MainComponent::FxChain
{
    int channel = -1;
    std::map<int, std::unique_ptr<FxChainCard>> cards;

    void giveBackAll()
    {
        cards.clear();   // each gives its screen back as it goes
        channel = -1;
    }
};

#if JUCE_WINDOWS
extern "C" __declspec(dllimport) int __stdcall RedrawWindow (struct HWND__*, const void*, struct HRGN__*, unsigned int);
#endif

void fxChainRedrawWindow (void* nativeWindow)
{
   #if JUCE_WINDOWS
    // RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW
    if (nativeWindow != nullptr)
        RedrawWindow (static_cast<struct HWND__*> (nativeWindow), nullptr, nullptr, 0x0001 | 0x0004 | 0x0080 | 0x0100);
   #else
    juce::ignoreUnused (nativeWindow);
   #endif
}

//==============================================================================
juce::WebBrowserComponent::Options MainComponent::withFxChainEvents (juce::WebBrowserComponent::Options options)
{
    return options
        .withEventListener ("fxChainInfo", afterFxChainEvent (this, [this] (const juce::var& event)
        {
            pushFxChain (static_cast<int> (event.getProperty ("channel", -1)));
        }))
        .withEventListener ("fxChainPlace", afterFxChainEvent (this, [this] (const juce::var& event)
        {
            placeFxChain (event);
        }))
        .withEventListener ("fxChainShown", afterFxChainEvent (this, [this] (const juce::var& event)
        {
            fxChainShownChannel = static_cast<int> (event.getProperty ("channel", -1));
        }))
        .withEventListener ("fxChainHere", afterFxChainEvent (this, [this] (const juce::var& event)
        {
            const auto channel = static_cast<int> (event.getProperty ("channel", -1));

            if (auto* plugin = engine.getPlugin (channel, static_cast<int> (event.getProperty ("slot", -1))))
                plugin->hideNativeScreen();

            pushFxChain (channel);
        }));
}

/** A channel's insert ids, in order (Main's too). */
std::vector<int> MainComponent::fxChainSlots (int channel)
{
    std::vector<int> slots;
    const auto* track = channel != AudioEngine::mainChannel ? engine.findTrack (channel) : nullptr;
    const auto& chain = track != nullptr ? track->inserts : engine.getMainInserts();

    if (channel != AudioEngine::mainChannel && track == nullptr)
        return slots;

    for (int i = 0; i < chain.size(); ++i)
        if (auto* insert = chain.at (i); insert != nullptr && insert->plugin != nullptr)
            slots.push_back (insert->id);

    return slots;
}

void MainComponent::pushFxChain (int channel)
{
    if (webView == nullptr || channel < 0)
        return;

    if (fxChain == nullptr)
        fxChain = std::make_shared<FxChain>();

    juce::DynamicObject::Ptr reply (new juce::DynamicObject());
    reply->setProperty ("channel", channel);

    const auto* track = channel != AudioEngine::mainChannel ? engine.findTrack (channel) : nullptr;
    const bool frozen = track != nullptr && (track->isFrozen() || engine.isFreezeRendering (channel));
    reply->setProperty ("frozen", frozen);

    juce::Array<juce::var> items;

    for (const auto slot : frozen ? std::vector<int>() : fxChainSlots (channel))
    {
        auto* plugin = engine.getPlugin (channel, slot);

        if (plugin == nullptr)
            continue;

        juce::DynamicObject::Ptr item (new juce::DynamicObject());
        item->setProperty ("slot", slot);
        juce::String kind = "page";
        juce::Rectangle<int> size;

        if (plugin->getScreenKind() == Plugin::ScreenKind::native)
        {
            const auto lent = fxChain->channel == channel ? fxChain->cards.find (slot) : fxChain->cards.end();

            if (lent != fxChain->cards.end() && lent->second->isLent())
            {
                kind = "lent";
                size = lent->second->getNaturalSize();
            }
            else
            {
                bool owns = false, fits = false;
                auto* window = plugin->getScreenWindow (channelName (channel) + " - " + plugin->getDescriptor().name, owns, fits);
                auto* content = window != nullptr ? window->getContentComponent() : nullptr;

                if (content == nullptr)
                    kind = "outside";
                else
                {
                    kind = window->isVisible() ? "window" : "lent";
                    size = content->getBounds();
                }
            }
        }

        item->setProperty ("kind", kind);
        item->setProperty ("width", size.getWidth());
        item->setProperty ("height", size.getHeight());
        items.add (juce::var (item.get()));
    }

    reply->setProperty ("items", items);
    webView->emitEventIfBrowserIsVisible ("fxChain", juce::var (reply.get()));
}

void MainComponent::placeFxChain (const juce::var& event)
{
    if (fxChain == nullptr)
        fxChain = std::make_shared<FxChain>();

    // Stepping aside for the page (its menu or dialog, another studio): lent still.
    if (static_cast<bool> (event.getProperty ("hidden", false)))
    {
        for (auto& [slot, card] : fxChain->cards)
            card->hideCard();

        return;
    }

    const auto channel = static_cast<int> (event.getProperty ("channel", -1));
    const auto* cards = event.getProperty ("cards", {}).getArray();
    const auto* track = channel != AudioEngine::mainChannel ? engine.findTrack (channel) : nullptr;

    // Another channel, none, or a frozen one: every screen back where it was.
    if (channel != fxChain->channel || cards == nullptr || cards->isEmpty()
        || (track != nullptr && (track->isFrozen() || engine.isFreezeRendering (channel))))
    {
        fxChain->giveBackAll();

        if (cards == nullptr || cards->isEmpty() || channel < 0)
            return;
    }

    fxChain->channel = channel;
    const auto visible = rectOf (event.getProperty ("clip", {}));   // the page's pixels, as the cards' are
    std::set<int> wanted;
    bool changed = false;

    for (const auto& card : *cards)
    {
        const auto slot = static_cast<int> (card.getProperty ("slot", -1));
        auto* plugin = engine.getPlugin (channel, slot);

        if (plugin == nullptr || plugin->getScreenKind() != Plugin::ScreenKind::native)
            continue;

        wanted.insert (slot);
        auto existing = fxChain->cards.find (slot);

        // A plugin that took this slot's place (replaced): the old one's screen goes back first.
        if (existing != fxChain->cards.end() && existing->second->getPlugin() != plugin)
        {
            fxChain->cards.erase (existing);
            existing = fxChain->cards.end();
        }

        if (existing == fxChain->cards.end())
        {
            bool owns = false, fits = false;
            auto* window = plugin->getScreenWindow (channelName (channel) + " - " + plugin->getDescriptor().name, owns, fits);

            // Its own window is open: it stays there (the card offers to bring it here).
            if (window == nullptr || window->isVisible() || window->getContentComponent() == nullptr)
                continue;

            existing = fxChain->cards.emplace (slot, std::make_unique<FxChainCard> (*plugin, *window, owns, fits)).first;
            changed = true;
        }

        const auto scale = juce::jlimit (0.1f, 1.0f, static_cast<float> (static_cast<double> (card.getProperty ("scale", 1.0))));
        existing->second->place (*this, rectOf (card), visible, scale);
    }

    for (auto it = fxChain->cards.begin(); it != fxChain->cards.end();)
    {
        if (wanted.count (it->first) == 0)
        {
            it = fxChain->cards.erase (it);
            changed = true;
        }
        else
        {
            ++it;
        }
    }

    if (changed)
        pushFxChain (channel);
}

void MainComponent::giveBackFxChainScreen (int channel, int slot)
{
    if (fxChain == nullptr || fxChain->channel != channel)
        return;

    if (const auto it = fxChain->cards.find (slot); it != fxChain->cards.end())
    {
        fxChain->cards.erase (it);
        pushFxChain (channel);
    }
}

void MainComponent::closeFxChain()
{
    if (fxChain != nullptr)
        fxChain->giveBackAll();
}
