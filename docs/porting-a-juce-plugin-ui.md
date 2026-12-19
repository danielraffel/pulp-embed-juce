# Replacing a JUCE editor with an embedded view

Your plugin stays a `juce::AudioProcessor`. Only `createEditor()` changes, and your JUCE license terms are unchanged. `examples/synthetic-rack/` is a buildable reference for everything below.

The Vellum 0.2.6 SDK has no `vellum` binary yet. Until the launcher ships, run `python3 -s -E <vellum-sdk>/vellum_cli.py <command>` wherever this file says `vellum <command>`. python3 is required. The Figma importer drops audio widget bindings, so knobs are imported as plain shapes. Bind them by hand in code, as pulp-embed-juce-template does.

## Choosing a path

- Imported design: run `vellum import` on a design from Figma or a similar tool and mount the DesignIR JSON it writes with `PulpEmbedComponent(juce::File source, w, h, processor)`. Give each interactive node an id equal to your JUCE parameter ID. Re-import to restyle, with no C++ edits.
- Hand-built view: subclass `DesignFrameView`, set each element's `param_key`, and mount it with the `NativeViewFactory` constructor. Use this for custom painting or controls that change at run time. `synthetic-rack` does this.
- Web content: out of scope here. Use `juce::WebBrowserComponent`.

Layout is flex and grid only. CSS block flow, floats, tables and multi-column layouts do not import.

## 1. Build setup

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="/path/to/vellum-sdk;/path/to/pulp-sdk" \
  -DPULP_VIEW_EMBED_DIR=/path/to/pulp-view-embed
```

A sibling `../pulp-view-embed` checkout is found automatically. On the imported-design path only `pulp_view_embed.h` enters your translation units. The hand-built path also needs the Vellum view headers.

## 2. Add the component to your editor

```cpp
embed_ = std::make_unique<pulp_juce::PulpEmbedComponent>(
    pulp::embed::NativeViewFactory{&makeMyView}, kW, kH, processor);
addAndMakeVisible(*embed_);
// in resized(): embed_->setBounds(getLocalBounds());
```

`processor` must outlive the component. Leave it out for a preview with no binding.

## 3. Bind controls with `param_key`

Give each interactive element a `param_key` equal to the JUCE parameter ID it drives:

```cpp
DesignFrameElement gain;
gain.kind = DesignFrameElement::Kind::knob;
gain.cx = 140; gain.cy = 110; gain.hit_radius = 26; gain.needle_d = "M0 0L0 -22";
gain.param_key = "input.gain";   // the APVTS ParameterID
```

A drag writes the host parameter with begin, set and end gestures. Automation and preset recall push values back into the control on the 30 Hz tick. `boundParameterCount()` reports how many keys resolved. Unmatched keys stay visual-only and keep their default value.

## 4. Dynamic controls and host actions

For controls that appear late, such as rack slots or tabs, re-key the element when the page changes:

```cpp
set_element_param_key(rackKnobA, "slot" + std::to_string(slot) + ".gain");

if (embed_->hostHasParam("slot2.cutoff"))
    label = embed_->hostParamDisplayText("slot2.cutoff", 0.5);
```

A discrete control must take its step count from the parameter, not from the options the design draws:

```cpp
const int steps = embed_->hostParamStepCount("lfo_waveform");
// 0 means continuous or unknown. Do not use it as a divisor.
```

For commands such as loading a preset, declare a `Kind::action` element and handle it in the editor:

```cpp
embed_->onHostAction = [this](const juce::String& action, const juce::var& args) {
    if (action == "load_preset") { loadPreset((int) args["index"]); return true; }
    return false;
};
```

Call into the host from the tick or update path, never from `paint()`. The embed snapshots values and display text once per tick and paints from the snapshot.

## 5. Resizing

```cpp
embed_->configureResizableEditor(*this);
```

This locks the host window to the design's aspect ratio, takes min and max sizes from the design, and sizes the editor to the design on open. The embedded native view covers JUCE's corner resizer, so resize from the host window edge. Content is letterboxed inside the embed. For a standalone app without window chrome, use the files in [`support/`](../support/README.md).

## Measure in Release

A Debug build of the render stack uses about three times the CPU of a Release build. The adapter logs `[pulp-embed] built Debug` on first attach as a reminder. The `synthetic-rack` self-check prints an `idleCpu` figure that means something only in Release.

## Troubleshooting

`create failed: result=N` comes from `pulp_embed_last_create_error`. Result codes from `pulp_view_embed.h`:

| Result | Code | Meaning |
|---|---|---|
| 1 | `INVALID_ARG` | Null argument, or a `struct_size` or `abi_version` mismatch. Usually your headers are newer than the runtime library. Set `desc.abi_version = min(PULP_VIEW_EMBED_ABI_VERSION, pulp_embed_abi_version())`. |
| 2 | `PARSE` | The DesignIR JSON did not parse. Re-run `vellum import`. |
| 3 | `MATERIALIZE` | The view tree failed to build. Your factory returned `nullptr` or the design is empty. |
| 5 | `HOST_CREATE` | No native view host exists for this platform or build. |
| 6 | `ATTACH` | The parent was not in a live window yet. Call `addAndMakeVisible` before the window is shown. |
| 7 | `UNSUPPORTED` | The capability is not available in this build. |
| 10 | `WRONG_THREAD` | Called off the creating thread. Use the JUCE message thread. |

`boundParameterCount() == 0` means no control key matches a JUCE parameter ID. The key is `param_key` for hand-built views and the widget id for imported designs.

An editor that renders at the wrong size when reopened while zoomed is usually forcing the design size in its constructor. Let the editor drive the size. The first non-zero `resized()` issues the first resize.

Run `pulp-embed-validate` from pulp-view-embed before testing in a DAW. It parses the design, reports the active backend and the parameter bindings, and lists missing assets:

```bash
pulp-embed-validate <bundle-dir | design.ir.json> [--design-w N --design-h N] \
  [--host-keys gain,mix] [--out preview.png]
```
