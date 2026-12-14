#pragma once
#include "StudioView.h"

namespace pushdj
{
    //==============================================================================
    // Fenêtre STREAM (vue DJ) : jouer un morceau qu'on n'a pas préparé.
    //  - "A la demande" : recherche YouTube / SoundCloud, téléchargement (yt-dlp), chargement dans un deck
    //  - "Capture live" : le son d'une application (Spotify, navigateur...) enregistré en direct dans un deck LIVE
    class StreamWindow : public juce::DocumentWindow
    {
    public:
        explicit StreamWindow (Studio& s);
        void closeButtonPressed() override { setVisible (false); }
        void showTab (int t);
    };
}
