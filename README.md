# pulp-embed-juce

`pulp-embed-juce` is a JUCE adapter for the `pulp_view_embed` C ABI. The
embedded UI is imported and rendered by Vellum. Pulp owns DSP, parameters, and
state. The adapter mounts the Vellum view in a JUCE editor and forwards the
parameter bridge. The Pulp framework documentation is maintained at
https://github.com/Generous-Corp/pulp.

## Support matrix

| Platform | Formats | CI status |
| --- | --- | --- |
| macOS arm64 | VST3, AU, Standalone | CI builds the formats and runs the GUI-labeled render checks on a macOS runner |
| Windows x64 | VST3, Standalone | CI reports that the Vellum SDK is not published |
| Linux x64 | VST3, Standalone | CI reports that the Vellum SDK is not published |

Windows and Linux need a Vellum native backend and a published SDK asset.
The JUCE adapter selects `NSView*`, `HWND`, or an X11 Window through JUCE's
native embedding component. AU is macOS-only.

## Required SDKs

- Vellum SDK 0.2.6 for macOS arm64.
- Pulp SDK 1.300.4 for macOS arm64.
- A `pulp-view-embed` checkout that provides the unchanged
  `pulp_view_embed.h` ABI. Set `PULP_VIEW_EMBED_DIR` to that checkout. The
  default probe also accepts a sibling `../pulp-view-embed` checkout.

The CI workflow pins `PULP_VIEW_EMBED_REF` to the current pulp-view-embed commit.
Replace that one variable with the merged commit when the port lands.

## Quickstart

Import a design with the Pulp CLI, then build the plugin against the imported
bundle.

```bash
pulp import-design ./design.fig --emit js --out-dir ./build/imported-ui
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH=/path/to/pulp-sdk \
  -DPULP_VIEW_EMBED_DIR=/path/to/pulp-view-embed
cmake --build build --target PulpEmbedJucePlugin_VST3 \
  PulpEmbedJucePlugin_AU PulpEmbedJucePlugin_Standalone
PULP_EMBED_SELFCHECK=1 PULP_EMBED_DEMO_IR_PATH=./build/imported-ui \
  ./build/PulpEmbedJucePlugin_artefacts/Release/Standalone/PulpEmbedJuce
```

The self-check waits for the editor to attach, captures the live view, writes a
deterministic offscreen PNG, and reports whether the captures succeeded. It
runs without a DAW and does not launch a browser.

## Using the adapter

```cpp
auto embed = std::make_unique<pulp_juce::PulpEmbedComponent>(
    juce::File("imported-ui"), 1000, 600, processor);
addAndMakeVisible(*embed);
```

A design control binds when its `param_key` equals a JUCE parameter ID. Pulp
keeps the parameter values and state. Vellum owns the imported UI and its
rendering. The C ABI is the only view dependency in adapter code.

## Migration from the old Pulp-UI adapter

Replace the old Pulp-UI component with `PulpEmbedComponent`, import the design
with `pulp import-design`, and pass the imported bundle or DesignIR JSON to the
constructor. Keep the existing `AudioProcessor` and parameter IDs. Controls
with matching `param_key` values continue to bind through the host bridge.
Remove old Pulp-UI headers and link targets. Add `PULP_VIEW_EMBED_DIR` and the
matching Vellum and Pulp SDK prefixes to the build.

The old UI implementation did not provide the Vellum import path. Re-import
existing designs before comparing captures.

## Tests

The repository contains ABI, parameter-bridge, native-view, and image-compare
self-checks. Local sandbox runs use `ctest -LE gui`. Tests that create a native
view, JUCE GUI state, or a render are labeled `gui` and run in the macOS CI job.
The creation-failure test uses an invalid source and does not create a window.
Windows and Linux jobs report the missing SDK asset.
