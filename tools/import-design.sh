#!/usr/bin/env bash
# Import a Figma plugin export through the Vellum importer and copy the
# resulting DesignIR JSON to the given path.
#
# usage: tools/import-design.sh <vellum-sdk-root> <scene.pulp.json> <out.ir.json>
#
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

work="$(mktemp -d "${TMPDIR:-/tmp}/vellum-import.XXXXXX")"
trap 'rm -rf "$work"' EXIT
vellum() { python3 "$root/vellum_cli.py" --json "$@"; }

vellum doctor || true
vellum create imported-ui --directory "$work/project" --no-verify
vellum import --project "$work/project" --source-type figma-plugin "$source_file" --as main

ir="$work/project/design/ir/sources/main.designir.json"
[[ -s "$ir" ]] || { echo "Vellum wrote no DesignIR at design/ir/sources/main.designir.json" >&2; exit 1; }
mkdir -p "$(dirname "$out")"
cp "$ir" "$out"
echo "Imported $source_file -> $out"
