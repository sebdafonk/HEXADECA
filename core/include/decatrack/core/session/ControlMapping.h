#pragma once

#include "../model/Params.h"
#include "../model/Part.h"
#include "../model/SampleSetup.h"

#include <optional>
#include <string>

namespace decatrack::session
{
    // Encodeurs de l'UI (module 1.5) : position 0..1 <-> valeur d'un paramètre.
    // Thread message seulement (std::pow, std::string).

    // Pages de paramètres (touches SRC, AMP, LFO, FX1, FX2) et encodeurs A..F de chaque page.
    inline constexpr int kNumParamPages = 5;
    inline constexpr int kParamsPerPage = 6;
    inline constexpr int kSrcPage = 0;
    inline constexpr int kAmpPage = 1;
    inline constexpr int kLfoPage = 2;
    inline constexpr int kFx1Page = 3; // puis FX2

    // Pages hors des touches de page, après elles, ouvertes par FUNC + touche (voir funcPage) :
    // SETUP du sample (FUNC + SRC, module 2.3), FILTER et EQ de la piste (FUNC + AMP, module 2.4),
    // LFO1, LFO2, LFO3 et DESIGN (FUNC + LFO, module 2.5), TYPE1 et TYPE2 (type d'effet des slots,
    // FUNC + FX1 / FX2, module 2.6).
    inline constexpr int kSrcSetupPage = kNumParamPages;
    inline constexpr int kAmpFilterPage = kNumParamPages + 1;
    inline constexpr int kAmpEqPage = kNumParamPages + 2;
    inline constexpr int kLfo1Page = kNumParamPages + 3; // puis LFO2, LFO3
    inline constexpr int kLfoDesignPage = kNumParamPages + 6;
    inline constexpr int kFx1TypePage = kNumParamPages + 7; // puis TYPE2
    // Pages montrées à la place de SRC et de SETUP sur une machine sans sample (module 2.10, voir
    // machinePage) : THRU, NBR, LOOP et le SETUP sans les réglages de sample.
    inline constexpr int kSrcThruPage = kNumParamPages + 9;
    inline constexpr int kSrcNeighborPage = kNumParamPages + 10;
    inline constexpr int kSrcPickupPage = kNumParamPages + 11;
    inline constexpr int kLiveSetupPage = kNumParamPages + 12;
    // Réglages des recorders (module 2.9), montrés avec le mode des trigs d'enregistrement.
    inline constexpr int kRecPage = kNumParamPages + 13;
    inline constexpr int kRec2Page = kNumParamPages + 14; // REC2 : fondus, écoute, calage de lecture
    inline constexpr int kTrigPage = kNumParamPages + 15; // RTRG, RTIM : à droite de l'onglet AMP
    // Machine MIDI (voir machinePage) : NOTE a la place de SRC, ARP a la place de AMP, CTRL1 et CTRL2 a la
    // place de FX1 et FX2 ; leurs pages SETUP (FUNC + touche) : NOTE SETUP (canal, bank, programme),
    // ARP SETUP (longueur, gamme, tonique ; les pas se reglent a l'ecran), CTRL1 / CTRL2 SETUP (numeros de CC).
    inline constexpr int kMidiNotePage = kNumParamPages + 16;
    inline constexpr int kMidiSetupPage = kNumParamPages + 17;
    inline constexpr int kMidiArpPage = kNumParamPages + 18;
    inline constexpr int kMidiArpSetupPage = kNumParamPages + 19;
    inline constexpr int kMidiCtrl1Page = kNumParamPages + 20; // puis CTRL2
    inline constexpr int kMidiCtrl1SetupPage = kNumParamPages + 22; // puis CTRL2 SETUP
    inline constexpr int kNumAllPages = kNumParamPages + 24;

    // Page de la machine MIDI (NOTE, ARP, CTRL et leurs SETUP).
    bool isMidiPage (int page) noexcept;

    // Valeur lisible selon la machine : les destinations de LFO d'une piste MIDI sont PB, AT, CC1..CC10, VEL.
    std::string formatParamFor (model::MachineType machine, model::ParamId id, float value);

    // Page dont les encodeurs agissent, pour une page choisie et la machine de la piste.
    int machinePage (int page, model::MachineType machine) noexcept;

    // Touche de page d'une page (SETUP -> SRC, FILTER et EQ -> AMP, LFO1..3 et DESIGN -> LFO, TYPE1 ->
    // FX1, TYPE2 -> FX2) ; -1 si la page n'existe pas.
    int pageKey (int page) noexcept;

    // Titre de l'onglet d'une page hors touches ("SETUP", "FILTER", "EQ", "LFO1".."LFO3", "DESIGN",
    // "TYPE1", "TYPE2") ;
    // nullptr pour une page de touche (son onglet garde le nom de la touche).
    const char* pageTitle (int page) noexcept;

    // Faux pour les pages de réglage (SETUP, LFO1..3, DESIGN, TYPE1/2) : leurs encodeurs règlent
    // toujours la piste de la part, jamais un p-lock ni un lock de scène.
    bool pageLockable (int page) noexcept;

    // FUNC + touche de page key, depuis la page courante : SRC <-> SETUP ; AMP -> FILTER -> EQ -> AMP
    // (depuis une autre page : FILTER) ; LFO -> LFO1 -> LFO2 -> LFO3 -> DESIGN -> LFO (depuis une
    // autre page : LFO1) ; FX1 <-> TYPE1, FX2 <-> TYPE2. -1 : la touche n'a pas de page FUNC.
    int funcPage (int currentPage, int key) noexcept;

    // Paramètre de la part réglé par l'encodeur knob (0..kParamsPerPage-1) de la page. Rien pour les
    // encodeurs sans paramètre (DESIGN : la forme se dessine à l'écran).
    //   SRC   : Pitch, Start, Length, Loop, Gate, Slice
    //   AMP   : Attack, Decay, Sustain, Release, Volume, Pan
    //   SETUP : Stretch, Rate, (slices du sample), (BPM du sample), -, -
    //   FILTER: FilterType, FilterFreq, FilterReso, FilterEnvDepth, FilterAttack, FilterDecay
    //   EQ    : EqLowFreq, EqLowGain, EqMidFreq, EqMidGain, EqHighFreq, EqHighGain
    //   LFO   : vitesses des LFO 1, 2, 3, profondeurs des LFO 1, 2, 3
    //   LFOn  : destination, forme, multiplicateur, déclenchement, phase du LFO n, -
    //   FXn   : réglages A..F du slot n (sens selon le type : voir fx/FxKnobs.h et FxMapping.h)
    //   TYPEn : type d'effet du slot n, -, -, -, -, -
    //   NOTE  : MidiNote, MidiVel, MidiLen, MidiNote2, MidiNote3, MidiNote4
    //   ARP   : ArpTranspose, ArpLegato, ArpMode, ArpSpeed, ArpRange, ArpNoteLen
    //   CTRL1 : MidiPitchBend, MidiAftertouch, MidiCc1..4 ; CTRL2 : MidiCc5..10
    //   THRU  : InSource, -, -, -, -, -          (NBR : aucun réglage)
    //   LOOP  : LoopDirection, LoopLength, LoopFeedback, LoopOp, LoopMonitor, Pitch
    //   REC1  : RecSource, RecLength, RecTrig, RecSource2, RecLoop, RecQuant
    //   REC2  : RecFadeIn, RecFadeOut, LoopMonitorLevel, LoopPlayQuant, -, -
    // L'encodeur E des pages SETUP choisit la machine (SetupKnob::Machine) ; F de la page SETUP de
    // SRC règle TRES (SetupKnob::Transients).
    std::optional<model::ParamId> pageParam (int page, int knob) noexcept;

    // Encodeurs de la page SETUP qui règlent le sample du slot (model::SampleSetup), pas la part :
    // ni p-lock ni valeur par pas.
    enum class SetupKnob
    {
        None,
        Slices, // 0 (off), 2..kMaxSlices
        Bpm,    // 0 (inconnu), kMinSampleBpm..kMaxSampleBpm
        Machine, // machine de la piste (part) : FLEX, THRU, NBR, PICK, MIDI
        Transients, // TRES : seuil des slices sur transitoires (0 = off), voir TransientSlices.h
    };

    // Encodeur MACH : FLEX, THRU, NEIGHBOR, PICKUP. Static n'est pas proposé (l'interface ne charge
    // que des Flex) : une piste Static venue d'un fichier se montre à la position FLEX.
    float machineToKnob (model::MachineType machine) noexcept;
    model::MachineType knobToMachine (float position) noexcept;
    const char* machineName (model::MachineType machine) noexcept; // "FLEX", "STAT", "THRU", "NBR", "PICK"

    SetupKnob pageSetupKnob (int page, int knob) noexcept;

    // Nom court affiché sur l'écran (4 lettres au plus, ASCII) : "PTCH", "ATK", "SLCS"... ; "-" sans
    // paramètre.
    const char* pageParamName (int page, int knob) noexcept;
    // Nom complet ("DECAY", "FILTER ATTACK"...) pour l'écran de la façade ; "-" sans paramètre.
    const char* pageParamLongName (int page, int knob) noexcept;

    // Encodeur d'un réglage de sample : position <-> valeur (Slices : 0..1 -> 0, 2..64 ; Bpm : 0 ->
    // inconnu, puis kMinSampleBpm..kMaxSampleBpm au dixième).
    float setupToKnob (SetupKnob knob, const model::SampleSetup& setup) noexcept;
    model::SampleSetup knobToSetup (SetupKnob knob, float position, model::SampleSetup setup) noexcept;
    std::string formatSetup (SetupKnob knob, const model::SampleSetup& setup); // OFF, 16, 126.0, --

    // Position de l'encodeur pour une valeur, et inversement (valeur bornée par clampParam).
    // Courbes : Pitch, Start, Length, Sustain, Volume, Pan linéaires ; Attack, Decay, Release au cube
    // (finesse sur les temps courts) ; Gate exponentielle (une octave de durée par part égale) ;
    // Pitch arrondi au demi-ton, Loop (0..2) et Stretch (0..3) à l'entier, Slice à l'entier ; Rate exponentielle
    // (x1 au milieu), au centième. Module 2.4 : FilterType à l'entier ; fréquences du filtre et de
    // l'EQ exponentielles, au Hz ; Attack et Decay du filtre au cube ; profondeur d'enveloppe
    // linéaire au centième d'octave et gains d'EQ linéaires au dixième de dB (0 au milieu).
    // Module 2.5 : paramètres de LFO linéaires ; vitesse, multiplicateur, destination, forme et
    // déclenchement à l'entier, profondeur au millième, phase au 1/360, points du designer au centième.
    // Module 2.6 : type d'effet à l'entier ; réglages A..F linéaires, au millième.
    float paramToKnob (model::ParamId id, float value) noexcept;
    float knobToParam (model::ParamId id, float knob) noexcept;

    // Valeur lisible : "+7", "0.50", "120ms", "1.5s", "2 pas" (Gate), "LP", "1.2k", "+3.0dB",
    // "FREQ", "SINE", "BPM x8", "+12.5%", "90deg"... (ASCII).
    std::string formatParam (model::ParamId id, float value);

    // Niveau de tranche ou de master : courbe carrée, 0 = silence (kMixLevelMinDb), 1 = kMixLevelMaxDb,
    // 0 dB vers 0.72.
    float levelDbToKnob (float db) noexcept;
    float knobToLevelDb (float knob) noexcept;
    std::string formatLevelDb (float db); // "-6.0 dB", "-inf dB"
}
