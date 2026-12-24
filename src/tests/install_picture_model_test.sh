#!/usr/bin/env bash
# The picture-model prompt reads a published English test, marks the fastest
# model within 1.5 recall points of the best, and saves that name. A saved
# name and an index that already names a model are kept. The end of the run
# says where to index.
set -euo pipefail

root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
base=$(mktemp -d)
trap 'rm -rf "$base"' EXIT

origin_home=$HOME
origin_stamp=
if [ -f "$origin_home/.config/KVision/picture-model" ]; then
    origin_stamp=$(stat -c %Y "$origin_home/.config/KVision/picture-model")
fi

mkdir -p "$base/home"
cp "$root/install.sh" "$base/tree/install.sh" 2>/dev/null || mkdir -p "$base/tree"
cp "$root/install.sh" "$base/tree/install.sh"
chmod +x "$base/tree/install.sh"

cat > "$base/chart.html" <<'EOF'
<details><summary>English</summary><table>
<tr><td>ViT-SO400M-16-SigLIP2-384__webli</td><td>3854</td><td>56.57</td><td>85.99</td><td>✅</td></tr>
<tr><td>ViT-B-32__openai</td><td>1004</td><td>2.26</td><td>69.9</td><td>✅</td></tr>
<tr><td>NotInPackage__webli</td><td>1000</td><td>4.00</td><td>85.90</td><td>✅</td></tr>
<tr><td>ViT-B-16-SigLIP2__webli</td><td>3038</td><td>5.81</td><td>84.86</td><td>✅</td></tr>
<tr><td>ViT-L-16-SigLIP2-256__webli</td><td>2830</td><td>23.77</td><td>85.03</td><td>✅</td></tr>
<tr><td>ViT-H-14-quickgelu__dfn5b</td><td>4701</td><td>38.74</td><td>85.09</td><td>❌</td></tr>
</table></details>
<details><summary>Arabic</summary><table>
<tr><td>nllb-clip-large-siglip__v1</td><td>4226</td><td>75.05</td><td>99.0</td><td>✅</td></tr>
</table></details>
EOF

cat > "$base/allow.txt" <<'EOF'
ViT-SO400M-16-SigLIP2-384__webli
ViT-B-32__openai
ViT-B-16-SigLIP2__webli
ViT-L-16-SigLIP2-256__webli
ViT-H-14-quickgelu__dfn5b
nllb-clip-large-siglip__v1
EOF

run_model() {
    local config=$1
    shift
    mkdir -p "$config"
    env -u KVISION_MODEL_CHOICE \
        HOME="$base/home" \
        XDG_CONFIG_HOME="$config" \
        KVISION_CHECK=picture-model \
        KVISION_PICTURE_SERVICE=running \
        KVISION_MODEL_DOWNLOAD=skip \
        KVISION_MODEL_CHART="$base/chart.html" \
        KVISION_MODEL_ALLOW="$base/allow.txt" \
        "$@" \
        "$base/tree/install.sh" >"$base/out" 2>"$base/err"
}

# Fresh choice. Enter is the fast model near the top of the test.
run_model "$base/fresh"
grep -q 'ViT-B-16-SigLIP2__webli' "$base/out"
grep -q 'ViT-B-16-SigLIP2__webli.*recommended' "$base/out"
grep -q 'Press Enter for 3.' "$base/out"
grep -q 'Using 3.' "$base/out"
grep -q 'AI search needs the saved pictures indexed before it can be used.' "$base/out"
grep -q 'Open Settings, choose Detection, and under Picture tools press Index saved pictures.' "$base/out"
[ "$(cat "$base/fresh/KVision/picture-model")" = "ViT-B-16-SigLIP2__webli" ]
if grep -q 'NotInPackage__webli' "$base/out"; then
    echo "A model the package cannot load was offered" >&2
    exit 1
fi
if grep -q 'ViT-H-14-quickgelu__dfn5b' "$base/out"; then
    echo "A beaten model was offered" >&2
    exit 1
fi
if grep -q 'nllb-clip-large-siglip__v1' "$base/out"; then
    echo "A non-English row was offered" >&2
    exit 1
fi
[ ! -s "$base/err" ]

# A numbered choice is saved instead of the recommended row.
run_model "$base/pick" KVISION_MODEL_CHOICE=1
grep -q 'Using 1.' "$base/out"
[ "$(cat "$base/pick/KVision/picture-model")" = "ViT-SO400M-16-SigLIP2-384__webli" ]

# A number that is not on the list keeps the recommended model.
run_model "$base/badpick" KVISION_MODEL_CHOICE=99
grep -q 'That choice is not in the list. Using 3.' "$base/out"
[ "$(cat "$base/badpick/KVision/picture-model")" = "ViT-B-16-SigLIP2__webli" ]

# A saved name is kept, and the menu is not shown.
mkdir -p "$base/kept/KVision"
printf '%s\n' 'ViT-L-16-SigLIP2-256__webli' > "$base/kept/KVision/picture-model"
run_model "$base/kept"
if grep -q 'Press Enter' "$base/out"; then
    echo "A saved model was asked again" >&2
    exit 1
fi
[ "$(cat "$base/kept/KVision/picture-model")" = "ViT-L-16-SigLIP2-256__webli" ]
grep -q 'AI search needs the saved pictures indexed before it can be used.' "$base/out"

# An index that already names a model is kept, and the end note says so.
python3 - "$base/indexed/KVision/logs/picture-index.dat" <<'PY'
import pathlib, struct, sys
name = "ViT-L-16-SigLIP2-256__webli"
raw = name.encode("utf-16-be")
path = pathlib.Path(sys.argv[1])
path.parent.mkdir(parents=True, exist_ok=True)
path.write_bytes(struct.pack(">IiI", 0x4B565049, 2, len(raw)) + raw)
PY
run_model "$base/indexed"
grep -q 'Picture search model is already ViT-L-16-SigLIP2-256__webli.' "$base/out"
grep -q 'Saved pictures are already indexed with this model.' "$base/out"
if grep -q 'Press Enter' "$base/out"; then
    echo "An indexed model was asked again" >&2
    exit 1
fi
[ "$(cat "$base/indexed/KVision/picture-model")" = "ViT-L-16-SigLIP2-256__webli" ]

# A saved name the package cannot load is replaced by the recommended model.
mkdir -p "$base/rejected/KVision"
printf '%s\n' 'ViT-gopt-16-SigLIP2-384__webli' > "$base/rejected/KVision/picture-model"
run_model "$base/rejected"
grep -q 'Using 3.' "$base/out"
[ "$(cat "$base/rejected/KVision/picture-model")" = "ViT-B-16-SigLIP2__webli" ]

# A chart that cannot be read uses the built-in model when the package has it.
printf 'not a table\n' > "$base/empty.html"
env HOME="$base/home" \
    XDG_CONFIG_HOME="$base/emptycfg" \
    KVISION_CHECK=picture-model \
    KVISION_PICTURE_SERVICE=running \
    KVISION_MODEL_DOWNLOAD=skip \
    KVISION_MODEL_CHART="$base/empty.html" \
    KVISION_MODEL_ALLOW="$base/allow.txt" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'The published model test could not be read. Using ViT-B-16-SigLIP2__webli.' "$base/out"
[ "$(cat "$base/emptycfg/KVision/picture-model")" = "ViT-B-16-SigLIP2__webli" ]

# No usable fallback is left unwritten.
printf '%s\n' 'ViT-B-32__openai' > "$base/narrow.txt"
env HOME="$base/home" \
    XDG_CONFIG_HOME="$base/narrowcfg" \
    KVISION_CHECK=picture-model \
    KVISION_PICTURE_SERVICE=running \
    KVISION_MODEL_DOWNLOAD=skip \
    KVISION_MODEL_CHART="$base/empty.html" \
    KVISION_MODEL_ALLOW="$base/narrow.txt" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'The picture package cannot load ViT-B-16-SigLIP2__webli.' "$base/out"
[ ! -f "$base/narrowcfg/KVision/picture-model" ]

if [ -n "$origin_stamp" ]; then
    now=$(stat -c %Y "$origin_home/.config/KVision/picture-model")
    [ "$now" = "$origin_stamp" ]
else
    [ ! -f "$origin_home/.config/KVision/picture-model" ]
fi
