juce_add_plugin(DecaTrack
    PRODUCT_NAME "HEXADECA"
    COMPANY_NAME "DAFONK"           # éditeur montré par les DAW ; hors de l'identifiant VST3
    BUNDLE_ID "com.hexadeca.hexadeca"
    ICON_BIG ${PROJECT_SOURCE_DIR}/docs/logo/hexadeca-icon-1024.png
    ICON_SMALL ${PROJECT_SOURCE_DIR}/docs/logo/hexadeca-icon-256.png
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE           # Exigé par certains hôtes ; CC (MIDI learn) et notes (MIDI IN, clavier).
    NEEDS_MIDI_OUTPUT TRUE          # Un port MIDI : T1..T10 sur les canaux 1..10.
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE   # Copie manuelle dans C:\Program Files\Common Files\VST3 (droits admin).
    # Codes gardés depuis « DecaTrack » : ils forment l'identifiant VST3, les projets des DAW en dépendent.
    PLUGIN_MANUFACTURER_CODE Dctk
    PLUGIN_CODE Dk10
    VST3_CATEGORIES Instrument Sampler
    FORMATS VST3 Standalone
    MICROPHONE_PERMISSION_ENABLED TRUE   # macOS : sans elle, les entrées du standalone restent muettes.
    MICROPHONE_PERMISSION_TEXT "HEXADECA needs access to your audio inputs to monitor and record them."
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(DecaTrack
    PRIVATE
        src/PluginProcessor.cpp
        src/PluginEngine.cpp
        src/PluginMidiIn.cpp
        src/MidiRemote.cpp
        src/UserSettings.cpp
        src/RecentImports.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/PluginEditor.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/FireDevice.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwareFire.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwareFireHelp.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/SlDevice.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwareSl.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwareSlHelp.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/PanelKeys.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/PanelKnob.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorInput.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorHold.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorKeys.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorKnobs.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorKnobText.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorTrigModes.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorTrigs.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorOneShots.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorFreeze.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorPaint.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorSamples.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorBrowser.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/PanelSkin.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/PanelSkinKeys.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorPresets.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorPresetSave.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorPresetPreview.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorPresetOps.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorPresetEdit.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/grid/InspectorBrowser.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorRex.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorLfo.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorBanks.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorBankLooks.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorProject.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorOcta.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorImport.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/ImportOverlay.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/SetExportJob.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorSetExport.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwareExport.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorSampleFolders.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorManual.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorScenes.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorMachines.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorMidiMachine.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorRecorders.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorPlay.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorScale.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorKeyboard.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorNoteRecord.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorRecShortcuts.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorSlots.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorSlices.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorSliceZoom.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorSliceMenu.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorPlayhead.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorSample.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorSampleKnobs.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorSampleAttr.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorSampleEdit.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorMidi.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/MidiExportKey.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorShortcuts.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorSkin.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/PanelRenderer.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/PanelAssets.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/PanelLfo.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/PanelChordKeyboard.cpp
                ${PROJECT_SOURCE_DIR}/ui/src/grid/InspectorView.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/grid/InspectorInput.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/grid/InspectorPaint.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/grid/InspectorStrip.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/grid/InspectorViews.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/grid/InspectorEditor.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/grid/InspectorMixer.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/EditorInterface.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwareView.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwareSequencer.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwareSequencerCell.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwareInput.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwarePaint.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwareScreen.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwareGestures.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwareMenu.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwareOcta.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwareOctaPaint.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwarePads.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwareDeck.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwareEntry.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwarePresets.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwarePresetInput.cpp
        ${PROJECT_SOURCE_DIR}/ui/src/hardware/HardwarePresetMenu.cpp)

# Pack graphique de l'interface (DecaTrack_assets, voir son README).
set(DECATRACK_ASSETS ${PROJECT_SOURCE_DIR}/DecaTrack_assets)
set(DECATRACK_IMAGES)
foreach(name button_cap button_cap_down pad_off pad_on led_off led_teal led_orange led_amber lcd_bezel lcd_glass
             lcd_scanlines_tile field_off field_on well_panel frame_outline frame_header_bar fader_cap fader_track
             screw logo panel_grain_tile panel_lighting_overlay)
    list(APPEND DECATRACK_IMAGES ${DECATRACK_ASSETS}/2x/${name}.png)
endforeach()

foreach(name hw_key hw_key_down hw_pad hw_knob hw_screw hw_fader_cap hw_bezel
             hw_key_light hw_key_down_light hw_pad_light hw_knob_light)
    list(APPEND DECATRACK_IMAGES ${DECATRACK_ASSETS}/hw/${name}.png)
endforeach()

juce_add_binary_data(DecaTrackAssets SOURCES
    ${DECATRACK_IMAGES}
    ${DECATRACK_ASSETS}/filmstrips/1x/knob_body_filmstrip.png
    ${DECATRACK_ASSETS}/filmstrips/1x/knob_ticks_filmstrip.png
    ${DECATRACK_ASSETS}/icons/icon_copy_circle.svg
    ${DECATRACK_ASSETS}/icons/icon_play.svg
    ${DECATRACK_ASSETS}/icons/icon_stop.svg
    ${DECATRACK_ASSETS}/brand/dafonk_icon.svg
    ${PROJECT_SOURCE_DIR}/docs/manuel/manuel.pdf)  # manuel PDF (tools/manuel/pdf.py), ouvert par le menu du projet

target_include_directories(DecaTrack
    PRIVATE
        src
        ${PROJECT_SOURCE_DIR}/ui/src)

target_compile_definitions(DecaTrack
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_ASIO=1                     # Pilotes ASIO dans le standalone (en-tête SDK fourni par JUCE, GPLv3).
        JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(DecaTrack
    PRIVATE
        decatrack::core
        DecaTrackAssets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
