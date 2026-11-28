// D:\workspace\Fanan_web_hub\src\McpServer.h

#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>

//==============================================================================
/**
    Sonify for other AI apps: an MCP server (the Model Context Protocol, its Streamable HTTP
    transport, answering each POST with JSON) over Fanan AI's own tools (AiTools). An app on this
    computer (Claude Desktop, Claude Code, an IDE...) connects to http://127.0.0.1:<port>/mcp and
    drives Sonify with the same tools Fanan AI has: each call is one undo step, and what removes or
    deletes something the user made asks the user in Sonify's own question box, as for Fanan AI.

    Off unless the user turns it on (the AI panel's settings). It listens on this computer only
    (127.0.0.1), every request needs the token Sonify shows (Authorization: Bearer ...), and a
    request a web page sends (an Origin header that isn't this computer's) is turned away, so a
    site the user visits can't reach it.

    Its thread reads the requests; every tool runs on the message thread (Hooks::call), and the
    answer goes back when it's done.
*/
class McpServer final : private juce::Thread
{
public:
    struct Hooks
    {
        /** The tools for the model, as AiTools gives them: [{ name, description, input_schema }]. Message thread. */
        std::function<juce::var()> tools;

        /** Runs one; done (on the message thread) with its result, or { error }. Message thread. */
        std::function<void (const juce::String& name, const juce::var& input, std::function<void (const juce::var&)> done)> call;

        /** Something changed (it started, stopped or ran a call): for the page. Message thread. */
        std::function<void()> changed;
    };

    explicit McpServer (Hooks hooks);
    ~McpServer() override;

    /** Listens on 127.0.0.1 at the first free port from firstPort; false (with why) when it can't. */
    bool start (int firstPort, const juce::String& token, juce::String& why);
    void stop();

    bool isRunning() const noexcept             { return listener != nullptr; }
    int getPort() const noexcept                { return port; }
    int getCallCount() const noexcept           { return calls.load(); }
    juce::String getClientName() const;

    static constexpr int defaultPort = 8765;
    static constexpr int callTimeoutMs = 600000;   // a call waiting for the user's Yes, or a long render

private:
    void run() override;
    void serve (juce::StreamingSocket& client);
    juce::String answer (const juce::var& message, bool& isNotification);
    juce::var callTool (const juce::String& name, const juce::var& input);

    static void respond (juce::StreamingSocket& client, const juce::String& status, const juce::String& type,
                         const juce::String& body, const juce::String& extraHeaders = {});

    Hooks hooks;
    std::unique_ptr<juce::StreamingSocket> listener;
    int port = 0;
    juce::String token;
    juce::String toolsJson;           // tools/list's, made on the message thread at start
    std::atomic<int> calls { 0 };

    mutable std::mutex mutex;
    juce::String clientName;          // the app that connected last (initialize's clientInfo)
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (McpServer)
};
