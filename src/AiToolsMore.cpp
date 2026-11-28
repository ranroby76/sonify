// D:\workspace\Fanan_web_hub\src\AiToolsMore.cpp
//
// Fanan AI's newer tools (AiTools.h), beside the first ones in AiTools.cpp:
//
//   measure_mix        the mix check: the song rendered and measured, as AI Mix hears it
//   get_automation     a track's (or Main's) automation lanes, in bars
//   write_automation   points on a lane: volume, pan or a plugin parameter
//   edit_bars          insert, delete, copy or move whole bars across the song (sections)
//   detect_chords      the chords a track plays, bar by bar
//   midi_generators    Magenta's models and the built-in MIDI tools (the page runs them)
//   run_midi_generator one of them on a clip
//   remember           the song's memory: notes Fanan AI keeps with the song
//   write_versions     two or three versions of a part; the user picks one in the AI panel
//   show_plan          the plan of a long request, ticked off as it goes
//   screen_parts       what's on the screen, for Show me
//   point_at           points at a part of the screen with a short note (Show me)
//   read_skill         a skill: Sonify's mixing know-how or one of the user's own
//   find_sounds        the user's sound files, searched by what they're called
//   import_sound       one of those onto an audio track
//
// Everything runs on the message thread; find_sounds looks through the folders on a thread of
// its own and answers on the message thread.

#include "AiTools.h"
#include "MixAnalysis.h"
#include "RecordingAnalysis.h"
#include "SessionPlayers.h"
#include "Skills.h"

#include <algorithm>
#include <map>

namespace
{
    juce::var object()
    {
        return juce::var (new juce::DynamicObject());
    }

    juce::var failure (const juce::String& message)
    {
        auto result = object();
        result.getDynamicObject()->setProperty ("error", message);
        return result;
    }

    juce::var success()
    {
        auto result = object();
        result.getDynamicObject()->setProperty ("ok", true);
        return result;
    }

    double number (const juce::var& value, double fallback)
    {
        if (value.isInt() || value.isInt64() || value.isDouble() || value.isBool())
            return static_cast<double> (value);

        if (value.isString() && value.toString().trim().containsOnly ("0123456789.-+eE") && value.toString().trim().isNotEmpty())
            return value.toString().getDoubleValue();

        return fallback;
    }

    double rounded (double value)
    {
        return std::round (value * 1000.0) / 1000.0;
    }

    /** Notes as write_midi_clip takes them: pitch, start_beat (from the clip's start), length_beats, velocity 1-127. */
    std::vector<MidiNote> notesFrom (const juce::var& list)
    {
        std::vector<MidiNote> notes;

        if (const auto* items = list.getArray())
        {
            for (const auto& item : *items)
            {
                MidiNote note;
                note.pitch = juce::jlimit (0, 127, static_cast<int> (number (item.getProperty ("pitch", {}), 60.0)));
                note.start = juce::jmax (0.0, number (item.getProperty ("start_beat", {}), 0.0));
                note.length = juce::jlimit (1.0 / 64.0, 4096.0, number (item.getProperty ("length_beats", {}), 0.25));
                note.velocity = static_cast<float> (juce::jlimit (1.0, 127.0, number (item.getProperty ("velocity", {}), 100.0)) / 127.0);
                notes.push_back (note);

                if (notes.size() >= 5000)
                    break;
            }
        }

        std::sort (notes.begin(), notes.end(), [] (const MidiNote& a, const MidiNote& b) { return a.start < b.start; });
        return notes;
    }

    const char* moreJson = R"json([
{"name":"measure_mix","description":"The mix check: renders the whole song as it's mixed now (faster than real time; the user hears silence meanwhile) and measures it: each track as it leaves its fader (stems, with track_id), Main's mix and master: integrated loudness (LUFS), the loudest short-term loudness, peak and true peak, crest, ten octave bands, stereo correlation and side level; and masking: where two stems are loud in the same octave within 6 dB of each other, the worst first. Changes nothing. Takes a few seconds: measure before you change anything and once after, at most three times in a request, and say the before and after numbers.","input_schema":{"type":"object","properties":{}}},
{"name":"get_automation","description":"A track's automation lanes (or Main's volume: track_id \"main\"): each lane's target (volume in dB, pan -1..1, or a plugin parameter: slot and param_index, in the parameter's own range), its points as {bar, value}, and the track's automation mode.","input_schema":{"type":"object","properties":{"track_id":{"type":["integer","string"]}},"required":["track_id"]}},
{"name":"write_automation","description":"Write points on an automation lane: a fade, a filter sweep, a build. target: volume (dB), pan (-1..1) or parameter (slot: \"instrument\" or an insert's id; param_index from get_plugin_params; values in its own range). points: [{bar, value}] (bars from 1, fractions within the bar); the lane joins them with straight lines. from_bar/to_bar: the lane's points in that stretch go first (default: the stretch the new points cover); clear: the whole lane goes first. Main's volume: track_id \"main\", target volume. The track's mode becomes read so it plays.","input_schema":{"type":"object","properties":{"track_id":{"type":["integer","string"]},"target":{"type":"string","enum":["volume","pan","parameter"]},"slot":{"type":["integer","string"]},"param_index":{"type":"integer"},"points":{"type":"array","items":{"type":"object","properties":{"bar":{"type":"number"},"value":{"type":"number"}},"required":["bar","value"]}},"from_bar":{"type":"number"},"to_bar":{"type":"number"},"clear":{"type":"boolean"}},"required":["track_id","target"]}},
{"name":"edit_bars","description":"Arrange the song by whole bars, across every track (clips cut where needed, automation along with them): insert (bars of silence at at_bar), delete (from_bar for bars, what's after moves up), copy (from_bar for bars, a copy put in at at_bar, what's after it moves along) or move (from_bar for bars, taken out and put in so it starts at at_bar in the song as it is afterwards). track_ids: only these tracks (default all). Tempo and time-signature changes stay where they are. Use get_song's song_blocks names and the user's words to find a section's bars.","input_schema":{"type":"object","properties":{"action":{"type":"string","enum":["insert","delete","copy","move"]},"from_bar":{"type":"number"},"bars":{"type":"number"},"at_bar":{"type":"number"},"track_ids":{"type":"array","items":{"type":"integer"}}},"required":["action","bars"]}},
{"name":"detect_chords","description":"The chords a track plays, a bar at a time (two in a bar when they change mid-bar), as a progression (bars between |): from its notes on an instrument track, or listened to on an audio track (with its key). Answers first_bar and the chords; changes nothing.","input_schema":{"type":"object","properties":{"track_id":{"type":"integer"}},"required":["track_id"]}},
{"name":"midi_generators","description":"The MIDI generators the user has: Magenta's models (on this computer, installed or not) and the built-in MIDI tools, each with its key, what it does (continue, vary, drums, interpolate...) and its settings. Changes nothing.","input_schema":{"type":"object","properties":{}}},
{"name":"run_midi_generator","description":"Run a MIDI generator (a key from midi_generators) on a MIDI clip: Magenta continues, varies, drums or blends it on this computer (the first time, its model loads: a few seconds). settings: by name. other_clip_id: the second clip for one that blends two (on the same or another track: other_track_id). Answers what came out: the clip changed, or a new track under it. A Magenta model not installed yet can't run: tell the user to install it in the Browser's MIDI tab.","input_schema":{"type":"object","properties":{"key":{"type":"string"},"track_id":{"type":"integer"},"clip_id":{"type":"integer"},"settings":{"type":"object"},"other_track_id":{"type":"integer"},"other_clip_id":{"type":"integer"}},"required":["key","track_id","clip_id"]}},
{"name":"remember","description":"The song's memory: notes you keep with this song (saved in its file), sent with every request about it. Write what the user tells you to remember (their taste, the plan, what's done), short. text: added as a line; replace: the whole memory becomes text; clear: forget it all (only when the user asks).","input_schema":{"type":"object","properties":{"text":{"type":"string"},"replace":{"type":"boolean"},"clear":{"type":"boolean"}}}},
{"name":"write_versions","description":"Two or three versions of a part as one MIDI clip on an instrument track: the first plays now, and the user hears the others with the version buttons in the AI panel (or ask you). Use it whenever you write a part (a bass line, a melody, a beat) and the user didn't ask for exactly one. name: what the part is; versions: [{label (a few words: \"busier\", \"half time\"), notes}] with notes as write_midi_clip takes them. replace: the track's clips under it go first. Answers the clip_id and the versions' set id.","input_schema":{"type":"object","properties":{"track_id":{"type":"integer"},"start_bar":{"type":"number"},"length_bars":{"type":"number"},"name":{"type":"string"},"replace":{"type":"boolean"},"versions":{"type":"array","minItems":2,"maxItems":3,"items":{"type":"object","properties":{"label":{"type":"string"},"notes":{"type":"array","items":{"type":"object","properties":{"pitch":{"type":"integer"},"start_beat":{"type":"number"},"length_beats":{"type":"number"},"velocity":{"type":"integer"}},"required":["pitch","start_beat","length_beats"]}}},"required":["label","notes"]}}},"required":["track_id","start_bar","length_bars","versions"]}},
{"name":"pick_version","description":"Put another version (index from 0) of a part written with write_versions on its clip.","input_schema":{"type":"object","properties":{"set_id":{"type":"integer"},"index":{"type":"integer"}},"required":["set_id","index"]}},
{"name":"show_plan","description":"The plan for a long request, shown in the AI panel as a checklist. Before a request that takes more than about six changes (a whole arrangement, a mix, several parts), call it first with steps (short, in the user's words), then do them, calling it again with done (the step numbers from 0 finished so far). clear: the plan goes.","input_schema":{"type":"object","properties":{"title":{"type":"string"},"steps":{"type":"array","items":{"type":"string"}},"done":{"type":"array","items":{"type":"integer"}},"clear":{"type":"boolean"}}}},
{"name":"screen_parts","description":"Show me: what's on Sonify's screen now that the user can click (buttons, tabs, menus, fields), each with an id and its label. For pointing at them with point_at. Changes nothing.","input_schema":{"type":"object","properties":{"filter":{"type":"string","description":"words a part's label should have"}}}},
{"name":"point_at","description":"Show me: points at a part of the screen (an id from screen_parts) with a short note beside it, for the user to click it themselves. In Show me mode, teach one step at a time: point, say what it does, and wait for the user.","input_schema":{"type":"object","properties":{"id":{"type":"string"},"text":{"type":"string"}},"required":["id","text"]}},
{"name":"read_skill","description":"Read a skill: know-how for a job. Without a name it lists them: Sonify's mixing skills (genres' mix profiles, EQ, compression, masking...) and the user's own skills (their own instructions, a file each). Read one when the job matches it, or when the user names it (/name).","input_schema":{"type":"object","properties":{"name":{"type":"string"}}}},
{"name":"find_sounds","description":"Search the user's sound files (Music, Documents, Downloads, the song's Media, Recordings, Fanan Content) by what they're called and where they are: \"punchy kick\", \"vinyl crackle loop\", \"120 bpm drum loop\". Answers the best matches with their file, folder and the tempo their name says. Changes nothing.","input_schema":{"type":"object","properties":{"query":{"type":"string"},"limit":{"type":"integer"}},"required":["query"]}},
{"name":"import_sound","description":"Put a sound find_sounds found (its file, exactly) on an audio track at a bar. Answers the clip_id.","input_schema":{"type":"object","properties":{"file":{"type":"string"},"track_id":{"type":"integer"},"at_bar":{"type":"number"}},"required":["file","track_id"]}}
])json";

    bool isAudioFile (const juce::File& file)
    {
        static const juce::StringArray extensions { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".ogg", ".m4a" };
        return extensions.contains (file.getFileExtension().toLowerCase());
    }

    /** A query's words, each with the other words it may be called by. */
    std::vector<juce::StringArray> wordsOf (const juce::String& query)
    {
        static const std::map<juce::String, juce::StringArray> also {
            { "kick", { "kick", "kik", "bd", "bassdrum" } },
            { "snare", { "snare", "snr", "sd" } },
            { "hihat", { "hihat", "hat", "hh", "hats" } },
            { "hat", { "hat", "hihat", "hh", "hats" } },
            { "clap", { "clap", "clp" } },
            { "cymbal", { "cymbal", "crash", "ride" } },
            { "vocal", { "vocal", "vox", "voice" } },
            { "vox", { "vox", "vocal", "voice" } },
            { "fx", { "fx", "sfx", "effect" } },
            { "drum", { "drum", "drums", "beat" } },
            { "drums", { "drums", "drum", "beat" } },
            { "loop", { "loop", "loops" } },
            { "bass", { "bass", "808", "sub" } },
            { "guitar", { "guitar", "gtr" } },
            { "piano", { "piano", "keys" } },
            { "pad", { "pad", "pads" } } };

        std::vector<juce::StringArray> words;
        juce::StringArray tokens;
        tokens.addTokens (query.toLowerCase().replace ("hi hat", "hihat").replace ("hi-hat", "hihat"), " ,;-_/", "\"");
        tokens.removeEmptyStrings();

        for (const auto& token : tokens)
        {
            if (token == "a" || token == "the" || token == "some" || token == "sound" || token == "sounds" || token == "sample" || token == "samples")
                continue;

            const auto found = also.find (token);
            words.push_back (found != also.end() ? found->second : juce::StringArray { token });
        }

        return words;
    }

    /** The tempo a file's name says ("..._124bpm", "128 BPM"), or 0. */
    int tempoInName (const juce::String& name)
    {
        const auto lower = name.toLowerCase();
        const auto at = lower.indexOf ("bpm");

        if (at <= 0)
            return 0;

        auto end = at;

        while (end > 0 && (lower[end - 1] == ' ' || lower[end - 1] == '_' || lower[end - 1] == '-'))
            --end;

        auto start = end;

        while (start > 0 && juce::CharacterFunctions::isDigit (lower[start - 1]))
            --start;

        const auto value = lower.substring (start, end).getIntValue();
        return value >= 40 && value <= 300 ? value : 0;
    }
}

//==============================================================================
juce::var AiTools::moreDefinitions()
{
    static const juce::var parsed = juce::JSON::parse (juce::String (moreJson));
    return parsed;
}

bool AiTools::looksOnly (const juce::String& name)
{
    static const juce::StringArray looking { "get_song", "get_clip", "find_plugins", "get_plugin_params", "get_board", "app_features",
                                             "measure_mix", "get_automation", "detect_chords", "midi_generators", "screen_parts",
                                             "point_at", "read_skill", "find_sounds" };
    return looking.contains (name);
}

juce::String AiTools::describeMore (const juce::String& name, const juce::var& input, const juce::var& result)
{
    if (name == "write_automation")
        return "Wrote " + input.getProperty ("target", "volume").toString() + " automation";

    if (name == "edit_bars")
    {
        const auto action = input.getProperty ("action", {}).toString();
        const auto bars = juce::String (number (input.getProperty ("bars", {}), 0.0));
        return action == "insert" ? "Inserted " + bars + " bars at bar " + input.getProperty ("at_bar", {}).toString()
             : action == "delete" ? "Deleted " + bars + " bars from bar " + input.getProperty ("from_bar", {}).toString()
             : action == "copy"   ? "Copied " + bars + " bars to bar " + input.getProperty ("at_bar", {}).toString()
                                  : "Moved " + bars + " bars to bar " + input.getProperty ("at_bar", {}).toString();
    }

    if (name == "run_midi_generator")
        return result.getProperty ("label", "A MIDI generator").toString() + " on a clip";

    if (name == "remember")
        return static_cast<bool> (input.getProperty ("clear", false)) ? "Cleared the song's memory" : "Noted it in the song's memory";

    if (name == "write_versions")
    {
        const auto* list = input.getProperty ("versions", {}).getArray();
        return "Wrote " + juce::String (list != nullptr ? list->size() : 0) + " versions of "
             + (input.getProperty ("name", {}).toString().isNotEmpty() ? input.getProperty ("name", {}).toString() : juce::String ("a part"));
    }

    if (name == "pick_version")   return "Switched to another version";
    if (name == "show_plan")      return {};
    if (name == "import_sound")   return "Imported " + juce::File (input.getProperty ("file", {}).toString()).getFileName();
    return {};
}

juce::var AiTools::runMore (const juce::String& name, const juce::var& input)
{
    if (name == "get_automation")    return getAutomation (input);
    if (name == "write_automation")  return writeAutomation (input);
    if (name == "edit_bars")         return editBars (input);
    if (name == "detect_chords")     return detectChords (input);
    if (name == "remember")          return remember (input);
    if (name == "write_versions")    return writeVersions (input);
    if (name == "show_plan")         return showPlan (input);
    if (name == "read_skill")        return readSkill (input);
    if (name == "import_sound")      return importSound (input);

    if (name == "pick_version")
    {
        const auto ok = pickVersion (static_cast<int> (number (input.getProperty ("set_id", {}), 0.0)),
                                     static_cast<int> (number (input.getProperty ("index", {}), 0.0)));
        return ok ? success() : failure ("There's no such version (or its clip has gone).");
    }

    return {};
}

bool AiTools::runMoreAsync (const juce::String& name, const juce::var& input, std::function<void (const juce::var&)>& done)
{
    if (name == "measure_mix")
    {
        if (hooks.measure == nullptr)
            done (failure ("Measuring isn't available."));
        else
            hooks.measure ([done] (const juce::var& report)
            {
                // The numbers as compact text: far fewer tokens than the full JSON.
                done (report.hasProperty ("error") ? report : juce::var (MixAnalysis::toText (report)));
            });

        return true;
    }

    static const juce::StringArray onThePage { "midi_generators", "run_midi_generator", "screen_parts", "point_at" };

    if (onThePage.contains (name))
    {
        if (hooks.pageCall == nullptr)
            done (failure ("Sonify's screen isn't there to do it."));
        else
            hooks.pageCall (name, input, done);

        return true;
    }

    if (name == "find_sounds")
    {
        findSounds (input, done);
        return true;
    }

    return false;
}

//==============================================================================
// Automation
namespace
{
    juce::String targetName (const AutomationTarget& target)
    {
        return target.kind == AutomationTarget::Kind::volume ? "volume" : target.kind == AutomationTarget::Kind::pan ? "pan" : "parameter";
    }
}

juce::var AiTools::getAutomation (const juce::var& input)
{
    const auto pointsOf = [this] (const std::vector<AutomationPoint>& points)
    {
        juce::Array<juce::var> list;

        for (const auto& point : points)
        {
            auto item = object();
            item.getDynamicObject()->setProperty ("bar", rounded (ppqToBar (point.ppq)));
            item.getDynamicObject()->setProperty ("value", rounded (point.value));
            list.add (item);

            if (list.size() >= 400)
                break;
        }

        return list;
    };

    auto result = object();

    if (input.getProperty ("track_id", {}).toString().trim().equalsIgnoreCase ("main"))
    {
        auto lane = object();
        lane.getDynamicObject()->setProperty ("target", "volume");
        lane.getDynamicObject()->setProperty ("points", pointsOf (engine.getMainAutomation()));
        result.getDynamicObject()->setProperty ("lanes", juce::Array<juce::var> { lane });
        return result;
    }

    const auto trackId = static_cast<int> (number (input.getProperty ("track_id", {}), -1.0));
    auto* track = engine.findTrack (trackId);

    if (track == nullptr)
        return failure ("There's no track " + juce::String (trackId) + ".");

    juce::Array<juce::var> lanes;

    if (const auto* list = engine.getAutomation (trackId))
    {
        for (const auto& lane : *list)
        {
            auto item = object();
            auto* fields = item.getDynamicObject();
            fields->setProperty ("target", targetName (lane.target));

            if (lane.target.kind == AutomationTarget::Kind::parameter)
            {
                fields->setProperty ("slot", lane.target.slot == 0 ? juce::var ("instrument") : juce::var (lane.target.slot));

                juce::String error;
                int slotId = 0;

                if (auto* plugin = pluginAt (trackId, lane.target.slot == 0 ? juce::var ("instrument") : juce::var (lane.target.slot), slotId, error))
                {
                    if (const auto index = plugin->findParameter (lane.target.paramId); index >= 0)
                    {
                        fields->setProperty ("param_index", index);
                        fields->setProperty ("param_name", plugin->getParameters()[static_cast<size_t> (index)].name);
                    }
                }
            }

            fields->setProperty ("points", pointsOf (lane.points));
            lanes.add (item);
        }
    }

    result.getDynamicObject()->setProperty ("mode", Automation::modeName (track->automationMode.load()));
    result.getDynamicObject()->setProperty ("lanes", lanes);
    return result;
}

juce::var AiTools::writeAutomation (const juce::var& input)
{
    const auto targetText = input.getProperty ("target", "volume").toString();
    const bool main = input.getProperty ("track_id", {}).toString().trim().equalsIgnoreCase ("main");

    std::vector<AutomationPoint> added;

    if (const auto* list = input.getProperty ("points", {}).getArray())
        for (const auto& item : *list)
            added.push_back ({ barToPpq (juce::jmax (1.0, number (item.getProperty ("bar", {}), 1.0))), number (item.getProperty ("value", {}), 0.0) });

    added = Automation::tidy (std::move (added));

    if (added.size() > 2000)
        added.resize (2000);

    // The stretch whose points go first: given, or what the new points cover.
    double from = 0.0, to = -1.0;

    if (input.hasProperty ("from_bar") || input.hasProperty ("to_bar"))
    {
        from = barToPpq (juce::jmax (1.0, number (input.getProperty ("from_bar", {}), 1.0)));
        to = input.hasProperty ("to_bar") ? barToPpq (juce::jmax (1.0, number (input.getProperty ("to_bar", {}), 1.0))) : 1.0e12;
    }
    else if (! added.empty())
    {
        from = added.front().ppq;
        to = added.back().ppq;
    }

    const bool clear = static_cast<bool> (input.getProperty ("clear", false));

    const auto merged = [&] (std::vector<AutomationPoint> points)
    {
        if (clear)
            points.clear();
        else if (to >= from)
            points.erase (std::remove_if (points.begin(), points.end(), [&] (const AutomationPoint& p) { return p.ppq >= from - 1.0e-6 && p.ppq <= to + 1.0e-6; }),
                          points.end());

        points.insert (points.end(), added.begin(), added.end());
        return Automation::tidy (std::move (points));
    };

    if (main)
    {
        if (targetText != "volume")
            return failure ("Main has volume automation only.");

        for (auto& point : added)
            point.value = juce::jlimit (-100.0, 12.0, point.value);

        engine.setMainAutomation (merged (engine.getMainAutomation()));
        return success();
    }

    const auto trackId = static_cast<int> (number (input.getProperty ("track_id", {}), -1.0));

    if (engine.findTrack (trackId) == nullptr)
        return failure ("There's no track " + juce::String (trackId) + ".");

    AutomationLane lane;

    if (targetText == "pan")
    {
        lane.target.kind = AutomationTarget::Kind::pan;

        for (auto& point : added)
            point.value = juce::jlimit (-1.0, 1.0, point.value);
    }
    else if (targetText == "parameter")
    {
        juce::String error;
        int slotId = 0;
        auto* plugin = pluginAt (trackId, input.getProperty ("slot", "instrument"), slotId, error);

        if (plugin == nullptr)
            return failure (error);

        const auto index = static_cast<int> (number (input.getProperty ("param_index", {}), -1.0));
        const auto& parameters = plugin->getParameters();

        if (index < 0 || index >= static_cast<int> (parameters.size()))
            return failure ("There's no parameter " + juce::String (index) + ": get_plugin_params lists them.");

        const auto& parameter = parameters[static_cast<size_t> (index)];
        lane.target.kind = AutomationTarget::Kind::parameter;
        lane.target.slot = slotId;
        lane.target.paramId = parameter.id;

        for (auto& point : added)
            point.value = juce::jlimit (juce::jmin (parameter.minValue, parameter.maxValue), juce::jmax (parameter.minValue, parameter.maxValue), point.value);
    }
    else
    {
        lane.target.kind = AutomationTarget::Kind::volume;

        for (auto& point : added)
            point.value = juce::jlimit (-100.0, 12.0, point.value);
    }

    std::vector<AutomationPoint> existing;

    if (const auto* lanes = engine.getAutomation (trackId))
        for (const auto& other : *lanes)
            if (other.target == lane.target)
            {
                existing = other.points;
                lane.shapes = other.shapes;
            }

    lane.points = merged (std::move (existing));

    if (! engine.setAutomationLane (trackId, std::move (lane)))
        return failure ("That lane couldn't be written.");

    if (auto* track = engine.findTrack (trackId); track != nullptr && track->automationMode.load() == static_cast<int> (AutomationMode::off))
        engine.setAutomationMode (trackId, AutomationMode::read);

    return success();
}

//==============================================================================
// Bars: insert, delete, copy, move
juce::var AiTools::editBars (const juce::var& input)
{
    const auto action = input.getProperty ("action", {}).toString();
    const auto bars = number (input.getProperty ("bars", {}), 0.0);

    if (! (bars > 0.0) || bars > 512.0)
        return failure ("bars: how many bars (more than 0).");

    std::vector<int> trackIds;

    if (const auto* list = input.getProperty ("track_ids", {}).getArray())
    {
        for (const auto& id : *list)
            if (engine.findTrack (static_cast<int> (number (id, -1.0))) != nullptr)
                trackIds.push_back (static_cast<int> (number (id, -1.0)));
    }
    else
    {
        for (const auto& track : engine.getTracks())
            if (track->kind == Track::Kind::instrument || track->kind == Track::Kind::audio)
                trackIds.push_back (track->id);
    }

    const bool everything = ! input.hasProperty ("track_ids");

    for (const auto id : trackIds)
        if (const auto* track = engine.findTrack (id); track != nullptr && track->isFrozen())
            return failure ("Track " + juce::String (id) + " (" + track->name + ") is frozen: unfreeze it first.");

    constexpr double near = 1.0e-6;

    const auto splitAt = [this, &trackIds] (double ppq)
    {
        for (const auto id : trackIds)
            for (const auto& clip : engine.getClips (id))
                if (clip.start < ppq - near && clip.start + clip.length > ppq + near)
                    engine.splitClip (id, clip.id, ppq);
    };

    // Clips from `from` on move by delta (later ones first when moving later, so none lands on another).
    const auto shiftFrom = [this, &trackIds, everything] (double from, double delta)
    {
        for (const auto id : trackIds)
        {
            auto clips = engine.getClips (id);
            std::sort (clips.begin(), clips.end(), [delta] (const MidiClip& a, const MidiClip& b) { return delta > 0.0 ? a.start > b.start : a.start < b.start; });

            for (const auto& clip : clips)
                if (clip.start >= from - near)
                    engine.moveClip (id, clip.id, id, juce::jmax (0.0, clip.start + delta));

            if (const auto* lanes = engine.getAutomation (id))
            {
                auto changed = *lanes;

                for (auto& lane : changed)
                {
                    if (lane.points.empty())
                        continue;

                    const auto held = Automation::valueAt (lane.points, from);

                    for (auto& point : lane.points)
                        if (point.ppq >= from - near)
                            point.ppq += delta;

                    if (delta > 0.0)
                    {
                        lane.points.push_back ({ from, held });
                        lane.points.push_back ({ from + delta, held });
                    }

                    lane.points = Automation::tidy (std::move (lane.points));
                }

                engine.setAutomationLanes (id, std::move (changed));
            }
        }

        if (everything && ! engine.getMainAutomation().empty())
        {
            auto points = engine.getMainAutomation();
            const auto held = Automation::valueAt (points, from);

            for (auto& point : points)
                if (point.ppq >= from - near)
                    point.ppq += delta;

            if (delta > 0.0)
            {
                points.push_back ({ from, held });
                points.push_back ({ from + delta, held });
            }

            engine.setMainAutomation (Automation::tidy (std::move (points)));
        }
    };

    // What's in [a, b) goes (the cut clips' parts inside it, and the lanes' points).
    const auto removeRange = [this, &trackIds, everything, &splitAt] (double a, double b)
    {
        splitAt (a);
        splitAt (b);

        for (const auto id : trackIds)
        {
            for (const auto& clip : engine.getClips (id))
                if (clip.start >= a - near && clip.start + clip.length <= b + near)
                    engine.deleteClip (id, clip.id);

            if (const auto* lanes = engine.getAutomation (id))
            {
                auto changed = *lanes;

                for (auto& lane : changed)
                {
                    if (lane.points.empty())
                        continue;

                    const auto after = Automation::valueAt (lane.points, b);
                    lane.points.erase (std::remove_if (lane.points.begin(), lane.points.end(),
                                                       [a, b] (const AutomationPoint& p) { return p.ppq >= a - near && p.ppq < b - near; }),
                                       lane.points.end());
                    lane.points.push_back ({ b, after });
                    lane.points = Automation::tidy (std::move (lane.points));
                }

                engine.setAutomationLanes (id, std::move (changed));
            }
        }

        if (everything && ! engine.getMainAutomation().empty())
        {
            auto points = engine.getMainAutomation();
            const auto after = Automation::valueAt (points, b);
            points.erase (std::remove_if (points.begin(), points.end(), [a, b] (const AutomationPoint& p) { return p.ppq >= a - near && p.ppq < b - near; }),
                          points.end());
            points.push_back ({ b, after });
            engine.setMainAutomation (Automation::tidy (std::move (points)));
        }
    };

    // A copy of [a, b) put at `to`, where there's room already (the clips and the lanes' points).
    const auto copyRange = [this, &trackIds, everything, &splitAt] (double a, double b, double to)
    {
        splitAt (a);
        splitAt (b);

        for (const auto id : trackIds)
        {
            for (const auto& clip : engine.getClips (id))
                if (clip.start >= a - near && clip.start + clip.length <= b + near)
                {
                    const auto copy = engine.copyClip (id, clip.id, id, to + (clip.start - a));

                    if (copy > 0)
                        madeClips.insert ({ id, copy });
                }

            if (const auto* lanes = engine.getAutomation (id))
            {
                auto changed = *lanes;

                for (auto& lane : changed)
                {
                    if (lane.points.empty())
                        continue;

                    std::vector<AutomationPoint> copied { { to, Automation::valueAt (lane.points, a) } };

                    for (const auto& point : lane.points)
                        if (point.ppq >= a - near && point.ppq < b - near)
                            copied.push_back ({ to + (point.ppq - a), point.value });

                    copied.push_back ({ to + (b - a) - near * 10.0, Automation::valueAt (lane.points, b - near * 10.0) });
                    lane.points.insert (lane.points.end(), copied.begin(), copied.end());
                    lane.points = Automation::tidy (std::move (lane.points));
                }

                engine.setAutomationLanes (id, std::move (changed));
            }
        }

        if (everything && ! engine.getMainAutomation().empty())
        {
            auto points = engine.getMainAutomation();
            std::vector<AutomationPoint> copied { { to, Automation::valueAt (points, a) } };

            for (const auto& point : points)
                if (point.ppq >= a - near && point.ppq < b - near)
                    copied.push_back ({ to + (point.ppq - a), point.value });

            points.insert (points.end(), copied.begin(), copied.end());
            engine.setMainAutomation (Automation::tidy (std::move (points)));
        }
    };

    const auto atBar = juce::jmax (1.0, number (input.getProperty ("at_bar", {}), 1.0));
    const auto fromBar = juce::jmax (1.0, number (input.getProperty ("from_bar", {}), 1.0));

    if (action == "insert")
    {
        if (! input.hasProperty ("at_bar"))
            return failure ("insert: at_bar is where the bars go in.");

        const auto at = barToPpq (atBar);
        splitAt (at);
        shiftFrom (at, barToPpq (atBar + bars) - at);
        return success();
    }

    if (! input.hasProperty ("from_bar"))
        return failure (action + ": from_bar is where the bars start.");

    const auto a = barToPpq (fromBar);
    const auto b = barToPpq (fromBar + bars);
    const auto length = b - a;

    if (action == "delete")
    {
        removeRange (a, b);
        shiftFrom (b, -length);
        return success();
    }

    if (! input.hasProperty ("at_bar"))
        return failure (action + ": at_bar is where they go.");

    if (action == "copy")
    {
        const auto to = barToPpq (atBar);

        if (to > a + near && to < b - near)
            return failure ("at_bar is inside the bars copied: put the copy before or after them.");

        splitAt (to);
        shiftFrom (to, length);
        const auto shift = to <= a + near ? length : 0.0;   // the bars themselves moved along
        copyRange (a + shift, b + shift, to);
        return success();
    }

    if (action == "move")
    {
        // at_bar is where they start afterwards: in the song as it is now, past them that's
        // a length further on.
        auto to = barToPpq (atBar);

        if (to > a + near)
            to += length;

        if (to > a + near && to < b - near)
            return failure ("at_bar is inside the bars moved.");

        if (std::abs (to - a) < near || std::abs (to - b) < near)
            return success();   // already there

        splitAt (to);
        shiftFrom (to, length);
        const auto shift = to <= a + near ? length : 0.0;
        copyRange (a + shift, b + shift, to);
        removeRange (a + shift, b + shift);
        shiftFrom (b + shift, -length);
        return success();
    }

    return failure ("action: insert, delete, copy or move.");
}

//==============================================================================
juce::var AiTools::detectChords (const juce::var& input)
{
    const auto trackId = static_cast<int> (number (input.getProperty ("track_id", {}), -1.0));
    const auto* track = engine.findTrack (trackId);

    if (track == nullptr)
        return failure ("There's no track " + juce::String (trackId) + ".");

    auto result = object();
    auto* fields = result.getDynamicObject();

    if (track->kind == Track::Kind::audio)
    {
        const auto heard = RecordingAnalysis::listen (engine, trackId);

        if (! heard.ok)
            return failure (heard.error);

        static const juce::StringArray names { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        fields->setProperty ("first_bar", heard.firstBar);
        fields->setProperty ("chords", heard.chords);

        if (heard.keyTonic >= 0)
            fields->setProperty ("key", names[heard.keyTonic] + (heard.keyMinor ? " minor" : " major"));

        if (! heard.followsSong)
            fields->setProperty ("note", "The recording has a tempo of its own: its bars aren't the song's.");

        return result;
    }

    if (track->kind != Track::Kind::instrument)
        return failure ("Track " + juce::String (trackId) + " plays no notes or recording.");

    int firstBar = 1, bars = 0;
    const auto chords = SessionPlayers::detectChords (engine.getClips (trackId), engine.getTempoMap(), firstBar, bars);

    if (chords.isEmpty())
        return failure ("That track plays no notes.");

    fields->setProperty ("first_bar", firstBar);
    fields->setProperty ("bars", bars);
    fields->setProperty ("chords", chords);
    return result;
}

//==============================================================================
juce::var AiTools::remember (const juce::var& input)
{
    if (static_cast<bool> (input.getProperty ("clear", false)))
    {
        engine.setAiMemory ({});
        return success();
    }

    const auto text = input.getProperty ("text", {}).toString().trim();

    if (text.isEmpty())
        return failure ("text: what to remember.");

    if (static_cast<bool> (input.getProperty ("replace", false)) || engine.getAiMemory().isEmpty())
        engine.setAiMemory (text);
    else
        engine.setAiMemory (engine.getAiMemory() + "\n" + text);

    auto result = success();
    result.getDynamicObject()->setProperty ("memory", engine.getAiMemory());
    return result;
}

//==============================================================================
// Versions of a part
juce::var AiTools::writeVersions (const juce::var& input)
{
    const auto* list = input.getProperty ("versions", {}).getArray();

    if (list == nullptr || list->size() < 2)
        return failure ("versions: two or three, each with a label and notes.");

    VersionSet set;
    set.name = input.getProperty ("name", "Part").toString().substring (0, 60);

    for (const auto& version : *list)
    {
        if (set.notes.size() >= 3)
            break;

        set.labels.add (version.getProperty ("label", "Version " + juce::String (set.notes.size() + 1)).toString().substring (0, 40));
        set.notes.push_back (notesFrom (version.getProperty ("notes", {})));
    }

    // The first version, written as write_midi_clip writes a clip.
    auto clipInput = object();
    auto* fields = clipInput.getDynamicObject();

    for (const auto* key : { "track_id", "start_bar", "length_bars", "replace" })
        if (input.hasProperty (key))
            fields->setProperty (key, input.getProperty (key, {}));

    const auto written = run ("write_midi_clip", clipInput);

    if (written.hasProperty ("error"))
        return written;

    set.trackId = static_cast<int> (number (input.getProperty ("track_id", {}), -1.0));
    set.clipId = static_cast<int> (number (written.getProperty ("clip_id", {}), 0.0));
    set.id = nextVersionId++;

    if (! engine.setClipNotes (set.trackId, set.clipId, set.notes.front()))
        return failure ("The clip couldn't take the notes.");

    versions.push_back (std::move (set));

    if (versions.size() > 12)
        versions.erase (versions.begin());

    auto result = object();
    result.getDynamicObject()->setProperty ("clip_id", versions.back().clipId);
    result.getDynamicObject()->setProperty ("set_id", versions.back().id);
    result.getDynamicObject()->setProperty ("note", "Version 1 plays now; the user can switch with the version buttons in the AI panel.");
    return result;
}

bool AiTools::pickVersion (int setId, int index)
{
    for (auto& set : versions)
    {
        if (set.id != setId)
            continue;

        if (index < 0 || index >= static_cast<int> (set.notes.size()))
            return false;

        const auto clips = engine.getClips (set.trackId);

        if (std::none_of (clips.begin(), clips.end(), [&set] (const MidiClip& c) { return c.id == set.clipId; }))
            return false;

        if (! engine.setClipNotes (set.trackId, set.clipId, set.notes[static_cast<size_t> (index)]))
            return false;

        set.picked = index;
        return true;
    }

    return false;
}

juce::var AiTools::getVersions() const
{
    juce::Array<juce::var> list;

    for (auto it = versions.rbegin(); it != versions.rend(); ++it)
    {
        const auto clips = engine.getClips (it->trackId);

        if (std::none_of (clips.begin(), clips.end(), [it] (const MidiClip& c) { return c.id == it->clipId; }))
            continue;   // its clip has gone

        auto item = object();
        auto* fields = item.getDynamicObject();
        fields->setProperty ("id", it->id);
        fields->setProperty ("name", it->name);
        fields->setProperty ("track_id", it->trackId);
        fields->setProperty ("clip_id", it->clipId);
        fields->setProperty ("picked", it->picked);

        juce::Array<juce::var> labels;

        for (const auto& label : it->labels)
            labels.add (label);

        fields->setProperty ("labels", labels);
        list.add (item);

        if (list.size() >= 4)
            break;
    }

    return list;
}

//==============================================================================
juce::var AiTools::showPlan (const juce::var& input)
{
    if (static_cast<bool> (input.getProperty ("clear", false)))
    {
        plan = juce::var();
        return success();
    }

    if (const auto* steps = input.getProperty ("steps", {}).getArray())
    {
        auto fresh = object();
        juce::Array<juce::var> list;

        for (const auto& step : *steps)
        {
            auto item = object();
            item.getDynamicObject()->setProperty ("text", step.toString().substring (0, 120));
            item.getDynamicObject()->setProperty ("done", false);
            list.add (item);

            if (list.size() >= 20)
                break;
        }

        fresh.getDynamicObject()->setProperty ("title", input.getProperty ("title", "The plan").toString().substring (0, 80));
        fresh.getDynamicObject()->setProperty ("steps", list);
        plan = fresh;
    }

    if (! plan.isObject())
        return failure ("There's no plan yet: give its steps.");

    if (const auto* done = input.getProperty ("done", {}).getArray())
        if (auto* steps = plan.getProperty ("steps", {}).getArray())
            for (const auto& index : *done)
                if (const auto i = static_cast<int> (number (index, -1.0)); i >= 0 && i < steps->size())
                    steps->getReference (i).getDynamicObject()->setProperty ("done", true);

    return success();
}

//==============================================================================
// Skills: Sonify's mixing know-how and the user's own
juce::File AiTools::userSkillsFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Sonify").getChildFile ("AI Skills");
}

juce::var AiTools::readSkill (const juce::var& input)
{
    const auto name = input.getProperty ("name", {}).toString().trim().trimCharactersAtStart ("/");
    const auto folder = userSkillsFolder();
    const auto files = folder.findChildFiles (juce::File::findFiles, false, "*.md");

    if (name.isEmpty())
    {
        auto result = object();
        result.getDynamicObject()->setProperty ("sonify_skills", Skills::index (Skills::For::mixing));

        juce::Array<juce::var> own;

        for (const auto& file : files)
        {
            juce::StringArray lines;
            lines.addLines (file.loadFileAsString().substring (0, 2000));
            lines.removeEmptyStrings();

            auto item = object();
            item.getDynamicObject()->setProperty ("name", file.getFileNameWithoutExtension());
            item.getDynamicObject()->setProperty ("about", lines.isEmpty() ? juce::String() : lines[0].trimCharactersAtStart ("# ").substring (0, 160));
            own.add (item);
        }

        result.getDynamicObject()->setProperty ("user_skills", own);
        result.getDynamicObject()->setProperty ("user_skills_folder", folder.getFullPathName());
        return result;
    }

    for (const auto& file : files)
    {
        if (file.getFileNameWithoutExtension().equalsIgnoreCase (name))
        {
            auto result = object();
            result.getDynamicObject()->setProperty ("skill", file.loadFileAsString().substring (0, 20000));
            result.getDynamicObject()->setProperty ("from", "the user's own skills");
            return result;
        }
    }

    juce::String text;

    if (const auto read = Skills::read (Skills::For::mixing, name, text); read.failed())
        return failure (read.getErrorMessage() + " (The user's own: call read_skill without a name for the list.)");

    auto result = object();
    result.getDynamicObject()->setProperty ("skill", text);
    return result;
}

//==============================================================================
// Sound search
void AiTools::findSounds (const juce::var& input, std::function<void (const juce::var&)> done)
{
    const auto query = input.getProperty ("query", {}).toString().trim();
    const auto limit = juce::jlimit (1, 30, static_cast<int> (number (input.getProperty ("limit", {}), 12.0)));
    const auto words = wordsOf (query);

    if (words.empty())
        return done (failure ("query: what the sound is, in a few words."));

    const auto places = hooks.soundPlaces != nullptr ? hooks.soundPlaces() : juce::Array<juce::File>();
    auto stillHere = alive;

    juce::Thread::launch ([this, stillHere, places, words, limit, done]
    {
        struct Found { double score; juce::File file; };
        std::vector<Found> found;
        int looked = 0;
        const auto until = juce::Time::getMillisecondCounter() + 6000;

        for (const auto& place : places)
        {
            if (! place.isDirectory())
                continue;

            for (const auto& entry : juce::RangedDirectoryIterator (place, true, "*", juce::File::findFiles))
            {
                if (++looked > 60000 || juce::Time::getMillisecondCounter() > until)
                    break;

                const auto& file = entry.getFile();

                if (! isAudioFile (file))
                    continue;

                const auto name = file.getFileNameWithoutExtension().toLowerCase();
                const auto path = file.getParentDirectory().getFullPathName().toLowerCase().substring (place.getFullPathName().length());
                double score = 0.0;
                int matched = 0;

                for (const auto& word : words)
                {
                    double best = 0.0;

                    for (const auto& w : word)
                    {
                        if (name.contains (w))       best = juce::jmax (best, w == word[0] ? 3.0 : 2.5);
                        else if (path.contains (w))  best = juce::jmax (best, 1.0);
                    }

                    if (best > 0.0)
                        ++matched;

                    score += best;
                }

                // Most of the words, at least: a sound that matches one word of four isn't it.
                if (matched == 0 || matched * 2 < static_cast<int> (words.size()))
                    continue;

                score += matched == static_cast<int> (words.size()) ? 2.0 : 0.0;
                score -= name.length() / 200.0;   // a short, plain name first
                found.push_back ({ score, file });
            }
        }

        std::sort (found.begin(), found.end(), [] (const Found& a, const Found& b) { return a.score > b.score; });

        if (static_cast<int> (found.size()) > limit)
            found.resize (static_cast<size_t> (limit));

        juce::MessageManager::callAsync ([this, stillHere, found, looked, done]
        {
            if (! *stillHere)
                return done (failure ("Sonify closed."));

            juce::Array<juce::var> list;

            for (const auto& f : found)
            {
                auto item = object();
                item.getDynamicObject()->setProperty ("file", f.file.getFullPathName());
                item.getDynamicObject()->setProperty ("name", f.file.getFileName());
                item.getDynamicObject()->setProperty ("folder", f.file.getParentDirectory().getFileName());

                if (const auto bpm = tempoInName (f.file.getFileName()); bpm > 0)
                    item.getDynamicObject()->setProperty ("bpm", bpm);

                list.add (item);
                foundSounds.insert (f.file.getFullPathName());
            }

            auto result = object();
            result.getDynamicObject()->setProperty ("sounds", list);
            result.getDynamicObject()->setProperty ("files_looked_at", looked);

            if (list.isEmpty())
                result.getDynamicObject()->setProperty ("note", "Nothing called that: try other words, or fewer.");

            done (result);
        });
    });
}

juce::var AiTools::importSound (const juce::var& input)
{
    const auto path = input.getProperty ("file", {}).toString();

    // Only what find_sounds found: a file named in a song or a page can't be brought in this way.
    if (foundSounds.count (path) == 0)
        return failure ("Only a file find_sounds found can be imported: search for it first.");

    const auto trackId = static_cast<int> (number (input.getProperty ("track_id", {}), -1.0));
    const auto* track = engine.findTrack (trackId);

    if (track == nullptr || track->kind != Track::Kind::audio)
        return failure ("Sounds go on audio tracks: there's no audio track " + juce::String (trackId) + ".");

    const auto id = engine.importAudio (trackId, juce::File (path), barToPpq (juce::jmax (1.0, number (input.getProperty ("at_bar", {}), 1.0))));

    if (id <= 0)
        return failure ("That file couldn't be read.");

    madeClips.insert ({ trackId, id });
    auto result = object();
    result.getDynamicObject()->setProperty ("clip_id", id);
    return result;
}
