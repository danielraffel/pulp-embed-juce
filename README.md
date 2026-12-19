# pulp-embed-juce

A JUCE adapter that puts a designed UI inside your plugin editor. Import a design from a tool such as Figma, mount it with one `juce::Component`, and bind its controls to your `AudioProcessor` parameters by ID. Your DSP and parameter code stay as they are.

The view is rendered by [Vellum](https://github.com/Generous-Corp/vellum), a UI framework built as the front end for [Pulp](https://github.com/Generous-Corp/pulp), an audio plugin framework. The adapter talks to Vellum through the C ABI in [pulp-view-embed](https://github.com/danielraffel/pulp-view-embed).

Status: experiment. Not for production use.

## Support

| Platform | Formats | Built and tested in CI | Not supported yet |
|---|---|---|---|
| macOS arm64 | VST3, AU, Standalone | Builds all three formats, runs the ctest suite including the `gui` render checks | |
| Windows x64 | VST3, Standalone | Nothing. The job fails with "Vellum SDK not published" | Everything, until Vellum ships a Windows SDK |
| Linux x64 | VST3, Standalone | Nothing. The job fails with "Vellum SDK not published" | Everything, until Vellum ships a Linux SDK |

AU is macOS only. Tests that create a window carry the `gui` label and run in GitHub CI only. Locally, use `ctest -LE gui`.

## Requirements

- Vellum SDK 0.2.6 and Pulp SDK v1.300.4, both for macOS arm64.
- A [pulp-view-embed](https://github.com/danielraffel/pulp-view-embed) checkout. Set `PULP_VIEW_EMBED_DIR`, or place it next to this repo as `../pulp-view-embed`.
- CMake 3.24 or newer. JUCE 8.0.4 is fetched by CMake.

## Quickstart

Import a design with the Vellum SDK, then build. The Vellum 0.2.6 SDK has no `vellum` binary yet. Until the launcher ships, run `python3 -s -E <vellum-sdk>/vellum_cli.py <command>` wherever this file says `vellum <command>`. python3 is required. [tools/import-design.sh](tools/import-design.sh) runs the same import the way CI does. The Figma importer drops audio widget bindings, so knobs are imported as plain shapes. Bind them by hand in code, as pulp-embed-juce-template does. The script also sets each `audio_widget` to `none` before importing, because the Figma route rejects them.

```bash
vellum create ui-project --directory ui-project --no-verify
vellum import --project ui-project --source-type figma-plugin scene.pulp.json --as main
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="/path/to/vellum-sdk;/path/to/pulp-sdk" \
  -DPULP_VIEW_EMBED_DIR=/path/to/pulp-view-embed
cmake --build build --target PulpEmbedJucePlugin_VST3 \
  PulpEmbedJucePlugin_AU PulpEmbedJucePlugin_Standalone
```

Then, in your editor:

```cpp
auto embed = std::make_unique<pulp_juce::PulpEmbedComponent>(
    juce::File("ui-project/design/ir/sources/main.designir.json"), 1000, 600, processor);
addAndMakeVisible(*embed);
```

A control binds when its `param_key` equals a JUCE parameter ID. Controls with no match stay visual-only.

To check a build without a DAW, run the standalone with `PULP_EMBED_SELFCHECK=1 PULP_EMBED_DEMO_IR_PATH=./ui-project/design/ir/sources/main.designir.json`. It waits for the editor, captures the live view, writes an offscreen PNG and reports the result.

## How it works

`PulpEmbedComponent` creates a view through the `pulp_view_embed.h` C ABI and hosts its native window with JUCE's native embedding component: `NSView*` on macOS, `HWND` on Windows and an X11 `Window` on Linux. Only the C header is included in adapter code. A C++ view built by hand can be mounted with the `NativeViewFactory` constructor.

## More

- [docs/porting-a-juce-plugin-ui.md](docs/porting-a-juce-plugin-ui.md): replacing an existing editor, binding, resizing, troubleshooting.
- [examples/synthetic-rack](examples/synthetic-rack/README.md): a complete example plugin.
- [pulp-embed-juce-template](https://github.com/danielraffel/pulp-embed-juce-template): a starter project.

## Migrating from the Pulp UI adapter

Replace the old component with `PulpEmbedComponent`, re-import the design with `vellum import`, and keep your parameter IDs. Remove the old Pulp UI headers and link targets, and add the Vellum and Pulp SDK prefixes to `CMAKE_PREFIX_PATH`.
