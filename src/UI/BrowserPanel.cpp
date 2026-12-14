#include "BrowserPanel.h"

namespace pushdj
{
    BrowserPanel::BrowserPanel (Studio& s) : studio (s)
    {
        dirThread.startThread (juce::Thread::Priority::low);
        tree.setDragAndDropDescription ("file");
        tree.addListener (this);
        tree.setColour (juce::TreeView::backgroundColourId, Theme::bgDarker);
        tree.setColour (juce::FileTreeComponent::textColourId, Theme::text);
        tree.setItemHeight (20);
        addAndMakeVisible (tree);

        addAndMakeVisible (rootBox);
        rootBox.onChange = [this]
        {
            const int i = rootBox.getSelectedItemIndex();
            if (juce::isPositiveAndBelow (i, rootFiles.size())) contents.setDirectory (rootFiles[i], true, true);
            else if (i == rootFiles.size())
            {
                auto chooser = std::make_shared<juce::FileChooser> (L ("Ajouter un dossier", "Add a folder"), juce::File::getSpecialLocation (juce::File::userHomeDirectory));
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this, chooser] (const juce::FileChooser& fc)
                {
                    auto f = fc.getResult();
                    if (f.isDirectory())
                    {
                        auto extra = juce::StringArray::fromLines (studio.settings->getValue ("browserRoots"));
                        extra.addIfNotAlreadyThere (f.getFullPathName());
                        extra.removeEmptyStrings();
                        studio.settings->setValue ("browserRoots", extra.joinIntoString ("\n"));
                    }
                    rebuildRoots();
                    if (f.isDirectory()) rootBox.setSelectedItemIndex (rootFiles.indexOf (f));
                });
            }
        };
        rebuildRoots();

        for (auto* b : { &filesTab, &pluginsTab, &kitTab })
        {
            addAndMakeVisible (b);
            b->setClickingTogglesState (false);
            b->setColour (juce::TextButton::buttonOnColourId, Theme::accent.darker (0.3f));
        }
        filesTab.onClick = [this] { setTab (0); };
        pluginsTab.onClick = [this] { setTab (1); };
        kitTab.onClick = [this] { setTab (2); };
        addChildComponent (plugins);
        addChildComponent (kit);
        addChildComponent (scanBtn);
        scanBtn.onClick = [this] { if (onScanPlugins) onScanPlugins(); };
        for (auto* l : { &plugins, &kit })
        {
            l->setRowHeight (22);
            l->setColour (juce::ListBox::backgroundColourId, Theme::bgDarker);
        }

        for (auto& id : builtinDrumIds())
            kit.rows.push_back ({ false, { LoadableItem::Sample, id.fromFirstOccurrenceOf (":", false, false).toUpperCase(), id, {}, {} } });
        kit.rows.insert (kit.rows.begin(), { true, { LoadableItem::Sample, L ("BATTERIE INTEGREE", "BUILT-IN DRUMS"), {}, {}, {} } });
        kit.updateContent();

        studio.knownPlugins.addChangeListener (this);
        refreshPlugins();
        setTab (0);
    }

    BrowserPanel::~BrowserPanel()
    {
        studio.knownPlugins.removeChangeListener (this);
        tree.removeListener (this);
        dirThread.stopThread (2000);
    }

    void BrowserPanel::rebuildRoots()
    {
        rootFiles.clear();
        rootFiles.add (studio.lastSampleDir);
        rootFiles.addIfNotAlreadyThere (juce::File::getSpecialLocation (juce::File::userMusicDirectory));
        rootFiles.addIfNotAlreadyThere (studio.projectsDir());
        rootFiles.addIfNotAlreadyThere (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"));
        rootFiles.addIfNotAlreadyThere (juce::File::getSpecialLocation (juce::File::userDesktopDirectory));
        rootFiles.addIfNotAlreadyThere (juce::File::getSpecialLocation (juce::File::userDocumentsDirectory));
        for (auto& p : juce::StringArray::fromLines (studio.settings->getValue ("browserRoots")))
            if (p.isNotEmpty() && juce::File (p).isDirectory()) rootFiles.addIfNotAlreadyThere (juce::File (p));
        rootFiles.removeIf ([] (const juce::File& f) { return ! f.isDirectory(); });

        rootBox.clear (juce::dontSendNotification);
        for (int i = 0; i < rootFiles.size(); ++i)
            rootBox.addItem ((i == 0 ? L ("Recent : ", "Recent: ") : juce::String()) + rootFiles[i].getFileName(), i + 1);
        rootBox.addItem (L ("+ Ajouter un dossier...", "+ Add a folder..."), rootFiles.size() + 1);
        if (! rootFiles.isEmpty())
        {
            rootBox.setSelectedItemIndex (0, juce::dontSendNotification);
            contents.setDirectory (rootFiles[0], true, true);
        }
    }

    void BrowserPanel::refreshPlugins()
    {
        plugins.rows.clear();
        plugins.rows.push_back ({ true, { LoadableItem::BuiltinInstrument, "INSTRUMENTS", {}, {}, {} } });
        for (auto& it : studio.instrumentItems()) plugins.rows.push_back ({ false, it });
        plugins.rows.push_back ({ true, { LoadableItem::BuiltinEffect, L ("EFFETS", "EFFECTS"), {}, {}, {} } });
        for (auto& it : studio.effectItems()) plugins.rows.push_back ({ false, it });
        plugins.updateContent();
        plugins.repaint();
    }

    void BrowserPanel::setTab (int t)
    {
        tab = t;
        filesTab.setToggleState (t == 0, juce::dontSendNotification);
        pluginsTab.setToggleState (t == 1, juce::dontSendNotification);
        kitTab.setToggleState (t == 2, juce::dontSendNotification);
        tree.setVisible (t == 0); rootBox.setVisible (t == 0);
        plugins.setVisible (t == 1); scanBtn.setVisible (t == 1);
        kit.setVisible (t == 2);
        resized();
    }

    void BrowserPanel::resized()
    {
        auto r = getLocalBounds().reduced (3);
        auto tabs = r.removeFromTop (26);
        const int w = tabs.getWidth() / 3;
        filesTab.setBounds (tabs.removeFromLeft (w).reduced (1));
        pluginsTab.setBounds (tabs.removeFromLeft (w).reduced (1));
        kitTab.setBounds (tabs.reduced (1));
        r.removeFromTop (3);
        if (tab == 0) { rootBox.setBounds (r.removeFromTop (24)); r.removeFromTop (3); tree.setBounds (r); }
        if (tab == 1) { scanBtn.setBounds (r.removeFromBottom (26)); r.removeFromBottom (3); plugins.setBounds (r); }
        if (tab == 2) kit.setBounds (r);
    }

    void BrowserPanel::paint (juce::Graphics& g) { g.fillAll (Theme::bgDarker); }

    void BrowserPanel::fileClicked (const juce::File& f, const juce::MouseEvent& e)
    {
        if (Library::isAudioFile (f) && ! e.mods.isPopupMenu()) studio.previewFile (f);
        if (e.mods.isPopupMenu() && Library::isAudioFile (f))
        {
            juce::PopupMenu m;
            m.addItem (1, L ("Nouveau canal sampler", "New sampler channel"));
            m.addItem (2, L ("Remplacer le son du canal selectionne", "Replace sound of selected channel"));
            m.addItem (3, L ("Charger sur le deck A", "Load to deck A"));
            m.addItem (4, L ("Charger sur le deck B", "Load to deck B"));
            m.addItem (5, L ("Afficher dans le Finder", "Show in Finder"));
            m.showMenuAsync ({}, [this, f] (int r)
            {
                if (r == 1) studio.addSamplerChannel (studio.loadSample (f));
                if (r == 2 && studio.project.selected() != nullptr) studio.setChannelSample (studio.project.selectedChannel, studio.loadSample (f));
                if (r == 3) studio.loadDeck (0, f);
                if (r == 4) studio.loadDeck (1, f);
                if (r == 5) f.revealToUser();
            });
        }
    }

    void BrowserPanel::fileDoubleClicked (const juce::File& f)
    {
        if (f.hasFileExtension ("pushdj;tdaw")) { studio.loadProject (f); return; }
        if (f.hasFileExtension ("mid;midi"))
        {
            const int ch = std::max (0, studio.project.selectedChannel);
            studio.importMidi (f, ch);
            return;
        }
        if (Library::isAudioFile (f))
        {
            studio.lastSampleDir = f.getParentDirectory();
            studio.addSamplerChannel (studio.loadSample (f));
        }
    }

    void BrowserPanel::activate (const LoadableItem& it)
    {
        switch (it.kind)
        {
            case LoadableItem::BuiltinInstrument:
                if (it.id == "pushdj.synth") studio.addSynthChannel();
                else studio.addSamplerChannel (nullptr, "Sampler");
                break;
            case LoadableItem::PluginInstrument: studio.addPluginChannel (it.desc); break;
            case LoadableItem::BuiltinEffect:
            case LoadableItem::PluginEffect:
            {
                auto* c = studio.project.selected();
                int ins = c != nullptr ? c->insert : 0;
                if (ins == 0 && c != nullptr)
                {
                    // le canal va sur le master : lui donner son propre insert
                    ins = studio.project.firstFreeInsert();
                    if (ins > 0) { c->insert = ins; studio.project.inserts[(size_t) ins]->name = c->name; }
                    else ins = 0;
                }
                const int slot = studio.firstFreeFxSlot (ins);
                if (slot >= 0) studio.setInsertFx (ins, slot, it);
                else studio.status (L ("Plus de slot libre sur l'insert ", "No free slot left on insert ") + juce::String (ins));
                break;
            }
            case LoadableItem::Sample: studio.addSamplerChannel (studio.resolveSample (it.id)); break;
            default: break;
        }
    }

    void BrowserPanel::ItemList::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
        auto& r = rows[(size_t) row];
        if (r.header)
        {
            g.fillAll (Theme::panel);
            g.setColour (Theme::accent); g.setFont (Theme::font (11.0f, true));
            g.drawText (r.item.name, 6, 0, w - 8, h, juce::Justification::centredLeft);
            return;
        }
        if (selected) g.fillAll (Theme::accent.withAlpha (0.3f));
        const bool plugin = r.item.kind == LoadableItem::PluginInstrument || r.item.kind == LoadableItem::PluginEffect;
        g.setColour (plugin ? Theme::blue : Theme::green);
        g.fillRect (6, h / 2 - 3, 6, 6);
        g.setColour (Theme::text); g.setFont (Theme::font (12.5f));
        juce::String label = r.item.name;
        if (plugin) label << "  (" << r.item.desc.pluginFormatName << ")";
        g.drawText (label, 18, 0, w - 20, h, juce::Justification::centredLeft, true);
    }

    void BrowserPanel::ItemList::listBoxItemClicked (int row, const juce::MouseEvent&)
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size()) || rows[(size_t) row].header) return;
        auto& it = rows[(size_t) row].item;
        if (it.kind == LoadableItem::Sample) owner.studio.engine.previewSample (owner.studio.resolveSample (it.id));
    }

    void BrowserPanel::ItemList::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
    {
        if (juce::isPositiveAndBelow (row, (int) rows.size()) && ! rows[(size_t) row].header)
            owner.activate (rows[(size_t) row].item);
    }

    juce::var BrowserPanel::ItemList::getDragSourceDescription (const juce::SparseSet<int>& sel)
    {
        if (sel.isEmpty() || ! juce::isPositiveAndBelow (sel[0], (int) rows.size()) || rows[(size_t) sel[0]].header) return {};
        return encodeItem (rows[(size_t) sel[0]].item);
    }
}
