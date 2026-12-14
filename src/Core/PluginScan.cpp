#include "PluginScan.h"

namespace pushdj
{
    static constexpr const char* scanFlag = "--pushdj-scan-plugin";

    bool isPluginScanChild()
    {
        return juce::JUCEApplicationBase::getCommandLineParameterArray().contains (scanFlag);
    }

    bool OutOfProcessPluginScanner::findPluginTypesFor (juce::AudioPluginFormat& format,
                                                        juce::OwnedArray<juce::PluginDescription>& result,
                                                        const juce::String& fileOrIdentifier)
    {
        const auto out = juce::File::createTempFile ("pushdjscan.xml");
        out.deleteFile();

        juce::StringArray args;
        args.add (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName());
        args.add (scanFlag);
        args.add (format.getName());
        args.add (out.getFullPathName());
        args.add (fileOrIdentifier);

        juce::ChildProcess child;
        if (! child.start (args, 0))   // sortie du plugin ignorée (sinon le tuyau se remplit et bloque)
        {
            format.findAllTypesForFile (result, fileOrIdentifier);   // impossible de lancer la copie : scan classique
            return true;
        }

        // certains plugins (licence, première ouverture) sont lents : 2 minutes max
        const auto start = juce::Time::getMillisecondCounter();
        bool timedOut = false;
        while (child.isRunning())
        {
            if (shouldExit()) { child.kill(); out.deleteFile(); return true; }   // scan annulé : pas de liste noire
            if (juce::Time::getMillisecondCounter() - start > 120000) { child.kill(); timedOut = true; break; }
            juce::Thread::sleep (30);
        }

        // le résultat est écrit avant de quitter : un plugin qui plante en se fermant reste utilisable
        bool ok = false;
        if (auto xml = juce::XmlDocument::parse (out))
        {
            ok = xml->getBoolAttribute ("ok");
            for (auto* e : xml->getChildIterator())
            {
                auto d = std::make_unique<juce::PluginDescription>();
                if (d->loadFromXml (*e)) result.add (d.release());
            }
        }
        out.deleteFile();

        if (! ok)
            DBG ("Scan plugin " << (timedOut ? "trop long" : "plante") << " : " << fileOrIdentifier);
        return ok;   // false -> JUCE met le fichier sur liste noire
    }

    int runPluginScanChild()
    {
        const auto a = juce::JUCEApplicationBase::getCommandLineParameterArray();
        const int i = a.indexOf (scanFlag);
        if (i < 0) return -1;
        if (i + 3 >= a.size()) return 2;

        juce::Process::setDockIconVisible (false);
        const auto formatName = a[i + 1];
        const juce::File out (a[i + 2]);
        const auto fileOrId = a[i + 3];

        juce::AudioPluginFormatManager formats;
        formats.addDefaultFormats();

        juce::XmlElement xml ("SCAN");
        xml.setAttribute ("ok", false);
        for (auto* f : formats.getFormats())
        {
            if (f->getName() != formatName) continue;
            juce::OwnedArray<juce::PluginDescription> found;
            f->findAllTypesForFile (found, fileOrId);
            for (auto* d : found) xml.addChildElement (d->createXml().release());
            xml.setAttribute ("ok", true);
        }
        xml.writeTo (out);
        return 0;
    }
}
