#pragma once
#include "../Core/Common.h"
#include <map>

namespace pushdj
{
    //==============================================================================
    // Correspondance éditable des commandes du Push 2 en mode DJ (éditeur visuel : onglet Push 2).
    //  - boutons : CC physique -> action ("" = sa fonction d'origine)
    //  - encodeurs : (page, encodeur) physiques -> réglage (page, encodeur) d'origine
    //  - pads : rangée physique (0 = haut) -> fonction d'une rangée d'origine
    // Enregistrée dans les réglages (clé "push2DJMap").
    class Push2Map
    {
    public:
        // ---- description des commandes du Push 2 (vu du dessus) ----
        struct ButtonInfo { int cc; const char* name; const char* djDefault; bool locked; };
        static const std::vector<ButtonInfo>& buttons();
        static const ButtonInfo* buttonInfo (int cc);
        static constexpr int numPages = 13;
        static const char* pageName (int page);
        static const char* rowDefault (int row);       // fonction d'origine de la rangée de pads (0 = haut)
        static const char* fixedEncoder (int index);   // 8 master, 9 tempo, 10 swing

        // ---- actions qu'on peut donner à un bouton ----
        struct Action { juce::String id, name, group; };
        static std::vector<Action> actions();          // "" défaut, "none", "cc:N", "page:P", "loop:K", "shot:K", "follow:D", "play:D"...
        static juce::String actionName (const juce::String& id);

        // ---- boutons ----
        juce::String buttonAction (int cc) const;       // "" = défaut
        void setButtonAction (int cc, const juce::String& id);

        // ---- encodeurs : renvoie la (page, index) du réglage joué par cet encodeur sur cette page ----
        void encoderTarget (int page, int index, int& outPage, int& outIndex) const;
        void setEncoderTarget (int page, int index, int targetPage, int targetIndex);
        bool encoderRemapped (int page, int index) const;

        // ---- pads (lu depuis le thread MIDI) ----
        int rowFunction (int physicalRow) const { return rows[(size_t) juce::jlimit (0, 7, physicalRow)].load(); }
        void setRowFunction (int physicalRow, int logicalRow) { rows[(size_t) juce::jlimit (0, 7, physicalRow)] = juce::jlimit (0, 7, logicalRow); ++version; }
        int logicalPad (int physicalPad) const;         // pad (0..63, 0 = bas gauche) vu par la logique DJ

        bool isDefault() const;
        void resetAll();
        std::unique_ptr<juce::XmlElement> toXml() const;
        void fromXml (const juce::XmlElement* x);
        std::atomic<int> version { 0 };                 // change à chaque modification (rafraîchissements)

    private:
        mutable juce::CriticalSection lock;
        std::map<int, juce::String> buttonMap;
        std::map<int, int> encoderMap;                  // page*8 + index -> page*8 + index
        std::array<std::atomic<int>, 8> rows { { 0, 1, 2, 3, 4, 5, 6, 7 } };
    };
}
