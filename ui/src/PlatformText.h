#pragma once

#include <juce_core/juce_core.h>

// Textes qui changent d'un système à l'autre. JUCE relie commandModifier à Cmd sur Mac et à Ctrl ailleurs :
// les gestes sont les mêmes, seul le nom affiché change.
#if JUCE_MAC
 #define DECATRACK_COMMAND_KEY "Cmd"
#else
 #define DECATRACK_COMMAND_KEY "Ctrl"
#endif
