#pragma once

#include "../model/Project.h"
#include "../render/Keyboard.h"

namespace decatrack::session
{
    // Écrit une note enregistrée (render::RecordedNote) sur son pas, à appeler dans
    // ProjectSession::perform. Overdub : les autres pas et les autres locks du pas restent.
    //   - Note : trig Sample au micro-timing de la note (0 : quantifiée) ; Pitch (ou Slice, ou verrou de sample) et Volume (touche de jeu : volume de la part).
    //     Le Gate verrouillé d'une note précédente est enlevé. La piste quitte le MIDI IN, sinon
    //     elle ignorerait ce qui vient d'être enregistré.
    //   - Length : Gate = durée tenue (clavier KEYS : seulement si plus longue que celle de la part,
    //     comme un pad).
    // Renvoie true si le projet a changé.
    bool applyRecordedNote (model::Project& project, const render::RecordedNote& note);
}
