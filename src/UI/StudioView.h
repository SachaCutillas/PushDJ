#pragma once
#include "Theme.h"

namespace pushdj
{
    // Base des vues : rafraîchie à 30 Hz et à chaque changement du projet
    class StudioView : public juce::Component, protected juce::ChangeListener, protected juce::Timer
    {
    public:
        explicit StudioView (Studio& s) : studio (s), project (s.project)
        {
            studio.addChangeListener (this);
            startTimerHz (30);
        }
        ~StudioView() override { studio.removeChangeListener (this); }

    protected:
        Studio& studio;
        Project& project;
        virtual void projectChanged() { repaint(); }
        virtual void tick() { repaint(); }
        void changeListenerCallback (juce::ChangeBroadcaster*) override { projectChanged(); }
        void timerCallback() override { if (isShowing()) tick(); }
    };

    //==============================================================================
    // Glisser-déposer interne : "item:<kind>|<id>" ou "file:<chemin>"
    struct DragPayload
    {
        bool isFile = false, isItem = false;
        juce::File file;
        LoadableItem item;
    };

    inline juce::String encodeItem (const LoadableItem& it)
    {
        const juce::String id = it.kind == LoadableItem::PluginInstrument || it.kind == LoadableItem::PluginEffect
                                    ? it.desc.createIdentifierString() : it.id;
        return "item:" + juce::String ((int) it.kind) + "|" + id + "|" + it.name;
    }

    inline juce::String encodeFile (const juce::File& f) { return "file:" + f.getFullPathName(); }

    inline DragPayload decodeDrag (Studio& studio, const juce::var& desc, juce::Component* source)
    {
        DragPayload p;
        const auto s = desc.toString();
        if (s.startsWith ("file:")) { p.isFile = true; p.file = juce::File (s.substring (5)); return p; }
        if (s.startsWith ("item:"))
        {
            auto parts = juce::StringArray::fromTokens (s.substring (5), "|", "");
            if (parts.size() < 3) return p;
            p.item.kind = (LoadableItem::Kind) parts[0].getIntValue();
            p.item.name = parts[2];
            if (p.item.kind == LoadableItem::PluginInstrument || p.item.kind == LoadableItem::PluginEffect)
            {
                if (auto d = studio.knownPlugins.getTypeForIdentifierString (parts[1])) p.item.desc = *d;
                else return p;
            }
            else p.item.id = parts[1];
            p.isItem = true;
            return p;
        }
        if (auto* ft = dynamic_cast<juce::FileTreeComponent*> (source))
        {
            p.file = ft->getSelectedFile();
            p.isFile = p.file.exists();
        }
        return p;
    }

    inline juce::String formatTime (double s)
    {
        s = std::max (0.0, s);
        return juce::String ((int) s / 60) + ":" + juce::String ((int) s % 60).paddedLeft ('0', 2) + "." + juce::String ((int) (std::fmod (s, 1.0) * 10));
    }
}
