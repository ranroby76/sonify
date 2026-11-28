// D:\workspace\Fanan_web_hub\src\AiBrain.h

#pragma once

#include "FananServer.h"

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

#include <atomic>
#include <functional>
#include <memory>

//==============================================================================
/**
    Which AI answers Sonify AI: the choice in the AI Assistant's settings.

        Fanan AI        Fanan's server, with the Fanan account's credits (the default: as it
                        always was; nothing here takes part)
        Local model     an AI on this computer: Ollama, or any server that speaks the OpenAI
                        chat format (LM Studio, llama.cpp, Jan, vLLM...). Free, works offline
                        (the internet blocked too), and nothing leaves the computer
        Own key         the user's own Anthropic API key: straight to Anthropic, billed to their
                        own account, no Fanan credits

    It's the same assistant whichever answers: the same guide, the same tools, one undo step per
    request and the same Yes/No questions, since all of that happens here, in AiAgent and
    AiTools. Only each step's call to the model goes elsewhere: FananServer::chat hands it here
    (ChatRoute) when the choice isn't Fanan AI.

    What stays with Fanan AI whatever the choice: the Plugins Creator Studio's builder (its own
    stellaChat route), and with a local model the Device Studio (mode "device": it writes code,
    which a small model does badly), voice control's words (its own route) and the phone remote's
    link (Fanan's site).

    A step keeps Fanan's request format both ways ({ system, tools, messages, max_tokens, mode }
    in, { ok, content, stop, reply } out, Anthropic's blocks): the local route turns it into the
    OpenAI format and back; the own-key route sends it to Anthropic almost as it is.

    The settings are kept in Sonify's AI settings file (MainComponent), the key included; the
    page is told only whether there's a key and its last four characters.

    Network waits happen on its own threads; every answer arrives on the message thread.
*/
class AiBrain final : public FananServer::ChatRoute
{
public:
    enum class Kind { fanan, local, ownKey };

    /** The local server's kind: how it's spoken to. */
    enum class LocalServer { ollama, openAi };

    struct Settings
    {
        Kind kind = Kind::fanan;
        LocalServer localServer = LocalServer::ollama;
        juce::String localUrl;          // empty: the kind's usual address on this computer
        juce::String localModel;        // as the server names it ("qwen3:30b", ...)
        int localContext = 32768;       // the room the model is given (Ollama's num_ctx)
        juce::String apiKey;            // the user's own Anthropic key

        juce::var toVar (bool withKey) const;
        static Settings fromVar (const juce::var& saved);
    };

    AiBrain();
    ~AiBrain() override;

    void setSettings (const Settings& newSettings);
    Settings getSettings() const;

    /** Sonify's "Block internet": the own key needs the internet, a local model doesn't. */
    void setBlocked (bool shouldBlock)                  { blocked.store (shouldBlock); }

    /** What the page shows: { kind, label, localServer, localUrl, localModel, localContext, hasKey,
        keyHint, why }. why: what keeps it from working now (empty when it can). */
    juce::var getState() const;

    /** The models the local server has: the answer holds { models: [names] }. */
    void listLocalModels (FananServer::Done done);

    /** One tiny request to the chosen AI ("Say OK."), timed: the answer holds { reply, seconds }. */
    void test (FananServer::Done done);

    // FananServer::ChatRoute
    bool takes (const juce::String& mode) const override;
    void chat (const juce::var& request, FananServer::Done done) override;
    juce::String whyNotSent() const override;

    static juce::String kindName (Kind kind);
    static Kind kindFromName (const juce::String& name);

    /** The usual address of each kind of local server on this computer. */
    static juce::String defaultUrl (LocalServer server);

    /** The Anthropic models the own key asks, by Fanan's mode: the same as Fanan's server. */
    static juce::String modelForMode (const juce::String& mode);

    static constexpr int localTimeoutMs = 10 * 60 * 1000;   // a local model loads, then answers slowly
    static constexpr int keyTimeoutMs = 5 * 60 * 1000;
    static constexpr int listTimeoutMs = 8000;
    static constexpr const char* anthropicVersion = "2026-10-21";

private:
    struct Response
    {
        bool connected = false;
        int status = 0;
        juce::String text;
        juce::var body;
    };

    juce::String localAddress() const;
    Response send (const juce::URL& url, const juce::String& headers, int timeoutMs, bool isPost);

    juce::var askLocal (const juce::var& request, const Settings& now, juce::Result& result);
    juce::var askAnthropic (const juce::var& request, const Settings& now, juce::Result& result);

    void deliver (std::function<void()> fn);

    mutable juce::CriticalSection lock;
    Settings settings;   // under lock
    std::atomic<bool> blocked { false };

    juce::CriticalSection streamsLock;
    juce::Array<juce::WebInputStream*> activeStreams;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    juce::ThreadPool workers { juce::ThreadPoolOptions{}.withThreadName ("Sonify AI model").withNumberOfThreads (2) };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AiBrain)
};
