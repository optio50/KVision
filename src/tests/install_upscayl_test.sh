#!/usr/bin/env bash
# The installer warns when Upscayl is missing and stays quiet when the program
# and the Standard model are already in place. It does not download Upscayl
# and it does not install packages for this check.
set -euo pipefail

root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
base=$(mktemp -d)
trap 'rm -rf "$base"' EXIT

mkdir -p "$base/bin" "$base/home" "$base/tree"
cp "$root/install.sh" "$base/tree/install.sh"
chmod +x "$base/tree/install.sh"

# A download tool that records a call. The check must not run it.
cat > "$base/bin/curl" <<'EOF'
#!/bin/sh
echo curl >> "$UPSCAYL_NET_LOG"
exit 1
EOF
cat > "$base/bin/wget" <<'EOF'
#!/bin/sh
echo wget >> "$UPSCAYL_NET_LOG"
exit 1
EOF
chmod +x "$base/bin/curl" "$base/bin/wget"

export HOME="$base/home"
unset XDG_DATA_HOME || true
export UPSCAYL_NET_LOG="$base/net.log"
: > "$UPSCAYL_NET_LOG"
if command -v upscayl-bin >/dev/null 2>&1; then
    echo "upscayl-bin is already on PATH, so this check cannot isolate a missing copy" >&2
    exit 1
fi

run_check() {
    # The stub curl and wget come first. dirname and readlink stay available.
    PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=upscayl "$base/tree/install.sh" >"$base/out" 2>"$base/err"
}

place_bin() {
    local path=$1
    mkdir -p "$(dirname "$path")"
    printf '#!/bin/sh\nexit 0\n' > "$path"
    chmod +x "$path"
}

place_standard() {
    local dir=$1
    mkdir -p "$dir"
    : > "$dir/upscayl-standard-4x.param"
    : > "$dir/upscayl-standard-4x.bin"
}

# Nothing installed: warn, exit 0, and do not download.
run_check
grep -q 'Detection picture enhancement will not be available' "$base/out"
grep -q 'Upscayl was not found.' "$base/out"
grep -q 'https://github.com/upscayl/upscayl-ncnn/releases' "$base/out"
grep -q 'mkdir -p ~/.local/share/kvision/upscayl/models' "$base/out"
grep -q 'upscayl-standard-4x.param' "$base/out"
grep -q 'KVision does not install Upscayl' "$base/out"
grep -q 'Cameras are unaffected' "$base/out"
[ ! -s "$UPSCAYL_NET_LOG" ]
[ ! -s "$base/err" ]

# The program without the Standard model still warns.
share="$HOME/.local/share/kvision/upscayl"
place_bin "$share/upscayl-bin"
run_check
grep -q 'Detection picture enhancement will not be available' "$base/out"
grep -q 'The Upscayl photo model was not found.' "$base/out"
if grep -q 'Upscayl was not found.' "$base/out"; then
    echo "A program with no model was reported as missing" >&2
    exit 1
fi

# The program and the Standard model stay quiet.
place_standard "$share/models"
run_check
if grep -q 'will not be available' "$base/out"; then
    echo "An installed Upscayl still warned" >&2
    exit 1
fi
[ ! -s "$base/out" ]

# A program on PATH uses the Standard model in the user folder.
rm -rf "$share"
mkdir -p "$base/bin"
place_bin "$base/bin/upscayl-bin"
place_standard "$share/models"
run_check
if grep -q 'will not be available' "$base/out"; then
    echo "A path program with the user model still warned" >&2
    exit 1
fi

# Remove the user model. The path program is then not ready.
rm -rf "$share"
run_check
grep -q 'The Upscayl photo model was not found.' "$base/out"

# Beside KVision, with the model in that folder, stays quiet.
rm -f "$base/bin/upscayl-bin"
place_bin "$base/tree/build/upscayl-bin"
place_standard "$base/tree/build"
run_check
if grep -q 'will not be available' "$base/out"; then
    echo "A program beside KVision still warned" >&2
    exit 1
fi

# A file that cannot be run is ignored.
chmod a-x "$base/tree/build/upscayl-bin"
run_check
grep -q 'Upscayl was not found.' "$base/out"

# Install and update both warn, and the closing note repeats the same text.
awk '
    /^finish\(\)/ { in_finish = 1 }
    in_finish && /echo "\$UPSCAYL_NOTE"/ { found = 1 }
    in_finish && /^}/ { exit }
    END { exit !found }
' "$root/install.sh"
awk '
    /do_update\(\)/ { in_update = 1 }
    in_update && /warn_upscayl/ { found = 1 }
    in_update && /^}/ { exit }
    END { exit !found }
' "$root/install.sh"
grep -q 'warn_nvidia_decode; warn_upscayl; build' "$root/install.sh"
