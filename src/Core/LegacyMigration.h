#pragma once
#include "Common.h"

namespace pushdj
{
    // Le logiciel s'appelait TornaDAW. Au premier lancement de PushDJ, ses données sont déplacées vers les
    // nouveaux noms (rien n'est copié ni effacé, et rien n'est fait si la nouvelle destination existe déjà) :
    //  ~/Library/TornaDAW                                  -> ~/Library/PushDJ (collection, cues, kits LIVE, modèles)
    //  ~/Library/Application Support/TornaDAW/*.settings   -> ~/Library/Application Support/PushDJ/PushDJ.settings
    //  ~/Library/Logs/TornaDAW                             -> ~/Library/Logs/PushDJ
    //  ~/Music/TornaDAW Projects | Recordings | Streams    -> ~/Music/PushDJ ...
    // Les chemins vers les anciens dossiers de Musique sont réécrits dans la collection et les réglages.
    void migrateFromTornaDAW();
}
