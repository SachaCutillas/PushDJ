#include "Lang.h"
#include <atomic>

namespace pushdj
{
    static std::atomic<Language> gLanguage { Language::French };

    Language currentLanguage() { return gLanguage.load (std::memory_order_relaxed); }
    void setLanguage (Language l) { gLanguage.store (l, std::memory_order_relaxed); }
}
