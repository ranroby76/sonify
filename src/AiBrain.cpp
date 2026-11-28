// D:\workspace\Fanan_web_hub\src\AiBrain.cpp

#include "AiBrain.h"

namespace
{
    juce::var object()   { return juce::var (new juce::DynamicObject()); }

    void set (juce::var& target, const juce::Identifier& name, const juce::var& value)
    {
        if (auto* fields = target.getDynamicObject())
            fields->setProperty (name, value);
    }

    juce::var textBlock (const juce::String& text)
    {
        auto block = object();
        set (block, "type", "text");
        set (block, "text", text);
        return block;
    }

    // Who the assistant is, before Sonify's own guide (Fanan's server puts Fanan's persona there).
    const char* persona =
        "You are Sonify AI, the assistant inside Sonify, a music studio (DAW) by Fanan.\n"
        "You work in the user's song with Sonify's tools: tracks, instruments and effects, notes and clips, the mix and plugin settings.\n"
        "Act first: when the user asks for something, do it right away with sensible choices, then say briefly what you did. "
        "Ask a question only when you truly can't go on without the answer. Keep replies short.\n"
        "Call only the tools you are given, by their exact names, with the fields each one's schema asks for.";

    /** A system field's text: Fanan's format sends blocks ([{ type: text, text }]) or a string. */
    juce::String systemText (const juce::var& system)
    {
        if (const auto* blocks = system.getArray())
        {
            juce::StringArray parts;

            for (const auto& block : *blocks)
                parts.add (block.getProperty ("text", {}).toString());

            return parts.joinIntoString ("\n\n");
        }

        return system.toString();
    }

    /** A tool result's content as plain text (a string, or text blocks). */
    juce::String resultText (const juce::var& content)
    {
        if (const auto* blocks = content.getArray())
        {
            juce::StringArray parts;

            for (const auto& block : *blocks)
            {
                const auto type = block.getProperty ("type", {}).toString();
                parts.add (type == "text" ? block.getProperty ("text", {}).toString() : juce::String ("[" + type + " left out]"));
            }

            return parts.joinIntoString ("\n");
        }

        return content.isString() ? content.toString() : juce::JSON::toString (content, true);
    }

    /** A local model's reasoning, when it writes it into its answer (<think>...</think>), is left out. */
    juce::String withoutThinking (juce::String text)
    {
        for (int start = text.indexOf ("<think>"); start >= 0; start = text.indexOf ("<think>"))
        {
            const int end = text.indexOf (start, "</think>");
            text = end < 0 ? text.substring (0, start) : text.substring (0, start) + text.substring (end + 8);
        }

        return text.trim();
    }

    juce::String errorText (const juce::var& body, const juce::String& text)
    {
        const auto error = body.getProperty ("error", {});

        if (error.isString())
            return error.toString();

        const auto message = error.getProperty ("message", {}).toString();

        if (message.isNotEmpty())
            return message;

        return text.trim().substring (0, 200);
    }

    juce::String localServerName (AiBrain::LocalServer server)
    {
        return server == AiBrain::LocalServer::ollama ? "ollama" : "openai";
    }
}

//==============================================================================
juce::var AiBrain::Settings::toVar (bool withKey) const
{
    auto saved = object();
    set (saved, "kind", kindName (kind));
    set (saved, "localServer", localServerName (localServer));
    set (saved, "localUrl", localUrl);
    set (saved, "localModel", localModel);
    set (saved, "localContext", localContext);

    if (withKey)
        set (saved, "apiKey", apiKey);

    return saved;
}

AiBrain::Settings AiBrain::Settings::fromVar (const juce::var& saved)
{
    Settings s;
    s.kind = kindFromName (saved.getProperty ("kind", "fanan").toString());
    s.localServer = saved.getProperty ("localServer", "ollama").toString() == "openai" ? LocalServer::openAi : LocalServer::ollama;
    s.localUrl = saved.getProperty ("localUrl", {}).toString().trim();
    s.localModel = saved.getProperty ("localModel", {}).toString().trim();
    s.localContext = juce::jlimit (4096, 262144, (int) saved.getProperty ("localContext", 32768));
    s.apiKey = saved.getProperty ("apiKey", {}).toString().trim();
    return s;
}

juce::String AiBrain::kindName (Kind kind)
{
    return kind == Kind::local ? "local" : kind == Kind::ownKey ? "ownKey" : "fanan";
}

AiBrain::Kind AiBrain::kindFromName (const juce::String& name)
{
    return name == "local" ? Kind::local : name == "ownKey" ? Kind::ownKey : Kind::fanan;
}

juce::String AiBrain::defaultUrl (LocalServer server)
{
    return server == LocalServer::ollama ? "http://localhost:11434" : "http://localhost:1234";
}

juce::String AiBrain::modelForMode (const juce::String& mode)
{
    // As Fanan's server picks them (its MODES table).
    if (mode == "deep" || mode == "device")
        return "claude-opus-5-5";

    if (mode == "guide")
        return "claude-haiku-5-5";

    return "claude-sonnet-5-5";
}

//==============================================================================
AiBrain::AiBrain() = default;

AiBrain::~AiBrain()
{
    alive->store (false);

    {
        const juce::ScopedLock sl (streamsLock);

        for (auto* stream : activeStreams)
            stream->cancel();
    }

    workers.removeAllJobs (true, 15000);
}

void AiBrain::setSettings (const Settings& newSettings)
{
    const juce::ScopedLock sl (lock);
    settings = newSettings;
}

AiBrain::Settings AiBrain::getSettings() const
{
    const juce::ScopedLock sl (lock);
    return settings;
}

juce::String AiBrain::localAddress() const
{
    const juce::ScopedLock sl (lock);
    auto address = settings.localUrl.isNotEmpty() ? settings.localUrl : defaultUrl (settings.localServer);

    if (! address.containsIgnoreCase ("://"))
        address = "http://" + address;

    while (address.endsWithChar ('/'))
        address = address.dropLastCharacters (1);

    return address;
}

juce::var AiBrain::getState() const
{
    const auto now = getSettings();
    auto state = object();

    juce::String label = "Fanan AI";

    if (now.kind == Kind::local)
        label = now.localModel.isNotEmpty() ? "Local: " + now.localModel : juce::String ("Local model");
    else if (now.kind == Kind::ownKey)
        label = "Your Anthropic key";

    set (state, "kind", kindName (now.kind));
    set (state, "label", label);
    set (state, "localServer", localServerName (now.localServer));
    set (state, "localUrl", now.localUrl);
    set (state, "localUrlShown", localAddress());
    set (state, "localModel", now.localModel);
    set (state, "localContext", now.localContext);
    set (state, "hasKey", now.apiKey.isNotEmpty());
    set (state, "keyHint", now.apiKey.length() > 8 ? now.apiKey.getLastCharacters (4) : juce::String());
    set (state, "why", now.kind == Kind::fanan ? juce::String() : whyNotSent());
    return state;
}

//==============================================================================
bool AiBrain::takes (const juce::String& mode) const
{
    const juce::ScopedLock sl (lock);

    if (settings.kind == Kind::local)
        return mode != "device";   // the Device Studio writes code: Fanan AI's strongest model does it

    return settings.kind == Kind::ownKey;
}

juce::String AiBrain::whyNotSent() const
{
    const auto now = getSettings();

    if (now.kind == Kind::local && now.localModel.isEmpty())
        return "Choose the local model in the AI settings (the gear beside Send), then send again.";

    if (now.kind == Kind::ownKey)
    {
        if (now.apiKey.isEmpty())
            return "Add your Anthropic API key in the AI settings (the gear beside Send), then send again.";

        if (blocked.load())
            return "Not sent: the internet is blocked (the switch at the top left), and your own key works through it. "
                   "A local model works without it.";
    }

    return {};
}

void AiBrain::chat (const juce::var& request, FananServer::Done done)
{
    const auto now = getSettings();

    workers.addJob ([this, stillAlive = alive, request, now, done]
    {
        if (! stillAlive->load())
            return;

        auto result = juce::Result::ok();
        const auto answer = now.kind == Kind::local ? askLocal (request, now, result) : askAnthropic (request, now, result);

        deliver ([result, answer, done]
        {
            if (done != nullptr)
                done (result, answer);
        });
    });
}

//==============================================================================
//  A LOCAL MODEL: Fanan's format (Anthropic's blocks) to the OpenAI chat format and back
//  (Ollama's own /api/chat is the same but for a tool call's arguments, an object there).
//==============================================================================
juce::var AiBrain::askLocal (const juce::var& request, const Settings& now, juce::Result& result)
{
    const bool ollama = now.localServer == LocalServer::ollama;
    juce::Array<juce::var> messages;

    {
        auto system = object();
        set (system, "role", "system");
        set (system, "content", juce::String (persona) + "\n\n" + systemText (request.getProperty ("system", {})));
        messages.add (system);
    }

    juce::HashMap<juce::String, juce::String> toolNames;   // a call's id: its tool (Ollama names the tool a result is for)

    if (const auto* given = request.getProperty ("messages", {}).getArray())
    {
        for (const auto& message : *given)
        {
            const auto role = message.getProperty ("role", {}).toString();
            const auto content = message.getProperty ("content", {});
            const auto* blocks = content.getArray();

            if (blocks == nullptr)
            {
                auto plain = object();
                set (plain, "role", role);
                set (plain, "content", content.toString());
                messages.add (plain);
                continue;
            }

            juce::StringArray texts;
            juce::Array<juce::var> calls, results;

            for (const auto& block : *blocks)
            {
                const auto type = block.getProperty ("type", {}).toString();

                if (type == "text")
                {
                    texts.add (block.getProperty ("text", {}).toString());
                }
                else if (type == "tool_use")
                {
                    const auto id = block.getProperty ("id", {}).toString();
                    const auto name = block.getProperty ("name", {}).toString();
                    toolNames.set (id, name);

                    auto function = object();
                    set (function, "name", name);
                    set (function, "arguments", ollama ? block.getProperty ("input", object())
                                                       : juce::var (juce::JSON::toString (block.getProperty ("input", object()), true)));
                    auto call = object();

                    if (! ollama)
                    {
                        set (call, "id", id);
                        set (call, "type", "function");
                    }

                    set (call, "function", function);
                    calls.add (call);
                }
                else if (type == "tool_result")
                {
                    const auto id = block.getProperty ("tool_use_id", {}).toString();
                    auto answer = object();
                    set (answer, "role", "tool");
                    set (answer, "content", resultText (block.getProperty ("content", {})));

                    if (ollama)
                        set (answer, "tool_name", toolNames[id]);
                    else
                        set (answer, "tool_call_id", id);

                    results.add (answer);
                }
                else if (type == "image" || type == "document")
                {
                    texts.add ("[" + type + " left out: this model is given words only]");
                }
                // Thinking blocks (Fanan AI's, before the choice changed) are left out.
            }

            // A tool's answers come right after the call; the user's words after them.
            messages.addArray (results);

            const auto text = texts.joinIntoString ("\n\n").trim();

            if (role == "assistant")
            {
                if (text.isEmpty() && calls.isEmpty())
                    continue;

                auto turn = object();
                set (turn, "role", "assistant");
                set (turn, "content", text);

                if (! calls.isEmpty())
                    set (turn, "tool_calls", calls);

                messages.add (turn);
            }
            else if (text.isNotEmpty())
            {
                auto turn = object();
                set (turn, "role", "user");
                set (turn, "content", text);
                messages.add (turn);
            }
        }
    }

    juce::Array<juce::var> tools;

    if (const auto* given = request.getProperty ("tools", {}).getArray())
    {
        for (const auto& tool : *given)
        {
            auto function = object();
            set (function, "name", tool.getProperty ("name", {}));
            set (function, "description", tool.getProperty ("description", {}));
            set (function, "parameters", tool.getProperty ("input_schema", object()));

            auto entry = object();
            set (entry, "type", "function");
            set (entry, "function", function);
            tools.add (entry);
        }
    }

    const int maxTokens = juce::jlimit (256, 32768, (int) request.getProperty ("max_tokens", 4096));

    auto body = object();
    set (body, "model", now.localModel);
    set (body, "messages", messages);
    set (body, "stream", false);

    if (! tools.isEmpty())
        set (body, "tools", tools);

    if (ollama)
    {
        // Ollama's own room for the model is small: the guide and the tools alone need more.
        auto options = object();
        set (options, "num_ctx", now.localContext);
        set (options, "num_predict", maxTokens);
        set (body, "options", options);
        set (body, "keep_alive", "30m");
    }
    else
    {
        set (body, "max_tokens", maxTokens);
    }

    const auto base = localAddress();
    const auto address = ollama ? base + "/api/chat"
                                : (base.endsWithIgnoreCase ("/v1") ? base + "/chat/completions" : base + "/v1/chat/completions");

    const auto response = send (juce::URL (address).withPOSTData (juce::JSON::toString (body, true)),
                                "Content-Type: application/json\r\nAccept: application/json\r\n", localTimeoutMs, true);

    if (! response.connected)
    {
        result = juce::Result::fail ("Sonify couldn't reach the local model at " + base + ". Is "
                                     + juce::String (ollama ? "Ollama" : "its server (LM Studio...)")
                                     + " running? Start it, or choose Fanan AI in the AI settings, then send again.");
        return {};
    }

    if (response.status != 200)
    {
        result = juce::Result::fail ("The local model answered with an error (" + juce::String (response.status) + "): "
                                     + errorText (response.body, response.text));
        return {};
    }

    juce::var message;
    juce::String finish;

    if (ollama)
    {
        message = response.body.getProperty ("message", {});
        finish = response.body.getProperty ("done_reason", {}).toString();
    }
    else if (const auto* choices = response.body.getProperty ("choices", {}).getArray(); choices != nullptr && ! choices->isEmpty())
    {
        message = choices->getReference (0).getProperty ("message", {});
        finish = choices->getReference (0).getProperty ("finish_reason", {}).toString();
    }

    if (! message.isObject())
    {
        result = juce::Result::fail ("The local model's answer couldn't be read. Is the address right, and the server's kind (Ollama, or OpenAI style)?");
        return {};
    }

    juce::Array<juce::var> content;
    const auto text = withoutThinking (message.getProperty ("content", {}).toString());

    if (text.isNotEmpty())
        content.add (textBlock (text));

    int called = 0;

    if (const auto* calls = message.getProperty ("tool_calls", {}).getArray())
    {
        for (const auto& call : *calls)
        {
            const auto function = call.getProperty ("function", {});
            const auto name = function.getProperty ("name", {}).toString();

            if (name.isEmpty())
                continue;

            auto input = function.getProperty ("arguments", {});

            if (input.isString())
                input = juce::JSON::parse (input.toString());

            if (! input.isObject())
                input = object();   // the tool answers what it's missing, and the model can try again

            auto id = call.getProperty ("id", {}).toString();

            if (id.isEmpty())
                id = "call_" + juce::Uuid().toString().substring (0, 20);

            auto block = object();
            set (block, "type", "tool_use");
            set (block, "id", id);
            set (block, "name", name);
            set (block, "input", input);
            content.add (block);
            ++called;
        }
    }

    auto answer = object();
    set (answer, "ok", true);
    set (answer, "content", content);
    set (answer, "reply", text);
    set (answer, "stop", called > 0 ? "tools" : finish == "length" ? "cut" : "done");
    return answer;
}

//==============================================================================
//  THE USER'S OWN KEY: straight to Anthropic, the request as Fanan's server would send it.
//==============================================================================
juce::var AiBrain::askAnthropic (const juce::var& request, const Settings& now, juce::Result& result)
{
    if (blocked.load())
    {
        result = juce::Result::fail ("The internet is blocked (the switch at the top left), and your own key works through it.");
        return {};
    }

    const auto mode = request.getProperty ("mode", {}).toString();
    const auto model = modelForMode (mode);
    const bool canFallBack = ! model.contains ("haiku");   // Haiku has no fallback model

    juce::Array<juce::var> system;
    system.add (textBlock (persona));

    if (const auto* given = request.getProperty ("system", {}).getArray())
        system.addArray (*given);
    else if (request.getProperty ("system", {}).toString().isNotEmpty())
        system.add (textBlock (request.getProperty ("system", {}).toString()));

    auto cache = object();
    set (cache, "type", "ephemeral");

    auto effort = object();
    set (effort, "effort", "high");

    auto body = object();
    set (body, "model", model);
    set (body, "max_tokens", juce::jlimit (1024, 32000, (int) request.getProperty ("max_tokens", 12000)));
    set (body, "system", system);
    set (body, "messages", request.getProperty ("messages", juce::Array<juce::var>()));
    set (body, "output_config", effort);
    set (body, "cache_control", cache);   // the conversation so far is cached too, as Fanan's server does

    if (const auto* tools = request.getProperty ("tools", {}).getArray(); tools != nullptr && ! tools->isEmpty())
        set (body, "tools", *tools);

    if (canFallBack)
        set (body, "fallbacks", "default");   // a declined request is tried again on a model that can take it

    juce::String headers;
    headers << "x-api-key: " << now.apiKey << "\r\n"
            << "anthropic-version: " << anthropicVersion << "\r\n"
            << "Content-Type: application/json\r\n"
            << "Accept: application/json\r\n";

    if (canFallBack)
        headers << "anthropic-beta: server-side-fallback-2026-07-01\r\n";

    const auto response = send (juce::URL ("https://api.anthropic.com/v1/messages").withPOSTData (juce::JSON::toString (body, true)),
                                headers, keyTimeoutMs, true);

    if (! response.connected)
    {
        result = juce::Result::fail ("Sonify couldn't reach Anthropic. Check the internet connection, then send again.");
        return {};
    }

    const auto status = response.status;

    if (status != 200)
    {
        const auto why = errorText (response.body, response.text);

        result = juce::Result::fail (status == 401 ? juce::String ("Anthropic refused your API key. Check it in the AI settings (the gear beside Send).")
                                   : status == 403 ? "Your Anthropic key may not use this: " + why
                                   : status == 429 ? juce::String ("Your Anthropic account's rate limit was reached. Wait a moment, then send again.")
                                   : status == 529 || status >= 500 ? juce::String ("Anthropic is busy right now. Please try again in a moment.")
                                   : "Anthropic couldn't answer that (" + juce::String (status) + "): " + why);
        return {};
    }

    const auto& data = response.body;
    juce::Array<juce::var> content;
    juce::StringArray said;

    if (const auto* blocks = data.getProperty ("content", {}).getArray())
    {
        for (const auto& block : *blocks)
        {
            const auto type = block.getProperty ("type", {}).toString();

            if (type == "text")
            {
                const auto text = block.getProperty ("text", {}).toString();

                if (text.trim().isNotEmpty())
                {
                    content.add (textBlock (text));
                    said.add (text);
                }
            }
            else if (type == "tool_use" || type == "thinking" || type == "redacted_thinking" || type == "fallback")
            {
                content.add (block);   // back with the tool results exactly as they came
            }
        }
    }

    const auto reason = data.getProperty ("stop_reason", {}).toString();
    const bool refused = reason == "refusal";

    auto answer = object();
    set (answer, "ok", true);
    set (answer, "content", refused ? juce::Array<juce::var>() : content);
    set (answer, "reply", said.joinIntoString ("\n").trim());
    set (answer, "stop", reason == "tool_use" ? "tools"
                       : reason == "max_tokens" || reason == "model_context_window_exceeded" ? "cut"
                       : refused ? "refused" : "done");
    return answer;
}

//==============================================================================
void AiBrain::listLocalModels (FananServer::Done done)
{
    const auto now = getSettings();
    const auto base = localAddress();

    workers.addJob ([this, stillAlive = alive, now, base, done]
    {
        if (! stillAlive->load())
            return;

        const bool ollama = now.localServer == LocalServer::ollama;
        const auto address = ollama ? base + "/api/tags" : (base.endsWithIgnoreCase ("/v1") ? base + "/models" : base + "/v1/models");
        const auto response = send (juce::URL (address), "Accept: application/json\r\n", listTimeoutMs, false);

        auto result = juce::Result::ok();
        juce::Array<juce::var> names;

        if (! response.connected)
            result = juce::Result::fail ("Nothing answers at " + base + ". Start " + juce::String (ollama ? "Ollama" : "the local server")
                                         + " (or check the address), then press Refresh.");
        else if (response.status != 200)
            result = juce::Result::fail ("The local server answered with an error (" + juce::String (response.status) + "): "
                                         + errorText (response.body, response.text));
        else if (const auto* list = response.body.getProperty (ollama ? "models" : "data", {}).getArray())
            for (const auto& model : *list)
                names.add (model.getProperty (ollama ? "name" : "id", {}).toString());

        auto answer = object();
        set (answer, "models", names);

        deliver ([result, answer, done]
        {
            if (done != nullptr)
                done (result, answer);
        });
    });
}

void AiBrain::test (FananServer::Done done)
{
    const auto now = getSettings();

    if (now.kind == Kind::fanan)
    {
        if (done != nullptr)
            done (juce::Result::fail ("Fanan AI needs no test: it works when you're signed in and have credits."), {});

        return;
    }

    if (const auto why = whyNotSent(); why.isNotEmpty())
    {
        if (done != nullptr)
            done (juce::Result::fail (why), {});

        return;
    }

    auto request = object();
    set (request, "system", juce::Array<juce::var> { textBlock ("This is a connection test. Answer with one word.") });

    auto message = object();
    set (message, "role", "user");
    set (message, "content", "Say OK.");
    set (request, "messages", juce::Array<juce::var> { message });
    set (request, "max_tokens", 2048);
    set (request, "mode", "agent");

    const auto startedAt = juce::Time::getMillisecondCounterHiRes();

    chat (request, [done, startedAt, now] (const juce::Result& result, const juce::var& answer)
    {
        auto report = object();
        set (report, "reply", answer.getProperty ("reply", {}).toString());
        set (report, "seconds", (juce::Time::getMillisecondCounterHiRes() - startedAt) / 1000.0);
        set (report, "model", now.kind == Kind::local ? now.localModel : modelForMode ("agent"));

        if (done != nullptr)
            done (result, report);
    });
}

//==============================================================================
AiBrain::Response AiBrain::send (const juce::URL& url, const juce::String& headers, int timeoutMs, bool isPost)
{
    Response response;

    if (! alive->load())
        return response;

    juce::WebInputStream stream (url, isPost);
    stream.withExtraHeaders (headers)
          .withConnectionTimeout (timeoutMs)
          .withNumRedirectsToFollow (3);

    {
        const juce::ScopedLock sl (streamsLock);
        activeStreams.add (&stream);
    }

    if (alive->load() && stream.connect (nullptr))
    {
        response.status = stream.getStatusCode();
        response.connected = response.status > 0;

        if (response.connected)
        {
            response.text = stream.readEntireStreamAsString();
            response.body = juce::JSON::parse (response.text);
        }
    }

    {
        const juce::ScopedLock sl (streamsLock);
        activeStreams.removeFirstMatchingValue (&stream);
    }

    return response;
}

void AiBrain::deliver (std::function<void()> fn)
{
    juce::MessageManager::callAsync ([stillAlive = alive, fn = std::move (fn)]
    {
        if (stillAlive->load())
            fn();
    });
}
