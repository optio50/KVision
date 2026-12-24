#!/usr/bin/env bash
# The installer says when Upscayl or the picture service is missing, offers to
# install them, and stays quiet when both are already in place. A run that
# cannot ask does not download them. A yes that fails prints the manual steps.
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
    local picture=${1:-missing}
    local extras=${2:-}
    # The stub curl and wget come first. dirname and readlink stay available.
    PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=upscayl KVISION_PICTURE_SERVICE="$picture" \
        KVISION_INSTALL_EXTRAS="$extras" "$base/tree/install.sh" >"$base/out" 2>"$base/err"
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

# Nothing installed: say so, offer the manual steps, exit 0, and do not download.
run_check
grep -q 'Upscayl and the Immich picture service are not installed' "$base/out"
grep -q 'Run ./install.sh again in a terminal and answer yes to install them.' "$base/out"
grep -q 'Detection picture enhancement will not be available' "$base/out"
grep -q 'Upscayl was not found.' "$base/out"
grep -q 'The Immich picture service is not running.' "$base/out"
grep -q 'https://github.com/upscayl/upscayl-ncnn/releases' "$base/out"
grep -q 'mkdir -p ~/.local/share/kvision/upscayl/models' "$base/out"
grep -q 'upscayl-standard-4x.param' "$base/out"
grep -q 'immich-ml\[cpu\]' "$base/out"
grep -q '127.0.0.1' "$base/out"
grep -q 'Cameras are unaffected' "$base/out"
[ ! -s "$UPSCAYL_NET_LOG" ]
[ ! -s "$base/err" ]

# The program without the Standard model still warns. The picture service is present.
share="$HOME/.local/share/kvision/upscayl"
place_bin "$share/upscayl-bin"
run_check running
grep -q 'Detection picture enhancement will not be available' "$base/out"
grep -q 'The Upscayl photo model was not found.' "$base/out"
if grep -q 'Upscayl was not found.' "$base/out"; then
    echo "A program with no model was reported as missing" >&2
    exit 1
fi
if grep -q 'Immich picture service are not installed' "$base/out"; then
    echo "A missing model was reported as a missing picture service" >&2
    exit 1
fi

# The program and the Standard model stay quiet when the picture service is running.
# A saved picture model is kept without a question.
place_standard "$share/models"
mkdir -p "$HOME/.config/KVision"
printf '%s\n' 'ViT-B-16-SigLIP2__webli' > "$HOME/.config/KVision/picture-model"
run_check running
if grep -q 'will not be available' "$base/out"; then
    echo "An installed Upscayl still warned" >&2
    exit 1
fi
[ ! -s "$base/out" ]

# Upscayl is ready and the picture service is missing.
run_check missing
grep -q 'The Immich picture service is not installed' "$base/out"
if grep -q 'Upscayl was not found.' "$base/out"; then
    echo "A ready Upscayl was reported as missing" >&2
    exit 1
fi

# A program on PATH uses the Standard model in the user folder.
rm -rf "$share"
mkdir -p "$base/bin"
place_bin "$base/bin/upscayl-bin"
place_standard "$share/models"
run_check running
if grep -q 'will not be available' "$base/out"; then
    echo "A path program with the user model still warned" >&2
    exit 1
fi

# Remove the user model. The path program is then not ready.
rm -rf "$share"
run_check running
grep -q 'The Upscayl photo model was not found.' "$base/out"

# Beside KVision, with the model in that folder, stays quiet.
rm -f "$base/bin/upscayl-bin"
place_bin "$base/tree/build/upscayl-bin"
place_standard "$base/tree/build"
run_check running
if grep -q 'will not be available' "$base/out"; then
    echo "A program beside KVision still warned" >&2
    exit 1
fi

# A file that cannot be run is ignored.
chmod a-x "$base/tree/build/upscayl-bin"
run_check running
grep -q 'Upscayl was not found.' "$base/out"

# A yes that cannot download prints the manual steps and still exits 0.
cat > "$base/bin/python3" <<'EOF'
#!/bin/sh
echo python3 >> "$UPSCAYL_NET_LOG"
exit 1
EOF
chmod +x "$base/bin/python3"
: > "$UPSCAYL_NET_LOG"
rm -rf "$share" "$base/tree/build"
run_check missing yes
grep -q 'Upscayl did not install.' "$base/out"
grep -q 'The Immich picture service did not install.' "$base/out"
grep -q 'https://github.com/upscayl/upscayl-ncnn/releases' "$base/out"
grep -q 'immich-ml\[cpu\]' "$base/out"
[ ! -x "$HOME/.local/share/kvision/upscayl/upscayl-bin" ]
if ! grep -q 'curl' "$UPSCAYL_NET_LOG"; then
    echo "A yes did not try to download Upscayl" >&2
    exit 1
fi

# Nothing installed: the settings update does not download.
: > "$UPSCAYL_NET_LOG"
PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=update-tools HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'Upscayl and the picture service are not installed. Nothing was downloaded.' "$base/out"
[ ! -s "$UPSCAYL_NET_LOG" ]

# An installed Upscayl is replaced. The stub download fails, and a missing picture service stays missing.
place_bin "$share/upscayl-bin"
place_standard "$share/models"
: > "$UPSCAYL_NET_LOG"
PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=update-tools HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'Updating Upscayl.' "$base/out"
grep -q 'Upscayl did not update.' "$base/out"
if ! grep -q 'curl' "$UPSCAYL_NET_LOG"; then
    echo "An update did not try to download Upscayl" >&2
    exit 1
fi
if grep -q 'Updating the picture service.' "$base/out"; then
    echo "A missing picture service was offered an update" >&2
    exit 1
fi

# Install and update both offer the tools, and the closing note repeats the text.
awk '
    /^finish\(\)/ { in_finish = 1 }
    in_finish && /echo "\$UPSCAYL_NOTE"/ { found = 1 }
    in_finish && /^}/ { exit }
    END { exit !found }
' "$root/install.sh"
awk '
    /^finish\(\)/ { in_finish = 1 }
    in_finish && /echo "\$IMMICH_NOTE"/ { found = 1 }
    in_finish && /^}/ { exit }
    END { exit !found }
' "$root/install.sh"
awk '
    /do_update\(\)/ { in_update = 1 }
    in_update && /offer_picture_tools/ { found = 1 }
    in_update && /^}/ { exit }
    END { exit !found }
' "$root/install.sh"
grep -q 'add_menu_entry; offer_picture_tools; finish' "$root/install.sh"
grep -q 'Install the missing picture tools now?' "$root/install.sh"
grep -q 'KVISION_CHECK:-}" = "update-tools"' "$root/install.sh"
