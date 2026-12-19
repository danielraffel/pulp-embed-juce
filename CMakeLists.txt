# pulp-embed-juce — JUCE adapter for the pulp_view_embed C ABI.
#
# Provides PulpEmbedComponent (a juce::Component) that embeds a Pulp-imported
# design. Depends ONLY on the flat C ABI header — no Pulp C++ types.
#
# Configure (needs an installed Pulp SDK and the pulp-view-embed checkout):
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
#     -DCMAKE_PREFIX_PATH=/path/to/pulp-sdk-install \
#     -DPULP_VIEW_EMBED_DIR=/path/to/pulp-view-embed
cmake_minimum_required(VERSION 3.24)
project(pulp_embed_juce VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(PULP_EMBED_JUCE_BUILD_EXAMPLE "Build the standalone example app" OFF)
option(PULP_EMBED_JUCE_BUILD_TESTS "Build the headless adapter tests" ON)

if(PULP_EMBED_JUCE_BUILD_TESTS)
    enable_testing()
endif()

# ── the embedding C ABI library (separate repo) ──────────────────────────
# Primary distribution is the Phase-D signed tarball + find_package; until a
# consumer wires that, point -DPULP_VIEW_EMBED_DIR at a pulp-view-embed checkout.
# Sibling-checkout fallback (matches the repo's resolve pattern): if unset, probe
# a ../pulp-view-embed alongside this repo so a fresh clone-next-to-clone builds
# without extra flags.
set(PULP_VIEW_EMBED_DIR "" CACHE PATH "Path to the pulp-view-embed checkout")
if(NOT PULP_VIEW_EMBED_DIR)
    foreach(_cand "${CMAKE_CURRENT_SOURCE_DIR}/../pulp-view-embed")
        if(EXISTS "${_cand}/CMakeLists.txt")
            get_filename_component(PULP_VIEW_EMBED_DIR "${_cand}" ABSOLUTE)
            message(STATUS "pulp-embed-juce: using sibling pulp-view-embed at ${PULP_VIEW_EMBED_DIR}")
            break()
        endif()
    endforeach()
endif()
if(NOT PULP_VIEW_EMBED_DIR OR NOT EXISTS "${PULP_VIEW_EMBED_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "Set -DPULP_VIEW_EMBED_DIR to the pulp-view-embed checkout")
endif()
add_subdirectory("${PULP_VIEW_EMBED_DIR}" pulp-view-embed-build)

# ── JUCE ─────────────────────────────────────────────────────────────────
# JUCE 8.0.x's juce_AudioSampleBuffer.h uses std::alignment_of_v while relying
# on <type_traits> arriving transitively. Recent Apple libc++ (Xcode 16.3+)
# removed that transitive include, so the JUCE build fails with
# "no member named 'alignment_of_v' in namespace 'std'". Force-include
# <type_traits> for the JUCE targets defined below (directory-scoped, applied
# only under Apple Clang where the regression lives). Harmless where the header
# is already present; version-agnostic across JUCE 8.0.x.
if(APPLE AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-include$<SEMICOLON>type_traits>)
endif()
# Skip the fetch when the parent project has already added JUCE (e.g. a host
# plugin add_subdirectory()s its own JUCE checkout, then add_subdirectory()s
# this adapter). FetchContent_MakeAvailable is NOT idempotent across an
# already-populated JUCE source tree — re-adding it triggers duplicate target
# errors (juce_osc, juce_product_unlocking, juce_video, juce_build_tools,
# juceaide, …). Probe for a stable JUCE target name to detect that case.
if(NOT TARGET juce::juce_core)
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
else()
    message(STATUS "pulp-embed-juce: parent project already added JUCE — skipping FetchContent")
endif()

# ── the adapter library ──────────────────────────────────────────────────
add_library(pulp_embed_juce STATIC src/PulpEmbedComponent.cpp)
target_include_directories(pulp_embed_juce
    PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_link_libraries(pulp_embed_juce
    PUBLIC pulp_view_embed
           juce::juce_gui_basics
           juce::juce_gui_extra        # platform native-child wrappers
           juce::juce_audio_processors # juce::AudioProcessor (the param-bridge ctor)
    PRIVATE juce::juce_recommended_config_flags)
target_compile_definitions(pulp_embed_juce PUBLIC
    JUCE_GLOBAL_MODULE_SETTINGS_ENABLED=0)

# The importer JS bundle dir (high-fidelity scripted-UI render) baked into the
# example/plugin so it loads the same Figma fixture the iPlug2 adapter uses.
set(PULP_EMBED_DEMO_IR "${PULP_VIEW_EMBED_DIR}/fixtures/figma-vst-style/bundle")

# ── optional standalone example ──────────────────────────────────────────
if(PULP_EMBED_JUCE_BUILD_EXAMPLE)
    juce_add_gui_app(pulp-embed-juce-demo
        PRODUCT_NAME "Pulp Embed (JUCE)"
        VERSION 0.1.0
        BUNDLE_ID dev.pulp.embed.juce.demo)
    target_sources(pulp-embed-juce-demo PRIVATE examples/standalone/Main.cpp)
    target_link_libraries(pulp-embed-juce-demo PRIVATE
        pulp_embed_juce
        juce::juce_gui_extra
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
    target_compile_definitions(pulp-embed-juce-demo PRIVATE
        PULP_EMBED_DEMO_IR="${PULP_EMBED_DEMO_IR}")
endif()

# ── real plugin (VST3 + AU) whose editor hosts PulpEmbedComponent ─────────
# Built by default so `cmake --build build` produces the plugin formats; the
# format validators (auval / pluginval / load smokes) run against these.
option(PULP_EMBED_JUCE_BUILD_PLUGIN "Build the VST3/AU plugin example" ON)
if(PULP_EMBED_JUCE_BUILD_PLUGIN)
    juce_add_plugin(PulpEmbedJucePlugin
        PRODUCT_NAME "PulpEmbedJuce"
        COMPANY_NAME "Pulp"
        BUNDLE_ID dev.pulp.embed.juce.plugin
        PLUGIN_MANUFACTURER_CODE Pulp
        PLUGIN_CODE Pemj            # unique 4-char code (distinct from iPlug2 'Pemb')
        # Standalone is the plugin wrapped as an app: it builds the SAME
        # AudioProcessorEditor the VST3/AU host opens, so a headless self-check
        # of the Standalone proves the embed renders in the real plugin editor.
        FORMATS VST3 AU Standalone
        VST3_CATEGORIES Fx
        AU_MAIN_TYPE kAudioUnitType_Effect
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE   # follow "validate before install"; install is explicit
        VERSION 0.1.0)

    juce_generate_juce_header(PulpEmbedJucePlugin)

    target_sources(PulpEmbedJucePlugin PRIVATE
        examples/plugin/PluginProcessor.cpp
        examples/plugin/PluginEditor.cpp)
    target_include_directories(PulpEmbedJucePlugin PRIVATE examples/plugin)
    target_compile_definitions(PulpEmbedJucePlugin PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)
    target_compile_definitions(PulpEmbedJucePlugin PRIVATE
        PULP_EMBED_DEMO_IR="${PULP_EMBED_DEMO_IR}")
    target_link_libraries(PulpEmbedJucePlugin PRIVATE
        pulp_embed_juce
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
endif()

# ── canonical end-to-end example: the synthetic effect rack (P4.1) ─────────
# A real JUCE plugin (VST3 + Standalone) whose editor IS a hand-built
# native Pulp view (SyntheticRackView) demonstrating, together: static param_key
# binding, a runtime-accessor-bound paged rack, one host action, and
# configureResizableEditor. Built by default so `cmake --build build` produces it.
option(PULP_EMBED_JUCE_BUILD_SYNTHETIC_RACK "Build the canonical synthetic-rack example plugin" ON)
if(PULP_EMBED_JUCE_BUILD_SYNTHETIC_RACK)
    juce_add_plugin(SyntheticRackPlugin
        PRODUCT_NAME "SyntheticRack"
        COMPANY_NAME "Pulp"
        BUNDLE_ID dev.pulp.embed.juce.synthrack
        PLUGIN_MANUFACTURER_CODE Pulp
        PLUGIN_CODE Psrk            # unique 4-char code (distinct from Pemj/Pemb)
        FORMATS VST3 Standalone     # AU off by default (see note above)
        VST3_CATEGORIES Fx
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VERSION 0.1.0)
    juce_generate_juce_header(SyntheticRackPlugin)
    target_sources(SyntheticRackPlugin PRIVATE examples/synthetic-rack/PluginMain.cpp)
    target_include_directories(SyntheticRackPlugin PRIVATE examples/synthetic-rack)
    target_compile_definitions(SyntheticRackPlugin PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(SyntheticRackPlugin PRIVATE
        pulp_embed_juce
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
endif()

# ── headless adapter tests ────────────────────────────────────────────────
# A console self-check of the ABI v6 string API (capture/restore round-trip).
# Loads the FAITHFUL DesignIR fixture (text_fields live on that lane).
if(PULP_EMBED_JUCE_BUILD_TESTS)
    set(PULP_EMBED_FAITHFUL_IR
        "${PULP_VIEW_EMBED_DIR}/fixtures/figma-vst-style-faithful/design.ir.json")
    juce_add_console_app(pulp-embed-juce-string-test
        PRODUCT_NAME "pulp-embed-juce-string-test")
    juce_generate_juce_header(pulp-embed-juce-string-test)
    target_sources(pulp-embed-juce-string-test PRIVATE examples/string-test/main.cpp)
    target_compile_definitions(pulp-embed-juce-string-test PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        PULP_EMBED_FAITHFUL_IR="${PULP_EMBED_FAITHFUL_IR}")
    target_link_libraries(pulp-embed-juce-string-test PRIVATE
        pulp_embed_juce
        juce::juce_gui_extra
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
    # GNU ld single-pass: fontconfig must come after libskia.a (Linux SDK export).
    if(COMMAND pulp_link_fontconfig_after_skia)
        pulp_link_fontconfig_after_skia(pulp-embed-juce-string-test)
    endif()
    add_test(NAME string-test COMMAND pulp-embed-juce-string-test)
    set_tests_properties(string-test PROPERTIES LABELS gui)

    # Native-view e2e: mount a hand-built DesignFrameView via the factory ctor and
    # prove its param_key'd controls bind to a juce::AudioProcessor's parameters.
    juce_add_console_app(pulp-embed-juce-native-view-test
        PRODUCT_NAME "pulp-embed-juce-native-view-test")
    juce_generate_juce_header(pulp-embed-juce-native-view-test)
    target_sources(pulp-embed-juce-native-view-test PRIVATE examples/native-view-test/main.cpp)
    target_compile_definitions(pulp-embed-juce-native-view-test PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries(pulp-embed-juce-native-view-test PRIVATE
        pulp_embed_juce
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
    if(COMMAND pulp_link_fontconfig_after_skia)
        pulp_link_fontconfig_after_skia(pulp-embed-juce-native-view-test)
    endif()
    add_test(NAME native-view-test COMMAND pulp-embed-juce-native-view-test)
    set_tests_properties(native-view-test PROPERTIES LABELS gui)

    # Helper: a headless console test target that links the adapter + the JUCE
    # modules its native-view path needs. Keeps the regression tests
    # DRY (they share the exact same link surface as native-view-test).
    function(pulp_embed_juce_add_console_test name src)
        juce_add_console_app(${name} PRODUCT_NAME "${name}")
        juce_generate_juce_header(${name})
        target_sources(${name} PRIVATE ${src})
        target_compile_definitions(${name} PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
        target_link_libraries(${name} PRIVATE
            pulp_embed_juce
            juce::juce_audio_processors
            juce::juce_gui_extra
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
        if(COMMAND pulp_link_fontconfig_after_skia)
            pulp_link_fontconfig_after_skia(${name})
        endif()
    endfunction()

    # An unbound design control keeps its imported default (the -1.0
    # get_param sentinel), rather than snapping to 0.
    pulp_embed_juce_add_console_test(pulp-embed-juce-unbound-default-test
        examples/unbound-default-test/main.cpp)
    add_test(NAME unbound-default-test COMMAND pulp-embed-juce-unbound-default-test)
    set_tests_properties(unbound-default-test PROPERTIES LABELS gui)

    # The ctor does not force the design size; the owning editor drives
    # size on open (kills the reopen-while-zoomed double-render).
    pulp_embed_juce_add_console_test(pulp-embed-juce-size-on-open-test
        examples/size-on-open-test/main.cpp)
    add_test(NAME size-on-open-test COMMAND pulp-embed-juce-size-on-open-test)
    set_tests_properties(size-on-open-test PROPERTIES LABELS gui)

    # Failed creation must leave a safe, inspectable component. This test uses
    # an invalid source and never creates a JUCE MessageManager or native view.
    pulp_embed_juce_add_console_test(pulp-embed-juce-creation-failure-test
        examples/creation-failure-test/main.cpp)
    add_test(NAME creation-failure-test COMMAND pulp-embed-juce-creation-failure-test)

    # Runtime host-param accessor (live cache invalidation) and the
    # host-action channel, via the adapter seams the v8 callbacks trampoline into.
    pulp_embed_juce_add_console_test(pulp-embed-juce-host-surface-test
        examples/host-surface-test/main.cpp)
    add_test(NAME host-surface-test COMMAND pulp-embed-juce-host-surface-test)
    set_tests_properties(host-surface-test PROPERTIES LABELS gui)

    # The host->UI pump against a LIVE key set: a view-driven re-key (paged rack)
    # must re-resolve the bindings so the re-keyed element tracks its NEW
    # parameter, while an idle pump must not re-enumerate the key set every tick.
    # Also covers the v10 step-count seam (the parameter's steps, not the design's
    # option count).
    pulp_embed_juce_add_console_test(pulp-embed-juce-live-key-test
        examples/live-key-test/main.cpp)
    add_test(NAME live-key-test COMMAND pulp-embed-juce-live-key-test)
    set_tests_properties(live-key-test PROPERTIES LABELS gui)

    # Driving a control by (key, value) through the REAL pointer path: the host
    # parameter must arrive, bracketed by one ordered begin/end gesture; a control
    # hit-testing skips and an unknown key must FAIL rather than no-op green; and a
    # discrete parameter must land on the intended index across its whole range
    # (the divisor is the host's step count minus one).
    pulp_embed_juce_add_console_test(pulp-embed-juce-param-drive-test
        examples/param-drive-test/main.cpp)
    add_test(NAME param-drive-test COMMAND pulp-embed-juce-param-drive-test)
    set_tests_properties(param-drive-test PROPERTIES LABELS gui)

    # P4.1 — the canonical fixture's headless self-check: the SyntheticRackView
    # paging/re-key + host-action logic in isolation, then the embed adapter
    # surfaces (static + paged binding, display text, action) against a real
    # SyntheticRackProcessor. Shares the synthetic-rack example headers.
    pulp_embed_juce_add_console_test(pulp-embed-juce-synthetic-rack-test
        examples/synthetic-rack/headless_selfcheck.cpp)
    target_include_directories(pulp-embed-juce-synthetic-rack-test PRIVATE
        examples/synthetic-rack)
    add_test(NAME synthetic-rack-test COMMAND pulp-embed-juce-synthetic-rack-test)
    set_tests_properties(synthetic-rack-test PROPERTIES LABELS gui)

    # QA harness — the reference-compare core (PulpEmbedImageCompare.h) is pure
    # RGBA tolerance math with no JUCE/SDK dependency, so it builds and runs as a
    # plain executable anywhere.
    add_executable(pulp-embed-juce-qa-compare-test test/qa_image_compare_test.cpp)
    add_test(NAME qa-compare-test COMMAND pulp-embed-juce-qa-compare-test)

    # The JUCE glue on top (PulpEmbedQaHarness.h: juce::Image <-> RGBA + PNG-file
    # compare) is compiled + exercised through the full adapter link surface.
    pulp_embed_juce_add_console_test(pulp-embed-juce-qa-harness-test
        test/qa_harness_test.cpp)
    add_test(NAME qa-harness-test COMMAND pulp-embed-juce-qa-harness-test)
    set_tests_properties(qa-harness-test PROPERTIES LABELS gui)
endif()
