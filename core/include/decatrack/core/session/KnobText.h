#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace decatrack::session
{
    // Valeur tapée au clavier -> position 0..1 de l'encodeur. textAt donne le texte affiché à une
    // position (formatParam, formatFxKnob, formatSetup) : la saisie accepte donc ce que l'écran
    // montre, sans inverse propre à chaque réglage. D'abord le même texte (« LP », « 1/8D », « ON »),
    // sinon le nombre le plus proche, unités comprises : « 1.5s » et « 1500 » (ms), « 1.2k » et
    // « 1200 » (Hz), « L50 » et « -50 » (pan) ; virgule acceptée. Hors limites : la borne.
    // nullopt : texte sans rapport avec ce réglage. Thread message seulement.
    std::optional<float> knobFromText (const std::function<std::string (float)>& textAt, std::string_view typed);
}
