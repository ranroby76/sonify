// D:\workspace\Fanan_web_hub\src\zodiak\ZodiakRack.cpp
#include "ZodiakRack.h"
#include "../Preferences.h"     // SettingsFolder: Sonify's own folder
#include "../InternalPlugin.h"  // Internals: Sonify's own plugins

namespace zodiak::rack
{
    //==========================================================================
    //  The plugins' open windows
    //==========================================================================
    namespace
    {
        juce::Array<EditorCloser*>& closers()
        {
            static juce::Array<EditorCloser*> list;
            return list;
        }
    }

    EditorCloser::EditorCloser()    { closers().add (this); }
    EditorCloser::~EditorCloser()   { closers().removeAllInstancesOf (this); }

    void closeEditorsOf (juce::AudioProcessor* plugin)
    {
        if (plugin == nullptr) return;
        const auto list = closers();
        for (auto* c : list)
            if (closers().contains (c)) c->closeEditorOf (plugin);
        if (auto* ed = plugin->getActiveEditor())
            delete ed;
    }

    //==========================================================================
    //  Hosted
    //==========================================================================
    Hosted::~Hosted()
    {
        if (instance != nullptr)
        {
            closeEditorsOf (instance.get());
            instance->releaseResources();
            instance.reset();
        }
    }

    void Hosted::prepare (double sampleRate, int maxBlock)
    {
        if (instance == nullptr) return;
        const int chans = juce::jmax (2, instance->getTotalNumInputChannels(), instance->getTotalNumOutputChannels());
        io.setSize (chans, juce::jmax (1, maxBlock), false, true, false);
        noMidi.ensureSize (64);
        instance->setRateAndBufferSizeDetails (sampleRate, maxBlock);
        instance->prepareToPlay (sampleRate, maxBlock);
    }

    void Hosted::play (float* L, float* R, int n, juce::MidiBuffer& midi, bool isInstrument) noexcept
    {
        if (instance == nullptr || n <= 0) return;
        if (n > io.getNumSamples())
            n = io.getNumSamples();

        const int chans = io.getNumChannels();
        juce::AudioBuffer<float> part (io.getArrayOfWritePointers(), chans, n);

        if (isInstrument)
            part.clear();
        else
        {
            part.copyFrom (0, 0, L, n);
            part.copyFrom (1, 0, R, n);
            for (int c = 2; c < chans; ++c) part.clear (c, 0, n);
        }

        instance->processBlock (part, midi);

        const int outs = instance->getTotalNumOutputChannels();
        std::copy_n (part.getReadPointer (0), n, L);
        std::copy_n (part.getReadPointer (outs >= 2 ? 1 : 0), n, R);
    }

    //==========================================================================
    //  Rack
    //==========================================================================
    Rack::Rack()
    {
        fx.reserve ((size_t) kMaxInserts);
    }

    void Rack::prepare (double sampleRate, int maxBlock)
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        sr = sampleRate;
        block = maxBlock;
        for (auto& i : fx)
        {
            if (i->builtIn != nullptr) i->builtIn->prepare (sampleRate, maxBlock);
            if (i->plugin != nullptr)  i->plugin->prepare (sampleRate, maxBlock);
        }
    }

    int Rack::addBuiltIn (int kind)
    {
        auto ins = std::make_unique<Insert>();
        ins->type = Insert::builtInType;
        ins->builtIn = std::make_unique<inserts::BuiltIn> (kind);
        ins->builtIn->prepare (sr, block);

        const juce::SpinLock::ScopedLockType sl (lock);
        if ((int) fx.size() >= kMaxInserts) return 0;
        ins->uid = nextUid++;
        const int uid = ins->uid;
        fx.push_back (std::move (ins));
        return uid;
    }

    int Rack::addPlugin (std::unique_ptr<Hosted> plugin)
    {
        if (plugin == nullptr) return 0;
        auto ins = std::make_unique<Insert>();
        ins->type = Insert::pluginType;
        ins->plugin = std::move (plugin);

        int uid = 0;
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            if ((int) fx.size() < kMaxInserts)
            {
                ins->uid = uid = nextUid++;
                fx.push_back (std::move (ins));
            }
        }
        return uid;     // a full list: `ins` (and the plugin) go here, off the lock
    }

    bool Rack::replaceWithPlugin (int uid, std::unique_ptr<Hosted> plugin)
    {
        if (plugin == nullptr) return false;
        auto ins = std::make_unique<Insert>();
        ins->type = Insert::pluginType;
        ins->plugin = std::move (plugin);

        std::unique_ptr<Insert> old;
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            for (auto& i : fx)
                if (i->uid == uid)
                {
                    ins->uid = uid;
                    ins->on.store (i->on.load());
                    old = std::move (i);
                    i = std::move (ins);
                    break;
                }
        }
        return old != nullptr;      // the old one is destroyed here, off the lock
    }

    bool Rack::removeInsert (int uid)
    {
        std::unique_ptr<Insert> old;
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            for (auto it = fx.begin(); it != fx.end(); ++it)
                if ((*it)->uid == uid)
                {
                    old = std::move (*it);
                    fx.erase (it);
                    break;
                }
        }
        return old != nullptr;
    }

    void Rack::clearInserts()
    {
        std::vector<std::unique_ptr<Insert>> old;
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            old.swap (fx);
            fx.reserve ((size_t) kMaxInserts);
        }
    }

    Insert* Rack::findInsert (int uid)
    {
        for (auto& i : fx)
            if (i->uid == uid) return i.get();
        return nullptr;
    }

    void Rack::clearAll()
    {
        clearInserts();
    }

    //==========================================================================
    //  Loading
    //==========================================================================
    namespace
    {
        juce::AudioPluginFormatManager& formats()
        {
            struct Formats
            {
                Formats()   { juce::addDefaultFormatsToManager (manager); }
                juce::AudioPluginFormatManager manager;
            };
            static Formats f;
            return f.manager;
        }
    }

    juce::String loadTitle()
    {
       #if JUCE_MAC
        return JUCE_PLUGINHOST_VST ? "Load any VST3, VST or AU" : "Load any VST3 or AU";
       #else
        return JUCE_PLUGINHOST_VST ? "Load any VST3 or VST" : "Load any VST3";
       #endif
    }

    juce::String loadPatterns()
    {
       #if JUCE_MAC
        return "*.vst3;*.vst;*.component";
       #elif JUCE_WINDOWS
        return JUCE_PLUGINHOST_VST ? "*.vst3;*.dll" : "*.vst3";
       #else
        return JUCE_PLUGINHOST_VST ? "*.vst3;*.so" : "*.vst3";
       #endif
    }

    namespace
    {
        juce::File folderPreset()
        {
            return SettingsFolder::get().getChildFile ("Zodiak").getChildFile ("Plugin Folder.xml");
        }

        juce::File systemVst3Folder()
        {
           #if JUCE_WINDOWS
            return juce::File ("C:\\Program Files\\Common Files\\VST3");
           #elif JUCE_MAC
            return juce::File ("/Library/Audio/Plug-Ins/VST3");
           #else
            return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".vst3");
           #endif
        }
    }

    juce::File pluginFolder()
    {
        if (auto xml = juce::XmlDocument::parse (folderPreset()))
            if (xml->hasTagName ("ZODIAK_PLUGIN_FOLDER"))
            {
                const auto path = xml->getStringAttribute ("path");
                if (juce::File::isAbsolutePath (path) && juce::File (path).isDirectory()) return juce::File (path);
            }
        return systemVst3Folder();
    }

    void rememberPluginFolder (const juce::File& file)
    {
        const auto plugin = normalisePluginFile (file);
        const auto dir = plugin.getParentDirectory();
        if (! dir.isDirectory() || dir == pluginFolder()) return;
        juce::XmlElement xml ("ZODIAK_PLUGIN_FOLDER");
        xml.setAttribute ("path", dir.getFullPathName());
        folderPreset().getParentDirectory().createDirectory();
        xml.writeTo (folderPreset());
    }

    juce::File normalisePluginFile (const juce::File& chosen)
    {
        // <name>.vst3\Contents\<arch>\<name>.vst3: the bundle is the plugin
        for (auto f = chosen.getParentDirectory(); f.exists() && f != f.getParentDirectory(); f = f.getParentDirectory())
            if (f.isDirectory() && f.hasFileExtension ("vst3"))
                return f;
        return chosen;
    }

    //==========================================================================
    //  Sonify's own plugins
    //==========================================================================
    namespace
    {
        bool isZodiak (const Internals::Entry& e)
        {
            return e.id.endsWithIgnoreCase ("zodiak");
        }
    }

    std::vector<std::pair<juce::String, juce::String>> sonifyPlugins (bool instruments)
    {
        std::vector<std::pair<juce::String, juce::String>> list;
        for (const auto& e : Internals::entries())
        {
            if (isZodiak (e) || e.make == nullptr) continue;
            const bool isInstrument = e.role == Plugin::Role::instrument;
            if (isInstrument == instruments)
                list.emplace_back (e.id, e.name);
        }
        return list;
    }

    bool isSonifyPlugin (const juce::String& id)
    {
        const auto* e = Internals::find (id);
        return e != nullptr && ! isZodiak (*e) && e->make != nullptr;
    }

    namespace
    {
        //======================================================================
        //  What to load, picked in a window of its own: a section of large
        //  buttons for each kind (Zodiak's own effects, Sonify's plugins; two
        //  columns when one has many), then a plugin from file, then Cancel.
        //  Every text centred.
        //======================================================================
        class SourcePicker final : public juce::Component
        {
        public:
            static constexpr int kFromFile = 1000, kCancel = -1;
            static juce::Colour bg()   { return juce::Colour (0xFF1C1F23); }

            /** A section's buttons give firstResult, firstResult + 1 ... */
            struct Section { juce::String title; juce::StringArray names; int firstResult = 0; };

            std::function<void (int)> onPick;

            SourcePicker (const juce::String& headingText, const std::vector<Section>& list)
                : heading (headingText), sections (list)
            {
                for (auto& s : sections)
                    for (int i = 0; i < s.names.size(); ++i)
                        add (s.names[i], s.firstResult + i, false);
                add (loadTitle() + " from file...", kFromFile, true);
                add ("Cancel", kCancel, false);

                for (auto& s : sections) cols = juce::jmax (cols, s.names.size() > 6 ? 2 : 1);
                int h = kTop;
                for (auto& s : sections) h += kTitleH + rowsOf (s) * kRowH;
                setSize (cols == 2 ? 860 : 600, h + 28 + kRowH + 16 + kRowH + 28);
            }

            void paint (juce::Graphics& g) override
            {
                g.fillAll (bg());
                g.setColour (juce::Colour (0xFFE8EAED));
                g.setFont (juce::Font (juce::FontOptions (26.0f).withStyle ("Bold")));
                g.drawText (heading, getLocalBounds().removeFromTop (kTop).withTrimmedTop (10), juce::Justification::centred, true);

                g.setColour (juce::Colour (0xFF8C939B));
                g.setFont (juce::Font (juce::FontOptions (17.0f)));
                int y = kTop;
                for (auto& s : sections)
                {
                    g.drawText (s.title, juce::Rectangle<int> (0, y, getWidth(), kTitleH - 6), juce::Justification::centred, false);
                    y += kTitleH + rowsOf (s) * kRowH;
                }

                g.setColour (juce::Colour (0xFF33363C));
                g.drawHorizontalLine (y + 14, 40.0f, (float) getWidth() - 40.0f);
            }

            void resized() override
            {
                auto area = getLocalBounds().reduced (28, 0);
                const int colW = (area.getWidth() - (cols - 1) * 14) / cols;
                size_t b = 0;
                int y = kTop;
                for (auto& s : sections)
                {
                    y += kTitleH;
                    const int rows = rowsOf (s);
                    for (int i = 0; i < s.names.size(); ++i, ++b)
                    {
                        const int c = cols == 2 ? i / rows : 0, r = cols == 2 ? i % rows : i;
                        buttons[b]->setBounds (area.getX() + c * (colW + 14), y + r * kRowH, colW, kRowH - 10);
                    }
                    y += rows * kRowH;
                }
                y += 28;
                buttons[b++]->setBounds (area.getX(), y, area.getWidth(), kRowH - 6);
                y += kRowH + 16;
                buttons[b]->setBounds (area.withSizeKeepingCentre (220, kRowH - 10).withY (y));
            }

        private:
            static constexpr int kTop = 70, kTitleH = 36, kRowH = 62;

            int rowsOf (const Section& s) const noexcept   { return (s.names.size() + cols - 1) / cols; }

            struct Big final : public juce::Button
            {
                Big (const juce::String& t, bool accent) : juce::Button (t), strong (accent) {}
                const bool strong;

                void paintButton (juce::Graphics& g, bool over, bool down) override
                {
                    const auto b = getLocalBounds().toFloat().reduced (1.0f);
                    auto fill = strong ? juce::Colour (0xFF2F5FA8) : juce::Colour (0xFF363940);
                    if (over) fill = fill.brighter (0.15f);
                    if (down) fill = fill.darker (0.2f);
                    g.setColour (fill);
                    g.fillRoundedRectangle (b, 8.0f);
                    g.setColour (strong ? juce::Colour (0xFF8AB4F8) : juce::Colour (0xFF454B53));
                    g.drawRoundedRectangle (b.reduced (0.5f), 8.0f, over ? 2.0f : 1.2f);
                    g.setColour (juce::Colour (0xFFE8EAED));
                    g.setFont (juce::Font (juce::FontOptions (21.0f).withStyle (strong ? "Bold" : "Regular")));
                    g.drawFittedText (getButtonText(), getLocalBounds().reduced (12, 0), juce::Justification::centred, 1, 0.8f);
                }
            };

            void add (const juce::String& text, int result, bool accent)
            {
                auto b = std::make_unique<Big> (text, accent);
                b->setMouseCursor (juce::MouseCursor::PointingHandCursor);
                b->onClick = [this, result]
                {
                    auto pick = onPick;
                    if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (result);
                    // After the window has gone (a file chooser may open next)
                    if (pick != nullptr && result != kCancel)
                        juce::MessageManager::callAsync ([pick, result] { pick (result); });
                };
                addAndMakeVisible (*b);
                buttons.push_back (std::move (b));
            }

            juce::String heading;
            std::vector<Section> sections;
            std::vector<std::unique_ptr<Big>> buttons;
            int cols = 1;
        };

        void openFileChooser (std::function<void (const Source&)> picked)
        {
            static std::unique_ptr<juce::FileChooser> chooser;
            chooser = std::make_unique<juce::FileChooser> (loadTitle(), pluginFolder(), loadPatterns());
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [picked] (const juce::FileChooser& fc)
                {
                    const auto file = fc.getResult();
                    if (file == juce::File()) return;
                    rememberPluginFolder (file);
                    picked (Source (normalisePluginFile (file)));
                });
        }

        // The window, over the one asking
        void showPicker (const juce::String& title, std::unique_ptr<SourcePicker> picker, juce::Component* near)
        {
            juce::DialogWindow::LaunchOptions o;
            o.dialogTitle = title;
            o.dialogBackgroundColour = SourcePicker::bg();
            o.content.setOwned (picker.release());
            o.componentToCentreAround = near != nullptr ? near->getTopLevelComponent() : nullptr;
            o.escapeKeyTriggersCloseButton = true;
            o.useNativeTitleBar = true;
            o.resizable = false;
            if (auto* w = o.launchAsync())
                w->setAlwaysOnTop (true);
        }

        constexpr int kSonifyFirst = 0, kBuiltInFirst = 500;
    }

    void pickSource (bool wantInstrument, juce::Component* near, std::function<void (const Source&)> picked)
    {
        const auto own = sonifyPlugins (wantInstrument);
        if (own.empty()) { openFileChooser (picked); return; }

        SourcePicker::Section s { "Sonify's own", {}, kSonifyFirst };
        for (auto& p : own) s.names.add (p.second);
        auto picker = std::make_unique<SourcePicker> (wantInstrument ? "Choose the VSTi for this slot" : "Choose the effect for this slot",
                                                      std::vector<SourcePicker::Section> { s });
        picker->onPick = [own, picked] (int result)
        {
            if (result == SourcePicker::kFromFile)               openFileChooser (picked);
            else if (result >= 0 && result < (int) own.size())  picked (Source::sonify (own[(size_t) result].first));
        };
        showPicker (wantInstrument ? "Load a VSTi" : "Load a VST FX", std::move (picker), near);
    }

    void pickInsert (juce::Component* near, const std::vector<std::pair<int, juce::String>>& builtIns,
                     std::function<void (int)> builtIn, std::function<void (const Source&)> picked)
    {
        const auto own = sonifyPlugins (false);
        std::vector<SourcePicker::Section> sections;
        if (! builtIns.empty())
        {
            SourcePicker::Section z { "Zodiak's own", {}, kBuiltInFirst };
            for (auto& b : builtIns) z.names.add (b.second);
            sections.push_back (z);
        }
        if (! own.empty())
        {
            SourcePicker::Section s { "Sonify's own", {}, kSonifyFirst };
            for (auto& p : own) s.names.add (p.second);
            sections.push_back (s);
        }

        auto picker = std::make_unique<SourcePicker> ("Choose the effect to add", sections);
        picker->onPick = [own, builtIns, builtIn, picked] (int result)
        {
            if (result == SourcePicker::kFromFile)                                       openFileChooser (picked);
            else if (result >= kBuiltInFirst && result < kBuiltInFirst + (int) builtIns.size())
                builtIn (builtIns[(size_t) (result - kBuiltInFirst)].first);
            else if (result >= kSonifyFirst && result < (int) own.size())               picked (Source::sonify (own[(size_t) result].first));
        };
        showPicker ("Add to the master's VST FX", std::move (picker), near);
    }

    namespace
    {
        void loadSonifyPlugin (const juce::String& id, double sampleRate, int maxBlock,
                               std::function<void (std::unique_ptr<Hosted>, const juce::String&)> done)
        {
            const auto* e = Internals::find (id);
            if (e == nullptr || isZodiak (*e) || e->make == nullptr)
            {
                done (nullptr, "This Sonify has no plugin " + id.fromLastOccurrenceOf (".", false, false) + ".");
                return;
            }

            auto processor = e->make();
            if (processor == nullptr)
            {
                done (nullptr, e->name + " did not open.");
                return;
            }

            processor->enableAllBuses();
            auto h = std::make_unique<Hosted>();
            h->instance = std::move (processor);
            h->sonifyId = e->id;
            h->name = e->name;
            h->prepare (sampleRate, maxBlock);
            done (std::move (h), {});
        }
    }

    void loadPlugin (const Source& source, double sampleRate, int maxBlock, bool wantInstrument,
                     std::function<void (std::unique_ptr<Hosted>, const juce::String&)> done)
    {
        if (source.isSonify())
        {
            loadSonifyPlugin (source.sonifyId, sampleRate, maxBlock, std::move (done));
            return;
        }

        const auto file = normalisePluginFile (source.file);
        auto& fm = formats();

        juce::OwnedArray<juce::PluginDescription> found;
        for (auto* format : fm.getFormats())
            if (format->fileMightContainThisPluginType (file.getFullPathName()))
                format->findAllTypesForFile (found, file.getFullPathName());

        if (found.isEmpty())
        {
            done (nullptr, file.getFileName() + " is not a plugin Zodiak can load.");
            return;
        }

        // The first of the kind asked for (a shell holding several: the first one)
        juce::PluginDescription desc = *found.getFirst();
        for (auto* d : found)
            if (d->isInstrument == wantInstrument) { desc = *d; break; }

        fm.createPluginInstanceAsync (desc, sampleRate, maxBlock,
            [file, desc, sampleRate, maxBlock, done] (std::unique_ptr<juce::AudioPluginInstance> instance, const juce::String& error)
            {
                if (instance == nullptr)
                {
                    done (nullptr, error.isNotEmpty() ? error : desc.name + " did not open.");
                    return;
                }

                instance->enableAllBuses();
                auto h = std::make_unique<Hosted>();
                h->instance = std::move (instance);
                h->file = file;
                h->name = desc.name;
                h->prepare (sampleRate, maxBlock);
                done (std::move (h), {});
            });
    }

    juce::String saveState (const Hosted& h)
    {
        if (h.instance == nullptr) return {};
        juce::MemoryBlock mb;
        h.instance->getStateInformation (mb);
        return mb.toBase64Encoding();
    }

    void restoreState (Hosted& h, const juce::String& base64)
    {
        if (h.instance == nullptr || base64.isEmpty()) return;
        juce::MemoryBlock mb;
        if (mb.fromBase64Encoding (base64) && mb.getSize() > 0)
            h.instance->setStateInformation (mb.getData(), (int) mb.getSize());
    }
}
