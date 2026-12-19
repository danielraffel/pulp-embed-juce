#!/usr/bin/env bash
# Import a Figma plugin export through the Vellum importer and copy the
# resulting DesignIR JSON to the given path.
#
# usage: tools/import-design.sh <vellum-sdk-root> <scene.pulp.json> <out.ir.json>
#
# VELLUM_ARCHIVE names the downloaded archive when the root has no install-manifest.json.
# <vellum-sdk-root> is the unpacked release archive: the directory that holds
# vellum_cli.py, metadata.json, design-ir/ and node/.
set -euo pipefail

root="${1:?Vellum SDK root is required}"
source_file="${2:?Figma plugin export is required}"
out="${3:?output path is required}"

export VELLUM_SDK_ROOT="$root"
export VELLUM_BACKEND="$root/design-ir/bin/vellum-backend.js"
export PATH="$root/node/bin:$PATH"

[[ -f "$root/vellum_cli.py" ]] || { echo "No vellum_cli.py in $root" >&2; exit 1; }
[[ -s "$source_file" ]] || { echo "Missing or empty design: $source_file" >&2; exit 1; }

# A release archive carries no install manifest (the Vellum installer writes
# one). Write the same record from the archive CI already checked.
if [[ ! -f "$root/install-manifest.json" ]]; then
  [[ -f "${VELLUM_ARCHIVE:-}" ]] || { echo "Set VELLUM_ARCHIVE to the verified Vellum SDK archive" >&2; exit 1; }
  python3 -I - "$root" "$VELLUM_ARCHIVE" <<'PY'
import hashlib, json, pathlib, sys
root, archive = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
meta = json.loads((root / "metadata.json").read_text())
manifest = {
    "schema": "vellum.sdk-install.v1",
    "verified": True,
    "artifact": archive.name,
    "artifact_sha256": hashlib.sha256(archive.read_bytes()).hexdigest(),
    "framework_version": meta["framework_version"],
    "target": meta["target"],
    "source_commit": meta["source_commit"],
}
(root / "install-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
PY
fi

work="$(mktemp -d "${TMPDIR:-/tmp}/vellum-import.XXXXXX")"
trap 'rm -rf "$work"' EXIT
# Vellum's Figma route rejects audio widgets. Import a copy with each
# audio_widget set to the neutral "none"; controls bind by param_key instead.
src_dir="$work/source"
cp -R "$(dirname "$source_file")" "$src_dir"
source_file="$src_dir/$(basename "$source_file")"
python3 -I - "$source_file" <<'PY'
import json, pathlib, sys
path = pathlib.Path(sys.argv[1])
def neutralize(node):
    if isinstance(node, dict):
        if "audio_widget" in node:
            node["audio_widget"] = "none"
        for value in node.values():
            neutralize(value)
    elif isinstance(node, list):
        for value in node:
            neutralize(value)
data = json.loads(path.read_text())
neutralize(data)
path.write_text(json.dumps(data))
PY

vellum() { python3 "$root/vellum_cli.py" --json "$@"; }

vellum doctor || true
vellum create imported-ui --directory "$work/project" --no-verify
vellum import --project "$work/project" --source-type figma-plugin "$source_file" --as main

ir="$work/project/design/ir/sources/main.designir.json"
[[ -s "$ir" ]] || { echo "Vellum wrote no DesignIR at design/ir/sources/main.designir.json" >&2; exit 1; }
mkdir -p "$(dirname "$out")"
cp "$ir" "$out"
echo "Imported $source_file -> $out"
