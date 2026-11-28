// D:\workspace\Fanan_web_hub\src\FontLibrary.cpp

#include "FontLibrary.h"
#include "SonifyFonts.h"         // fonts/*.ttf (the folder beside src)
#include "StellaLookAndFeel.h"   // Theme::font, the standard font
#include "StellaRuntimeData.h"   // Inter, the programmed elements' own font

#include <map>
#include <vector>

namespace
{
    /** Which font is which: its name, its group, its files' names in fonts and what it's like. */
    struct Entry
    {
        const char* name;
        const char* group;
        const char* character;
    };

    const Entry entries[]
    {
        { "Inter",              "Clean",     "neutral modern sans, very readable at small sizes" },
        { "Roboto",             "Clean",     "friendly modern sans" },
        { "Montserrat",         "Clean",     "geometric sans, wide and confident" },
        { "Oswald",             "Condensed", "tall condensed sans, strong headings" },
        { "Barlow Condensed",   "Condensed", "narrow technical sans, fits long captions" },
        { "Bebas Neue",         "Condensed", "tall all-capitals display, posters and titles" },
        { "Saira Condensed",    "Condensed", "narrow engineering sans, dense panels" },
        { "Teko",               "Condensed", "tall squared condensed, mixer strips and scoreboards" },
        { "Rajdhani",           "Technical", "squared technical sans, hardware labels" },
        { "Exo 2",              "Technical", "futuristic sans, synths and electronics" },
        { "Orbitron",           "Technical", "wide geometric sci-fi capitals" },
        { "Michroma",           "Technical", "wide squared capitals, studio-hardware nameplates" },
        { "Audiowide",          "Technical", "rounded retro-tech display, 80s gear" },
        { "Russo One",          "Technical", "heavy blocky display, bold titles" },
        { "Saira",              "Technical", "squared engineering sans, clean hardware labels" },
        { "Chakra Petch",       "Technical", "angular cut-corner sans, modern rack gear" },
        { "Jura",               "Technical", "thin rounded technical sans, lab instruments" },
        { "Titillium Web",      "Technical", "crisp squared sans, pro-audio panels" },
        { "Oxanium",            "Technical", "squared display with cut corners, sci-fi consoles" },
        { "Electrolize",        "Technical", "soft squared sans, electronics and synths" },
        { "Share Tech Mono",    "Displays",  "monospaced technical, readouts and screens" },
        { "VT323",              "Displays",  "pixel terminal, LCD and old computer screens" },
        { "Roboto Mono",        "Displays",  "clean monospaced, values and numbers" },
        { "Press Start 2P",     "Displays",  "8-bit game pixels, chiptune" },
        { "Doto",               "Displays",  "dot-matrix characters, LED matrix screens" },
        { "Silkscreen",         "Displays",  "small bitmap capitals, tiny pixel labels" },
        { "Pixelify Sans",      "Displays",  "chunky readable pixels, retro game screens" },
        { "Major Mono Display", "Displays",  "wide monospaced display, experimental readouts" },
        { "Space Mono",         "Displays",  "quirky monospaced, retro-future terminals" },
        { "IBM Plex Mono",      "Displays",  "engineered monospaced, precise values" },
        { "Workbench",          "Displays",  "scan-line CRT characters, old monitors" },
        { "Playfair Display",   "Classic",   "elegant high-contrast serif, vintage and luxury" },
        { "Cinzel",             "Classic",   "engraved Roman capitals, classic and orchestral" },
        { "Abril Fatface",      "Classic",   "heavy high-contrast serif, bold vintage titles" },
        { "DM Serif Display",   "Classic",   "elegant display serif, boutique gear" },
        { "Bodoni Moda",        "Classic",   "fashion high-contrast serif, luxury" },
        { "Marcellus",          "Classic",   "refined Roman capitals, classical instruments" },
        { "Righteous",          "Retro",     "rounded 70s display" },
        { "Monoton",            "Retro",     "neon tube outlines, disco and synthwave titles" },
        { "Pacifico",           "Retro",     "brush script, surf and vintage logos" },
        { "Black Ops One",      "Stencil",   "heavy military stencil, rugged pedals" },
        { "Stardos Stencil",    "Stencil",   "classic serif stencil, flight cases and crates" },
        { "Saira Stencil One",  "Stencil",   "modern squared stencil, industrial gear" },
        { "Wallpoet",           "Stencil",   "segmented stencil capitals, LED signs" },
        { "Limelight",          "Vintage",   "art deco marquee, 1920s theatre and radio" },
        { "Poiret One",         "Vintage",   "thin geometric art deco, elegant and light" },
        { "Rye",                "Vintage",   "western saloon slab, americana and country" },
        { "Alfa Slab One",      "Vintage",   "heavy slab serif, bold old-amp nameplates" },
        { "Graduate",           "Vintage",   "college block slab, varsity lettering" },
        { "Lobster",            "Script",    "bold connected script, vintage logos" },
        { "Kaushan Script",     "Script",    "energetic brush script, handwritten nameplates" },
        { "Mr Dafoe",           "Script",    "fast slanted signature, guitar-amp logos" },
        { "Grand Hotel",        "Script",    "upright retro script, 50s signage" },
        { "Damion",             "Script",    "casual flowing script, boutique pedals" },
        { "Sacramento",         "Script",    "thin monoline script, light signatures" },
        { "Anton",              "Heavy",     "tall heavy condensed, loud titles" },
        { "Archivo Black",      "Heavy",     "wide heavy grotesque, punchy names" },
        { "Bungee",             "Heavy",     "chunky signage capitals, urban and bold" },
        { "Rubik Mono One",     "Heavy",     "rounded heavy monospaced capitals, playful and loud" },
        { "Shrikhand",          "Heavy",     "fat swashy italic, funky and warm" },
        { "Racing Sans One",    "Heavy",     "slanted speed lettering, drive and distortion" },
        { "Faster One",         "Heavy",     "speed-lined italic, motion and overdrive" },
        { "Metal Mania",        "Heavy",     "spiky metal lettering, heavy guitar" },
        { "Pirata One",         "Heavy",     "blackletter gothic, dark and doom" },
        { "Nunito",             "Rounded",   "soft rounded sans, friendly modern" },
        { "Quicksand",          "Rounded",   "light geometric rounded, gentle and airy" },
        { "Comfortaa",          "Rounded",   "round geometric display, soft tech" },
        { "Fredoka",            "Rounded",   "bubbly rounded, playful and bold" },
    };

    juce::String keyOf (const juce::String& name)
    {
        return name.toLowerCase().removeCharacters (" -_");
    }

    /** A font file by its name in the fonts folder ("Bebas_Neue-Regular.ttf"). */
    const char* fileNamed (const juce::String& fileName, int& size)
    {
        for (int i = 0; i < SonifyFonts::namedResourceListSize; ++i)
        {
            if (fileName.equalsIgnoreCase (SonifyFonts::getNamedResourceOriginalFilename (SonifyFonts::namedResourceList[i])))
                return SonifyFonts::getNamedResource (SonifyFonts::namedResourceList[i], size);
        }

        size = 0;
        return nullptr;
    }

    std::vector<FontLibrary::Family> makeFamilies()
    {
        std::vector<FontLibrary::Family> list;

        for (const auto& e : entries)
        {
            FontLibrary::Family f;
            f.name = e.name;
            f.group = e.group;
            f.character = e.character;

            if (f.name == "Inter")
            {
                f.regular = StellaRuntimeData::inter_regular_ttf;
                f.regularSize = StellaRuntimeData::inter_regular_ttfSize;
                f.bold = StellaRuntimeData::inter_bold_ttf;
                f.boldSize = StellaRuntimeData::inter_bold_ttfSize;
            }
            else
            {
                const auto stem = f.name.replaceCharacter (' ', '_');
                f.regular = fileNamed (stem + "-Regular.ttf", f.regularSize);
                f.bold = fileNamed (stem + "-Bold.ttf", f.boldSize);

                // A variable font: the one file is both, its weight set as it's drawn.
                if (f.regular == nullptr)
                {
                    f.regular = f.bold = fileNamed (stem + "-Variable.ttf", f.regularSize);
                    f.boldSize = f.regularSize;
                    f.variable = f.regular != nullptr;
                }
            }

            if (f.regular != nullptr && f.regularSize > 0)
                list.push_back (f);
        }

        return list;
    }

    juce::CriticalSection typefaceLock;

    juce::Typeface::Ptr typefaceFor (const FontLibrary::Family& f, bool bold)
    {
        // Never destroyed: a static's destructor runs after JUCE has shut down, and letting these
        // typefaces go then crashed Sonify as it closed (JUCE's own cache of them is gone by then).
        // The system takes them back with the rest of the process.
        static auto& made = *new std::map<juce::String, juce::Typeface::Ptr>();
        const bool hasBold = f.bold != nullptr && f.boldSize > 0;
        const auto key = f.name + (bold && hasBold ? "|bold" : "|regular");

        const juce::ScopedLock lock (typefaceLock);

        if (const auto found = made.find (key); found != made.end())
            return found->second;

        auto typeface = bold && hasBold ? juce::Typeface::createSystemTypefaceFor (f.bold, (size_t) f.boldSize)
                                        : juce::Typeface::createSystemTypefaceFor (f.regular, (size_t) f.regularSize);
        // A variable font at its weight: 400, or bold 700 (as near as it goes; one without a
        // weight axis is drawn as it is).
        if (f.variable && typeface != nullptr)
        {
            const juce::FontFeatureTag weight ("wght");

            if (const auto range = typeface->getRangeForVariable (weight))
            {
                const std::vector<juce::FontVariableSetting> settings { { weight, range->clipValue (bold ? 700.0f : 400.0f) } };

                if (auto weighted = typeface->cloneWithVariableSettings (settings))
                    typeface = weighted;
            }
        }

        made[key] = typeface;
        return typeface;
    }
}

//==============================================================================
const std::vector<FontLibrary::Family>& FontLibrary::families()
{
    static const auto list = makeFamilies();
    return list;
}

juce::StringArray FontLibrary::groups()
{
    juce::StringArray names;

    for (const auto& f : families())
        names.addIfNotAlreadyThere (f.group);

    return names;
}

const FontLibrary::Family* FontLibrary::find (const juce::String& name)
{
    const auto wanted = keyOf (name);

    if (wanted.isEmpty())
        return nullptr;

    for (const auto& f : families())
        if (keyOf (f.name) == wanted)
            return &f;

    return nullptr;
}

juce::String FontLibrary::canonical (const juce::String& name)
{
    const auto* f = find (name);
    return f != nullptr ? f->name : juce::String();
}

juce::Font FontLibrary::font (const juce::String& family, float height, bool bold)
{
    const auto* f = find (family);

    if (f == nullptr)
        return Theme::font (height, bold);

    if (auto typeface = typefaceFor (*f, bold))
        return juce::Font (juce::FontOptions (typeface).withHeight (juce::jmax (1.0f, height)));

    return Theme::font (height, bold);
}

bool FontLibrary::file (const juce::String& family, bool bold, const void*& data, int& size)
{
    const auto* f = find (family);

    if (f == nullptr)
        return false;

    const bool hasBold = f->bold != nullptr && f->boldSize > 0;
    data = bold && hasBold ? f->bold : f->regular;
    size = bold && hasBold ? f->boldSize : f->regularSize;
    return data != nullptr && size > 0;
}

juce::String FontLibrary::describe()
{
    juce::StringArray lines;

    for (const auto& group : groups())
    {
        juce::StringArray names;

        for (const auto& f : families())
            if (f.group == group)
                names.add (f.name + " (" + f.character + ")");

        lines.add (group + ": " + names.joinIntoString ("; "));
    }

    return lines.joinIntoString ("\n");
}
