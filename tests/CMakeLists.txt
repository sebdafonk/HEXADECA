include(FetchContent)

FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.9.1
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(Catch2)

# Tests du noyau : ne lient PAS JUCE.
add_executable(decatrack_core_tests
    support/AllocationTracker.cpp
    support/AudioFileBuilder.cpp
    core/ConstantsTests.cpp
    core/PadTrigTests.cpp
    core/SpscFifoTests.cpp
    core/FireTests.cpp
    core/ObjectPoolTests.cpp
    core/SnapshotExchangeTests.cpp
    core/TransportTests.cpp
    core/AudioThreadLogTests.cpp
    core/ModelTests.cpp
    core/ProjectSerializerTests.cpp
    core/ProjectHistoryTests.cpp
    core/WavFileTests.cpp
    core/OfflineRendererTests.cpp
    core/RenderReferenceTests.cpp
    core/AudioFileDecodeTests.cpp
    core/SampleCacheTests.cpp
    core/SampleManagerTests.cpp
    core/StaticStreamTests.cpp
    core/StaticReverseLoopTests.cpp
    core/RexTests.cpp
    core/VoiceMathTests.cpp
    core/SampleVoiceTests.cpp
    core/SamplerProcessorTests.cpp
    core/SequencerTests.cpp
    core/SequencerMidiTests.cpp
    core/SequencerRenderTests.cpp
    core/TrigCountTests.cpp
    core/MixerModelTests.cpp
    core/MixerTests.cpp
    core/MixerSmoothingTests.cpp
    core/MixerRenderTests.cpp
    core/CueTests.cpp
    core/InputCdTests.cpp
    core/InputMixTests.cpp
    core/TrackScaleTests.cpp
    core/TrigQuantTests.cpp
    core/PatternEditingTests.cpp
    core/ControlMappingTests.cpp
    core/KnobTextTests.cpp
    core/ProjectSessionTests.cpp
    core/ProjectFileTests.cpp
    core/PresetTests.cpp
    core/PartSaveTests.cpp
    core/SampleListTests.cpp
    core/PLockTests.cpp
    core/TrigConditionTests.cpp
    core/ConditionSequencerTests.cpp
    core/MicroTimingTests.cpp
    core/SliceTests.cpp
    core/SampleEditorTests.cpp
    core/SampleEditorVoiceTests.cpp
    core/TimeStretchTests.cpp
    core/TrackFilterTests.cpp
    core/TrackFxTests.cpp
    core/LfoTests.cpp
    core/LfoRenderTests.cpp
    core/FxTests.cpp
    core/FxRenderTests.cpp
    core/ToneFxTests.cpp
    core/SliceSpanTests.cpp
    core/TriglessOneShotTests.cpp
    core/TriglessRenderTests.cpp
    core/Fx1ChoiceTests.cpp
    core/BankTests.cpp
    core/StepClipboardTests.cpp
    core/PatternChangeTests.cpp
    core/ChainTests.cpp
    core/PatternChangeRenderTests.cpp
    core/SceneTests.cpp
    core/SceneRenderTests.cpp
    core/MachineRenderTests.cpp
    core/MachineChainTests.cpp
    core/LooperTests.cpp
    core/LooperRenderTests.cpp
    core/RecorderTests.cpp
    core/RecorderRenderTests.cpp
    core/LivePlayTests.cpp
    core/MidiInputTests.cpp
    core/MidiMachineTests.cpp
    core/MidiArpTests.cpp
    core/NoteRecordingTests.cpp
    core/KeyboardTests.cpp
    core/SlotTests.cpp
    core/SliceEditTests.cpp
    core/TransientSliceTests.cpp
    core/MidiLearnTests.cpp
    core/RecShortcutsTests.cpp
    core/SetExportRealTests.cpp
    core/SetExportReportTests.cpp
    core/SetExportTests.cpp
    core/SetImportTests.cpp
    core/ProjectExportTests.cpp
    core/SetImportMachinesTests.cpp
    core/SetImportPlaybackTests.cpp
    core/SetImportFxTests.cpp
    core/SetImportRecorderTests.cpp
    core/MetronomeTests.cpp
    core/SamplePreviewTests.cpp
    core/PatternTempoTests.cpp
    core/TempoSyncTests.cpp
    core/MasterTrackTests.cpp
    core/OctaModeTests.cpp
    core/OctaModeMasterTests.cpp
    core/OctaModeRenderTests.cpp
    core/StepShortcutsTests.cpp
    core/FreezeTests.cpp
    core/MidiExportTests.cpp
    core/MidiFileTests.cpp)

target_include_directories(decatrack_core_tests PRIVATE support ${CMAKE_SOURCE_DIR}/core/src/external)

target_link_libraries(decatrack_core_tests PRIVATE decatrack::core Catch2::Catch2WithMain)

if(MSVC)
    target_compile_options(decatrack_core_tests PRIVATE /utf-8)
endif()

list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
target_compile_definitions(decatrack_core_tests PRIVATE DECATRACK_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")

include(Catch)
catch_discover_tests(decatrack_core_tests)
