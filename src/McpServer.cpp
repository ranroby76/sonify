// D:\workspace\Fanan_web_hub\src\McpServer.cpp

#include "McpServer.h"

namespace
{
    constexpr int maxHeaderBytes = 32 * 1024;
    constexpr int maxBodyBytes = 4 * 1024 * 1024;
    constexpr int readTimeoutMs = 10000;

    juce::var object()
    {
        return juce::var (new juce::DynamicObject());
    }

    juce::var rpcError (const juce::var& id, int code, const juce::String& message)
    {
        auto error = object();
        error.getDynamicObject()->setProperty ("code", code);
        error.getDynamicObject()->setProperty ("message", message);

        auto reply = object();
        reply.getDynamicObject()->setProperty ("jsonrpc", "2.0");
        reply.getDynamicObject()->setProperty ("id", id);
        reply.getDynamicObject()->setProperty ("error", error);
        return reply;
    }

    juce::var rpcResult (const juce::var& id, const juce::var& result)
    {
        auto reply = object();
        reply.getDynamicObject()->setProperty ("jsonrpc", "2.0");
        reply.getDynamicObject()->setProperty ("id", id);
        reply.getDynamicObject()->setProperty ("result", result);
        return reply;
    }

    /** Whether a request's Origin (a web page's) is this computer's own; none is fine (an app). */
    bool originAllowed (const juce::String& origin)
    {
        if (origin.isEmpty() || origin == "null")
            return origin.isEmpty();

        const auto host = origin.fromFirstOccurrenceOf ("://", false, false).upToFirstOccurrenceOf ("/", false, false)
                                .upToLastOccurrenceOf (":", false, false);
        const auto bare = host.isNotEmpty() ? host : origin.fromFirstOccurrenceOf ("://", false, false);
        return bare == "127.0.0.1" || bare == "localhost" || bare == "[::1]";
    }

    /** Both strings compared in the same time whatever they hold (the token). */
    bool sameSecret (const juce::String& a, const juce::String& b)
    {
        const auto x = a.toUTF8();
        const auto y = b.toUTF8();
        const auto lengthA = std::strlen (x.getAddress()), lengthB = std::strlen (y.getAddress());
        unsigned char difference = lengthA == lengthB ? 0 : 1;

        for (size_t i = 0; i < lengthA; ++i)
            difference |= static_cast<unsigned char> (x.getAddress()[i] ^ (i < lengthB ? y.getAddress()[i] : 0));

        return difference == 0 && lengthA > 0;
    }
}

//==============================================================================
McpServer::McpServer (Hooks h) : juce::Thread ("Sonify MCP"), hooks (std::move (h))
{
}

McpServer::~McpServer()
{
    *alive = false;
    stop();
}

bool McpServer::start (int firstPort, const juce::String& newToken, juce::String& why)
{
    stop();

    if (newToken.length() < 16)
    {
        why = "No token to ask for.";
        return false;
    }

    token = newToken;

    // tools/list, in MCP's shape: inputSchema for input_schema.
    juce::Array<juce::var> tools;

    if (hooks.tools != nullptr)
        if (const auto* list = hooks.tools().getArray())
            for (const auto& definition : *list)
            {
                auto tool = object();
                tool.getDynamicObject()->setProperty ("name", definition.getProperty ("name", {}));
                tool.getDynamicObject()->setProperty ("description", definition.getProperty ("description", {}));
                tool.getDynamicObject()->setProperty ("inputSchema", definition.getProperty ("input_schema", {}));
                tools.add (tool);
            }

    auto result = object();
    result.getDynamicObject()->setProperty ("tools", tools);
    toolsJson = juce::JSON::toString (result, true);

    for (int candidate = firstPort; candidate < firstPort + 10; ++candidate)
    {
        auto socket = std::make_unique<juce::StreamingSocket>();

        if (socket->createListener (candidate, "127.0.0.1"))
        {
            listener = std::move (socket);
            port = candidate;
            startThread();
            return true;
        }
    }

    why = "No free port from " + juce::String (firstPort) + " to " + juce::String (firstPort + 9) + ".";
    return false;
}

void McpServer::stop()
{
    if (listener != nullptr)
        listener->close();

    stopThread (4000);
    listener = nullptr;
    port = 0;
}

juce::String McpServer::getClientName() const
{
    const std::lock_guard<std::mutex> lock (mutex);
    return clientName;
}

void McpServer::run()
{
    while (! threadShouldExit() && listener != nullptr)
    {
        std::unique_ptr<juce::StreamingSocket> client (listener->waitForNextConnection());

        if (client == nullptr || threadShouldExit())
            break;

        serve (*client);
        client->close();
    }
}

//==============================================================================
void McpServer::serve (juce::StreamingSocket& client)
{
    juce::MemoryBlock received;
    int headerEnd = -1;

    while (headerEnd < 0 && received.getSize() < (size_t) maxHeaderBytes)
    {
        if (client.waitUntilReady (true, readTimeoutMs) != 1)
            return;

        char chunk[4096];
        const auto got = client.read (chunk, (int) sizeof (chunk), false);

        if (got <= 0)
            return;

        received.append (chunk, (size_t) got);
        headerEnd = received.toString().indexOf ("\r\n\r\n");
    }

    if (headerEnd < 0)
        return;

    const auto all = received.toString();
    const auto lines = juce::StringArray::fromLines (all.substring (0, headerEnd));
    const auto requestLine = juce::StringArray::fromTokens (lines[0], " ", "");
    const auto method = requestLine[0].toUpperCase();
    const auto path = requestLine[1].upToFirstOccurrenceOf ("?", false, false);

    int contentLength = 0;
    juce::String origin, authorization, host;

    for (int i = 1; i < lines.size(); ++i)
    {
        const auto value = lines[i].fromFirstOccurrenceOf (":", false, false).trim();

        if (lines[i].startsWithIgnoreCase ("content-length:"))  contentLength = value.getIntValue();
        if (lines[i].startsWithIgnoreCase ("origin:"))          origin = value;
        if (lines[i].startsWithIgnoreCase ("authorization:"))   authorization = value;
        if (lines[i].startsWithIgnoreCase ("host:"))            host = value;
    }

    // A web page reaching for it (or a name that points here from elsewhere) is turned away.
    const auto hostName = host.upToLastOccurrenceOf (":", false, false);

    if (! originAllowed (origin) || (host.isNotEmpty() && hostName != "127.0.0.1" && hostName != "localhost"))
        return respond (client, "403 Forbidden", "text/plain; charset=utf-8", "Only apps on this computer can use Sonify's MCP server.");

    if (path != "/mcp")
        return respond (client, "404 Not Found", "text/plain; charset=utf-8", "Sonify's MCP server is at /mcp.");

    if (! sameSecret (authorization.fromFirstOccurrenceOf ("Bearer ", false, true).trim(), token))
        return respond (client, "401 Unauthorized", "text/plain; charset=utf-8",
                        "Sonify needs its token: Authorization: Bearer <the token shown in Sonify's AI settings>.",
                        "WWW-Authenticate: Bearer\r\n");

    if (method == "GET")
        return respond (client, "405 Method Not Allowed", "text/plain; charset=utf-8", "This server answers each POST; it has no event stream.", "Allow: POST, DELETE\r\n");

    if (method == "DELETE")
        return respond (client, "200 OK", "text/plain; charset=utf-8", "");

    if (method != "POST")
        return respond (client, "405 Method Not Allowed", "text/plain; charset=utf-8", "POST only.", "Allow: POST, DELETE\r\n");

    if (contentLength <= 0 || contentLength > maxBodyBytes)
        return respond (client, "413 Payload Too Large", "text/plain; charset=utf-8", "A request of up to 4 MB.");

    juce::MemoryBlock body (received.begin() + headerEnd + 4, received.getSize() - (size_t) (headerEnd + 4));

    while ((int) body.getSize() < contentLength)
    {
        if (client.waitUntilReady (true, readTimeoutMs) != 1)
            return;

        char chunk[4096];
        const auto got = client.read (chunk, juce::jmin ((int) sizeof (chunk), contentLength - (int) body.getSize()), false);

        if (got <= 0)
            return;

        body.append (chunk, (size_t) got);
    }

    const auto message = juce::JSON::parse (body.toString());

    if (! message.isObject() && ! message.isArray())
        return respond (client, "400 Bad Request", "application/json", juce::JSON::toString (rpcError ({}, -32700, "That isn't JSON."), true));

    // One message, or a batch of them.
    bool onlyNotifications = true;
    juce::String reply;

    if (const auto* batch = message.getArray())
    {
        juce::StringArray replies;

        for (const auto& item : *batch)
        {
            bool notification = false;
            const auto one = answer (item, notification);

            if (! notification)
            {
                replies.add (one);
                onlyNotifications = false;
            }
        }

        reply = "[" + replies.joinIntoString (",") + "]";
    }
    else
    {
        reply = answer (message, onlyNotifications);
    }

    if (onlyNotifications)
        return respond (client, "202 Accepted", "text/plain; charset=utf-8", "");

    respond (client, "200 OK", "application/json; charset=utf-8", reply);
}

juce::String McpServer::answer (const juce::var& message, bool& isNotification)
{
    const auto method = message.getProperty ("method", {}).toString();
    isNotification = ! message.hasProperty ("id");

    if (isNotification)
        return {};

    const auto id = message.getProperty ("id", {});
    const auto params = message.getProperty ("params", {});

    if (method == "initialize")
    {
        {
            const std::lock_guard<std::mutex> lock (mutex);
            clientName = params.getProperty ("clientInfo", {}).getProperty ("name", "An app").toString().substring (0, 60);
        }

        const auto asked = params.getProperty ("protocolVersion", {}).toString();

        auto capabilities = object();
        auto toolsCapability = object();
        toolsCapability.getDynamicObject()->setProperty ("listChanged", false);
        capabilities.getDynamicObject()->setProperty ("tools", toolsCapability);

        auto info = object();
        info.getDynamicObject()->setProperty ("name", "sonify");
        info.getDynamicObject()->setProperty ("title", "Sonify");
        info.getDynamicObject()->setProperty ("version", juce::String (JUCE_APPLICATION_VERSION_STRING));

        auto result = object();
        result.getDynamicObject()->setProperty ("protocolVersion", asked.isNotEmpty() ? asked : juce::String ("2025-06-18"));
        result.getDynamicObject()->setProperty ("capabilities", capabilities);
        result.getDynamicObject()->setProperty ("serverInfo", info);
        result.getDynamicObject()->setProperty ("instructions",
            "Sonify is a DAW. These are the tools its own assistant, Fanan AI, drives it with: call get_song first (the song, its tracks with ids, "
            "and what the user has selected), then act. Positions are in bars from 1 and beats (quarter notes), volumes in dB. Each call is one "
            "undo step in Sonify. Removing or deleting something the user made asks the user in Sonify; when they say no, don't ask again.");

        juce::MessageManager::callAsync ([stillHere = alive, changed = hooks.changed] { if (*stillHere && changed) changed(); });
        return juce::JSON::toString (rpcResult (id, result), true);
    }

    if (method == "ping")
        return juce::JSON::toString (rpcResult (id, object()), true);

    if (method == "tools/list")
        return juce::JSON::toString (rpcResult (id, juce::JSON::parse (toolsJson)), true);

    if (method == "tools/call")
    {
        const auto name = params.getProperty ("name", {}).toString();
        const auto outcome = callTool (name, params.getProperty ("arguments", object()));
        const bool failed = outcome.hasProperty ("error");

        auto text = object();
        text.getDynamicObject()->setProperty ("type", "text");
        text.getDynamicObject()->setProperty ("text", outcome.isString() ? outcome.toString() : juce::JSON::toString (outcome, true));

        auto result = object();
        result.getDynamicObject()->setProperty ("content", juce::Array<juce::var> { text });
        result.getDynamicObject()->setProperty ("isError", failed);
        return juce::JSON::toString (rpcResult (id, result), true);
    }

    return juce::JSON::toString (rpcError (id, -32601, "Sonify doesn't do " + method + "."), true);
}

juce::var McpServer::callTool (const juce::String& name, const juce::var& input)
{
    if (hooks.call == nullptr)
        return juce::JSON::parse ("{\"error\":\"Sonify can't run tools now.\"}");

    struct Waiting
    {
        juce::WaitableEvent done;
        juce::var result;
    };

    auto waiting = std::make_shared<Waiting>();

    juce::MessageManager::callAsync ([stillHere = alive, call = hooks.call, changed = hooks.changed, name, input, waiting, this]
    {
        if (! *stillHere)
        {
            waiting->done.signal();
            return;
        }

        ++calls;
        call (name, input, [stillHere, changed, waiting] (const juce::var& result)
        {
            waiting->result = result;
            waiting->done.signal();

            if (*stillHere && changed)
                changed();
        });
    });

    // In short waits, so Sonify closing (stop) isn't held up by a call waiting for the user.
    for (int waited = 0; ! waiting->done.wait (200); waited += 200)
    {
        if (threadShouldExit() || ! *alive)
            return juce::JSON::parse ("{\"error\":\"Sonify closed.\"}");

        if (waited >= callTimeoutMs)
            return juce::JSON::parse ("{\"error\":\"Sonify took too long (it may be waiting for the user).\"}");
    }

    if (waiting->result.isVoid())
        return juce::JSON::parse ("{\"error\":\"Sonify closed.\"}");

    return waiting->result;
}

void McpServer::respond (juce::StreamingSocket& client, const juce::String& status, const juce::String& type,
                         const juce::String& body, const juce::String& extraHeaders)
{
    const auto utf8 = body.toUTF8();
    const auto length = (int) std::strlen (utf8.getAddress());

    juce::String head;
    head << "HTTP/1.1 " << status << "\r\n"
         << "Content-Type: " << type << "\r\n"
         << "Content-Length: " << length << "\r\n"
         << "Cache-Control: no-store\r\n"
         << extraHeaders
         << "Connection: close\r\n\r\n";

    const auto headBytes = head.toUTF8();

    if (client.write (headBytes.getAddress(), (int) std::strlen (headBytes.getAddress())) < 0)
        return;

    for (int done = 0; done < length;)
    {
        const auto wrote = client.write (utf8.getAddress() + done, juce::jmin (65536, length - done));

        if (wrote <= 0)
            return;

        done += wrote;
    }
}
