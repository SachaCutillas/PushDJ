#pragma once
#include "StudioView.h"

namespace pushdj
{
    class SettingsWindow : public juce::DocumentWindow
    {
    public:
        SettingsWindow (Studio& s, int initialTab);
        void closeButtonPressed() override;
        void showTab (int t);
        std::function<void()> onClose;

    private:
        Studio& studio;
        std::unique_ptr<juce::TabbedComponent> tabs;
    };
}
