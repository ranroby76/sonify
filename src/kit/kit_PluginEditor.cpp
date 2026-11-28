// D:\workspace\Fanan_web_hub\src\kit\kit_PluginEditor.cpp

#include "PluginEditor.h"
#include "LayerDoc.h"
#include "PluginAssets.h"
#include "PluginDesign.h"
#include "WasmElements.h"

//==============================================================================
SonifyPluginEditor::SonifyPluginEditor (SonifyPluginProcessor& owner)
    : AudioProcessorEditor (owner), processor (owner)
{
    setLookAndFeel (&lookAndFeel);

    // Its pictures and looks, unpacked where the window's code reads them (a look's pictures
    // by name, as in the studio).
    const auto gui = PluginAssets::guiFolder();
    LayerImages::setFolder (gui.getChildFile (GuiLayout::imagesFolder));
    looks.setGuiFolder (gui);

    canvas.setLooks (looks);
    canvas.setPanelOnly (true);
    canvas.setGuiFolder (gui);

    canvas.onParameterChanged = [this] (int index, float value)
    {
        processor.setValueFromWindow (index, value);

        // The chosen preset's values aren't its own any more: it shows a *.
        if (processor.presets.getCurrent() >= 0 && ! processor.presets.isModified())
        {
            processor.presets.setModified (true);
            canvas.setPresets (processor.presets.getMenu());
        }
    };

    canvas.onNote = [this] (int note, float velocity)
    {
        if (velocity > 0.0f)
            processor.keyboard.noteOn (1, note, velocity);
        else
            processor.keyboard.noteOff (1, note, 0.0f);
    };

    canvas.isNoteDown = [this] (int note) { return processor.keyboard.isNoteOnForChannels (0xffff, note); };

    // The preset manager: the plugin's presets, the user's own (Save, Save as, Load), banks.
    presetUi.getValues = [this] { return processor.currentValues(); };
    presetUi.apply = [this] (const Preset& preset)
    {
        processor.applyPreset (preset);
        pushParameters (true);
    };
    presetUi.changed = [this] { canvas.setPresets (processor.presets.getMenu()); };
    canvas.onPresetChosen = [this] (int index) { presetUi.choose (index); };
    canvas.onPresetAction = [this] (PresetAction action) { presetUi.perform (action); };

    // What its meters, lamps and scopes watch.
    canvas.readLevel = [this] (const juce::String& source, bool rms) { return processor.takeLevel (source, rms); };
    canvas.readScope = [this] (const juce::String& source, float* destination, int numSamples) { processor.readScope (source, destination, numSamples); };
    canvas.onSourcesChanged = [this] (const juce::StringArray& levels, const juce::StringArray& scopes) { processor.setWindowSources (levels, scopes); };

    // The programmed elements (the toolbox's and the plugin's own), compiled in.
    {
        std::string error;
        std::shared_ptr<WasmElements> elements (WasmElements::load ({}, error));
        canvas.setElements (elements);
    }

    canvas.setLayout (PluginDesign::window());
    pushParameters (true);
    canvas.setPresets (processor.presets.getMenu());

    // A protected plugin: its Register button opens the Registration window, until it's registered.
    if (processor.isProtected())
    {
        canvas.onRegistrationClicked = [this] { showRegistration(); };
        wasRegistered = processor.isRegistered();
        canvas.setRegistered (wasRegistered);
    }

    // A sampler whose blobs aren't here: which, and where they're looked for.
    if (const auto missing = processor.getMissingInstruments(); ! missing.isEmpty())
    {
        libraryBar.setText ("Not on this computer: " + missing.joinIntoString (", ") + ". Put the blobs in "
                                + processor.libraryFolder().getFullPathName(), juce::dontSendNotification);
        libraryBar.setColour (juce::Label::backgroundColourId, juce::Colour (0xff3a2a14));
        libraryBar.setColour (juce::Label::textColourId, juce::Colour (0xffffd28a));
        libraryBar.setFont (juce::FontOptions (13.0f));
        addAndMakeVisible (libraryBar);
    }

    addAndMakeVisible (canvas);

    // Its window: the panel and the side panels joined to it (a preset manager's).
    shownWindow = canvas.windowBounds();
    const auto bars = libraryBar.isVisible() ? barHeight : 0;
    setResizable (true, true);
    setResizeLimits (juce::jmax (120, shownWindow.getWidth() / 4), juce::jmax (90, shownWindow.getHeight() / 4),
                     shownWindow.getWidth() * 3, shownWindow.getHeight() * 3 + bars);

    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio ((double) shownWindow.getWidth() / (double) juce::jmax (1, shownWindow.getHeight() + bars));

    setSize (shownWindow.getWidth(), shownWindow.getHeight() + bars);
    canvas.onWindowChanged = [this] { followWindow(); };

    startTimerHz (15);
}

SonifyPluginEditor::~SonifyPluginEditor()
{
    stopTimer();
    presetUi.getValues = nullptr;
    presetUi.apply = nullptr;
    presetUi.changed = nullptr;
    registration = nullptr;
    setLookAndFeel (nullptr);
}

void SonifyPluginEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black);
}

void SonifyPluginEditor::resized()
{
    auto area = getLocalBounds();

    if (libraryBar.isVisible())
        libraryBar.setBounds (area.removeFromBottom (barHeight));

    canvas.setBounds (area);

    if (registration != nullptr)
        registration->setBounds (getLocalBounds());
}

//==============================================================================
void SonifyPluginEditor::timerCallback()
{
    // Automation, the host's own controls and presets move its knobs too.
    pushParameters (false);
    canvas.setPresets (processor.presets.getMenu());

    // Registered meanwhile (here, or in another copy of it): the badge goes.
    if (processor.isProtected() && processor.isRegistered() != wasRegistered)
    {
        wasRegistered = processor.isRegistered();
        canvas.setRegistered (wasRegistered);
    }
}

void SonifyPluginEditor::pushParameters (bool always)
{
    const auto count = (size_t) processor.getNumPluginParameters();
    bool changed = always || shown.size() != count;

    for (size_t i = 0; i < count && ! changed; ++i)
        changed = std::abs (shown[i] - processor.getValue ((int) i)) > 1.0e-6f;

    if (! changed)
        return;

    shown.resize (count);
    juce::Array<PluginCanvas::Param> params;

    for (size_t i = 0; i < count; ++i)
    {
        const auto& info = processor.getInfo ((int) i);
        shown[i] = processor.getValue ((int) i);

        PluginCanvas::Param p;
        p.index = (int) i;
        p.id = juce::String::fromUTF8 (info.id.c_str());
        p.name = juce::String::fromUTF8 (info.name.c_str());
        p.unit = juce::String::fromUTF8 (info.unit.c_str());
        p.min = info.min;
        p.max = info.max;
        p.def = info.def;
        p.skew = info.skew;
        p.value = shown[i];
        params.add (p);
    }

    canvas.setParameters (params);
}

// A side panel opened or closed: the window as much wider or narrower, at the size it's shown.
void SonifyPluginEditor::followWindow()
{
    const auto window = canvas.windowBounds();
    const double scale = shownWindow.getWidth() > 0 ? (double) canvas.getWidth() / shownWindow.getWidth() : 1.0;
    const auto bars = getHeight() - canvas.getHeight();
    shownWindow = window;

    setResizeLimits (1, 1, 1 << 16, 1 << 16);

    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio (0.0);

    setSize (juce::roundToInt (window.getWidth() * scale), juce::roundToInt (window.getHeight() * scale) + bars);

    setResizeLimits (juce::jmax (120, window.getWidth() / 4), juce::jmax (90, window.getHeight() / 4),
                     window.getWidth() * 3, window.getHeight() * 3 + bars);

    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio ((double) window.getWidth() / (double) juce::jmax (1, window.getHeight() + bars));
}

//==============================================================================
namespace
{
    const juce::Colour problemColour { 0xffff8a80 };
    const juce::Colour demoColour { 0xffffc940 };

    /** A serial as typed or pasted: its digits only, grouped 12345-67890 when it's all of one. */
    juce::String serialShown (const juce::String& text)
    {
        const auto digits = stella::licence::clean (text.substring (0, 200).toRawUTF8()).substr (0, 16);

        if (digits.size() == (size_t) stella::licence::serialLength)
            return juce::String::fromUTF8 (stella::licence::grouped (digits).c_str());

        return juce::String::fromUTF8 (digits.c_str());
    }
}

/** The Registration window, inside the plugin's own window (a host may not like a plugin
    opening windows of its own), the same as Sonify's: the plugin's name and maker, whether it's
    registered or what its demo does, this computer's ID with Copy ID, the serial (typed, or
    Paste), Register, and what came of it. The panel behind it is dimmed; Close, Esc or a click
    beside it puts it away. */
class SonifyPluginEditor::RegistrationPanel final : public juce::Component
{
public:
    RegistrationPanel (SonifyPluginProcessor& p, std::function<void()> onClose)
        : processor (p), close (std::move (onClose))
    {
        setWantsKeyboardFocus (true);

        const auto name = processor.getRegistrationName();
        const auto vendor = processor.getRegistrationVendor();

        title.setText (name, juce::dontSendNotification);
        title.setFont (Theme::font (21.0f, true));
        title.setColour (juce::Label::textColourId, Theme::text);

        byLine.setText (vendor.isNotEmpty() ? "by " + vendor : juce::String(), juce::dontSendNotification);
        byLine.setFont (Theme::font (13.5f));
        byLine.setColour (juce::Label::textColourId, Theme::muted);

        status.setFont (Theme::font (13.5f, true));
        status.setJustificationType (juce::Justification::centredLeft);

        const auto seller = vendor.isNotEmpty() ? vendor : juce::String ("its seller");
        steps.setText ("To register it: copy your computer ID and give it to " + seller + " where you bought " + name
                           + " (their site asks for it). You get a serial back: type or paste it below and press Register. "
                             "It's kept on this computer, so you only do this once here.",
                       juce::dontSendNotification);
        steps.setFont (Theme::font (13.5f));
        steps.setColour (juce::Label::textColourId, Theme::text.withAlpha (0.85f));
        steps.setJustificationType (juce::Justification::topLeft);
        steps.setMinimumHorizontalScale (1.0f);

        for (auto* label : { &idHeading, &serialHeading })
        {
            label->setFont (Theme::font (12.5f, true));
            label->setColour (juce::Label::textColourId, Theme::muted);
        }

        idHeading.setText ("YOUR COMPUTER ID", juce::dontSendNotification);
        serialHeading.setText ("YOUR SERIAL", juce::dontSendNotification);

        const auto id = processor.getComputerId();
        idText.setText (id.isNotEmpty() ? id : juce::String ("Can't be read on this computer"), juce::dontSendNotification);
        idText.setFont (id.isNotEmpty() ? juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 20.0f, juce::Font::bold))
                                        : Theme::font (14.0f));
        idText.setColour (juce::Label::textColourId, id.isNotEmpty() ? Theme::text : problemColour);
        idText.setJustificationType (juce::Justification::centred);

        copyButton.setTooltip ("Copies your computer ID, to paste on the seller's site");
        copyButton.setEnabled (id.isNotEmpty());
        copyButton.onClick = [this, id]
        {
            juce::SystemClipboard::copyTextToClipboard (id);
            say ("Your computer ID is copied. Paste it on the seller's site.", false, false);
        };

        serialEditor.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 17.0f, juce::Font::plain)));
        serialEditor.setInputRestrictions (16, "0123456789-");   // digits (and the dash): anything else typed or pasted is left out
        serialEditor.setIndents (10, 8);
        serialEditor.setJustification (juce::Justification::centredLeft);
        serialEditor.setTextToShowWhenEmpty ("00000-00000", Theme::muted);
        serialEditor.onReturnKey = [this] { registerNow(); };
        serialEditor.onEscapeKey = [this] { closeNow(); };
        serialEditor.onTextChange = [this] { message.setText ({}, juce::dontSendNotification); };

        pasteButton.setTooltip ("Pastes the serial you copied");
        pasteButton.onClick = [this]
        {
            serialEditor.setText (serialShown (juce::SystemClipboard::getTextFromClipboard()), true);
            serialEditor.grabKeyboardFocus();
        };

        registerButton.setColour (juce::TextButton::buttonColourId, Theme::accent);
        registerButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
        registerButton.onClick = [this] { registerNow(); };
        closeButton.onClick = [this] { closeNow(); };

        message.setFont (Theme::font (13.5f));
        message.setJustificationType (juce::Justification::topLeft);
        message.setMinimumHorizontalScale (1.0f);

        for (auto* c : std::initializer_list<juce::Component*> { &title, &byLine, &status, &steps, &idHeading, &idText, &copyButton,
                                                                 &serialHeading, &serialEditor, &pasteButton, &registerButton,
                                                                 &closeButton, &message })
            card.addAndMakeVisible (c);

        addAndMakeVisible (card);
        layOutCard();
        showStatus();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.6f));   // the panel behind, dimmed

        const auto box = card.getBoundsInParent().toFloat();
        g.setColour (Theme::panel);
        g.fillRoundedRectangle (box, 10.0f);
        g.setColour (Theme::text.withAlpha (0.12f));
        g.drawRoundedRectangle (box.reduced (0.5f), 10.0f, 1.0f);
    }

    void resized() override
    {
        // 540 x 440 where it fits; in a small window, smaller and whole.
        const auto scale = juce::jlimit (0.4f, 1.0f, juce::jmin ((float) (getWidth() - 16) / (float) cardWidth,
                                                                 (float) (getHeight() - 16) / (float) cardHeight));
        card.setTransform (juce::AffineTransform::scale (scale)
                               .translated (((float) getWidth() - (float) cardWidth * scale) * 0.5f,
                                            ((float) getHeight() - (float) cardHeight * scale) * 0.5f));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        // A click on the dimmed panel, beside the card, puts it away.
        if (! card.getBoundsInParent().contains (e.getPosition()))
            closeNow();
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey)
        {
            closeNow();
            return true;
        }

        return false;
    }

    void showStatus()
    {
        const bool registered = processor.isRegistered();
        const auto demo = processor.getDemoText();
        juce::String text;

        if (registered)
            text = juce::String::fromUTF8 ("\xe2\x9c\x93  Registered on this computer: it plays fully");
        else if (demo.isEmpty())
            text = "Its license.soni file is missing: it plays its demo";
        else
            text = "Demo: " + demo;

        status.setText ("  " + text, juce::dontSendNotification);
        status.setColour (juce::Label::textColourId, registered ? Theme::accent : demo.isEmpty() ? problemColour : demoColour);
        registerButton.setEnabled (! registered);
        repaint();
    }

private:
    static constexpr int cardWidth = 540, cardHeight = 440;

    void layOutCard()
    {
        card.setBounds (0, 0, cardWidth, cardHeight);
        auto area = card.getLocalBounds().reduced (24, 20);

        title.setBounds (area.removeFromTop (30));
        byLine.setBounds (area.removeFromTop (byLine.getText().isNotEmpty() ? 20 : 0));
        area.removeFromTop (10);
        status.setBounds (area.removeFromTop (28));
        area.removeFromTop (12);
        steps.setBounds (area.removeFromTop (76));
        area.removeFromTop (12);

        idHeading.setBounds (area.removeFromTop (18));
        area.removeFromTop (4);
        auto row = area.removeFromTop (40);
        copyButton.setBounds (row.removeFromRight (104).reduced (0, 4));
        row.removeFromRight (10);
        idText.setBounds (row);
        area.removeFromTop (14);

        serialHeading.setBounds (area.removeFromTop (18));
        area.removeFromTop (4);
        row = area.removeFromTop (38);
        pasteButton.setBounds (row.removeFromRight (104).reduced (0, 3));
        row.removeFromRight (10);
        serialEditor.setBounds (row);
        area.removeFromTop (16);

        row = area.removeFromTop (36);
        closeButton.setBounds (row.removeFromRight (100));
        row.removeFromRight (10);
        registerButton.setBounds (row.removeFromRight (140));
        area.removeFromTop (10);
        message.setBounds (area);
    }

    void say (const juce::String& text, bool problem, bool good)
    {
        message.setText (text, juce::dontSendNotification);
        message.setColour (juce::Label::textColourId, problem ? problemColour : good ? Theme::accent : Theme::muted);
    }

    void registerNow()
    {
        const auto typed = serialEditor.getText().trim();

        if (typed.isEmpty())
        {
            say ("Type or paste your serial first.", true, false);
            serialEditor.grabKeyboardFocus();
            return;
        }

        if (const auto why = processor.registerSerial (typed); why.isNotEmpty())
        {
            say (why, true, false);
            return;
        }

        showStatus();
        say ("Thank you! " + processor.getRegistrationName() + " is registered on this computer and plays fully from now on.", false, true);
    }

    void closeNow()
    {
        if (close != nullptr)
            juce::MessageManager::callAsync ([call = close] { call(); });
    }

    SonifyPluginProcessor& processor;
    std::function<void()> close;

    juce::Component card;
    juce::Label title, byLine, status, steps, idHeading, serialHeading, idText, message;
    juce::TextButton copyButton { "Copy ID" }, pasteButton { "Paste" }, registerButton { "Register" }, closeButton { "Close" };
    juce::TextEditor serialEditor;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RegistrationPanel)
};

//==============================================================================
// The Registration window, over the panel: this computer's ID (sent to the maker), and the
// serial they send back.
void SonifyPluginEditor::showRegistration()
{
    if (registration != nullptr)
        return;

    registration = std::make_unique<RegistrationPanel> (processor, [safeThis = juce::Component::SafePointer<SonifyPluginEditor> (this)]
    {
        if (safeThis != nullptr)
        {
            safeThis->registration = nullptr;
            safeThis->timerCallback();   // registered meanwhile: the Register button goes
        }
    });

    addAndMakeVisible (*registration);
    registration->setBounds (getLocalBounds());
    registration->grabKeyboardFocus();
}
