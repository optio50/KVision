#!/usr/bin/env bash
# The installer says when Upscayl, natural language picture search, or the "Other" picture
# detector is missing, offers to install the missing ones, and stays quiet when
# all three are already in place. A run that cannot ask does not download them.
# Each update checks only its own tool. Settings can install one declined tool.
# A missing python3-venv package does not leave a half-made environment.
# A yes that fails prints the manual steps.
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
    local other=${3:-missing}
    # The stub curl and wget come first. dirname and readlink stay available.
    PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=upscayl KVISION_PICTURE_SERVICE="$picture" \
        KVISION_OTHER_SCORE="$other" KVISION_INSTALL_EXTRAS="$extras" \
        "$base/tree/install.sh" >"$base/out" 2>"$base/err"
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
grep -q 'Upscayl and the natural language picture search are not installed' "$base/out"
grep -q 'Run ./install.sh again in a terminal and answer yes to install them.' "$base/out"
grep -q 'Detection picture enhancement will not be available' "$base/out"
grep -q 'Upscayl was not found.' "$base/out"
grep -q 'The natural language picture search is not running.' "$base/out"
grep -q 'The "Other" picture detector is not installed.' "$base/out"
grep -q 'Install it to keep pictures from being labeled "Other".' "$base/out"
grep -q 'https://github.com/upscayl/upscayl-ncnn/releases' "$base/out"
grep -q 'mkdir -p ~/.local/share/kvision/upscayl/models' "$base/out"
grep -q 'upscayl-standard-4x.param' "$base/out"
grep -q 'immich-ml\[cpu\]' "$base/out"
grep -q '127.0.0.1' "$base/out"
grep -q 'Cameras are unaffected' "$base/out"
[ ! -s "$UPSCAYL_NET_LOG" ]
[ ! -s "$base/err" ]

# The program without the Standard model still warns. Natural language picture search is present.
share="$HOME/.local/share/kvision/upscayl"
place_bin "$share/upscayl-bin"
run_check running
grep -q 'Detection picture enhancement will not be available' "$base/out"
grep -q 'The Upscayl photo model was not found.' "$base/out"
if grep -q 'Upscayl was not found.' "$base/out"; then
    echo "A program with no model was reported as missing" >&2
    exit 1
fi
if grep -q 'natural language picture search are not installed' "$base/out"; then
    echo "A missing model was reported as missing natural language picture search" >&2
    exit 1
fi

# The program and the Standard model stay quiet when natural language picture search is running.
# A saved picture model is kept without a question.
place_standard "$share/models"
mkdir -p "$HOME/.config/KVision"
printf '%s\n' 'ViT-B-16-SigLIP2__webli' > "$HOME/.config/KVision/picture-model"
run_check running "" ready
if grep -q 'will not be available' "$base/out"; then
    echo "An installed Upscayl still warned" >&2
    exit 1
fi
[ ! -s "$base/out" ]

# Upscayl is ready and natural language picture search is missing.
run_check missing
grep -q 'The natural language picture search is not installed' "$base/out"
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
grep -q 'The natural language picture search did not install.' "$base/out"
grep -q 'https://github.com/upscayl/upscayl-ncnn/releases' "$base/out"
grep -q 'immich-ml\[cpu\]' "$base/out"
[ ! -x "$HOME/.local/share/kvision/upscayl/upscayl-bin" ]
if ! grep -q 'curl' "$UPSCAYL_NET_LOG"; then
    echo "A yes did not try to download Upscayl" >&2
    exit 1
fi

# Nothing installed: each settings update does not download, and does not mention the others.
: > "$UPSCAYL_NET_LOG"
PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=update-upscayl HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'Upscayl is not installed. Nothing was downloaded.' "$base/out"
if grep -q 'natural language picture search' "$base/out"; then
    echo "An Upscayl update mentioned natural language picture search" >&2
    exit 1
fi
PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=update-picture HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'Natural language picture search is not installed. Nothing was downloaded.' "$base/out"
if grep -q 'Upscayl' "$base/out"; then
    echo "A natural language picture search update mentioned Upscayl" >&2
    exit 1
fi
PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=update-other HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'The "Other" picture detector is not installed. Nothing was downloaded.' "$base/out"
[ ! -s "$UPSCAYL_NET_LOG" ]

# An installed Upscayl is replaced. The stub download fails, and the other tools are not mentioned.
place_bin "$share/upscayl-bin"
place_standard "$share/models"
: > "$UPSCAYL_NET_LOG"
PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=update-upscayl HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'Updating Upscayl.' "$base/out"
grep -q 'Upscayl did not update.' "$base/out"
if ! grep -q 'curl' "$UPSCAYL_NET_LOG"; then
    echo "An update did not try to download Upscayl" >&2
    exit 1
fi
if grep -q 'Updating natural language picture search.' "$base/out"; then
    echo "A missing natural language picture search was offered an update" >&2
    exit 1
fi
if grep -q 'Updating the "Other" picture detector.' "$base/out"; then
    echo "A missing detector was offered an update" >&2
    exit 1
fi

# Debian can have Python without the python3-venv package. Creating an
# environment then fails and leaves a half-made folder. Settings cannot ask
# for a password, so the install must stop, name the package, and leave no folder.
cat > "$base/bin/python3" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$VENV_LOG"
if [ "$1" = "-c" ]; then
    case "$2" in
        *ensurepip*)
            if [ "${ENSURE_OK:-}" = 1 ]; then
                exit 0
            fi
            exit 1
            ;;
        *python%d*)
            printf 'python3.12-venv\n'
            exit 0
            ;;
        *version_info*)
            exit 0
            ;;
    esac
    exit 1
fi
if [ "$1" = "-m" ] && [ "$2" = "venv" ]; then
    echo "The virtual environment was not created successfully because ensurepip is not available." >&2
    echo "    apt install python3.12-venv" >&2
    dest=$4
    mkdir -p "$dest/bin"
    printf '#!/bin/sh\nexit 1\n' > "$dest/bin/python"
    chmod +x "$dest/bin/python"
    exit 1
fi
exit 1
EOF
chmod +x "$base/bin/python3"
cat > "$base/bin/sudo" <<'EOF'
#!/bin/sh
printf 'sudo %s\n' "$*" >> "$VENV_LOG"
if [ "${SUDO_MODE:-fail}" = "ok" ]; then
    exit 0
fi
echo "sudo: a password is required" >&2
exit 1
EOF
chmod +x "$base/bin/sudo"
VENV_LOG="$base/venv.log"
export VENV_LOG
other_venv="$HOME/.local/share/kvision/other-score/venv"
picture_venv="$HOME/.local/share/kvision/immich-ml/venv"
SUDO_MODE=fail
ENSURE_OK=
run_install() {
    local check=$1
    shift
    : > "$VENV_LOG"
    env PATH="$base/bin:/usr/bin:/bin" HOME="$base/home" KVISION_CHECK="$check" \
        SUDO_MODE="$SUDO_MODE" ENSURE_OK="$ENSURE_OK" \
        "$@" "$base/tree/install.sh" >"$base/out" 2>"$base/err"
}

rm -rf "$HOME/.local/share/kvision/other-score" "$HOME/.local/share/kvision/immich-ml"
run_install install-other
grep -q 'The Python virtual environment is not installed.' "$base/out"
grep -q 'The python3-venv package is needed.' "$base/out"
grep -q 'This Python asks for the python3.12-venv package.' "$base/out"
grep -q 'This install cannot ask for your password.' "$base/out"
grep -q 'sudo apt install python3-venv' "$base/out"
grep -q 'Then press Install again.' "$base/out"
grep -q 'Install it to keep pictures from being labeled "Other".' "$base/out"
grep -q 'sudo -n true' "$VENV_LOG"
if grep -q -- '-m venv' "$VENV_LOG"; then
    echo "A missing virtual environment still tried to create one" >&2
    exit 1
fi
if [ -e "$other_venv" ]; then
    echo "A failed detector install left a Python environment" >&2
    exit 1
fi
if grep -q 'Installing Upscayl' "$base/out"; then
    echo "Installing the detector also started Upscayl" >&2
    exit 1
fi
if grep -q 'Installing natural language picture search' "$base/out"; then
    echo "Installing the detector also started natural language picture search" >&2
    exit 1
fi

mkdir -p "$other_venv/bin"
printf '#!/bin/sh\nexit 1\n' > "$other_venv/bin/python"
chmod +x "$other_venv/bin/python"
run_install install-other
grep -q 'A previous attempt left a half-made Python environment. It was removed.' "$base/out"
if [ -e "$other_venv" ]; then
    echo "The half-made detector environment was left in place" >&2
    exit 1
fi
if grep -q -- '-m venv' "$VENV_LOG"; then
    echo "Replacing a half-made environment created another one" >&2
    exit 1
fi

SUDO_MODE=ok
run_install install-other
grep -q 'The python3-venv package is still missing, so the environment was not created.' "$base/out"
if grep -q -- '-m venv' "$VENV_LOG"; then
    echo "A package that did not provide ensurepip still created an environment" >&2
    exit 1
fi
if [ -e "$other_venv" ]; then
    echo "A still-missing package left a Python environment" >&2
    exit 1
fi

ENSURE_OK=1
SUDO_MODE=fail
run_install install-other
grep -q -- '-m venv' "$VENV_LOG"
grep -q 'The half-made folder was removed.' "$base/out"
if [ -e "$other_venv" ]; then
    echo "A failed python3 -m venv left the half-made folder" >&2
    exit 1
fi
ENSURE_OK=

SUDO_MODE=fail
run_install install-picture
grep -q 'This install cannot ask for your password.' "$base/out"
grep -q 'The natural language picture search did not install.' "$base/out"
if [ -e "$picture_venv" ]; then
    echo "A failed picture-service install left a Python environment" >&2
    exit 1
fi
if grep -q 'Installing Upscayl' "$base/out" || grep -q 'Installing the "Other" picture detector' "$base/out"; then
    echo "Installing natural language picture search started another tool" >&2
    exit 1
fi

mkdir -p "$other_venv/bin"
printf '#!/bin/sh\nexit 1\n' > "$other_venv/bin/python"
chmod +x "$other_venv/bin/python"
run_install update-other
grep -q 'The "Other" picture detector is not installed. Nothing was downloaded.' "$base/out"
grep -q 'It was removed.' "$base/out"
if grep -q 'sudo ' "$VENV_LOG"; then
    echo "An update of a missing detector tried to install a package" >&2
    exit 1
fi
if [ -e "$other_venv" ]; then
    echo "An update left the half-made detector environment" >&2
    exit 1
fi

rm -rf "$HOME/.local/share/kvision/upscayl" "$base/tree/build"
run_install install-upscayl
grep -q 'Upscayl did not install.' "$base/out"
if grep -q 'python3-venv' "$base/out"; then
    echo "An Upscayl install asked for the Python virtual environment" >&2
    exit 1
fi

run_install install-other KVISION_OTHER_SCORE=ready
grep -q 'The "Other" picture detector is already installed.' "$base/out"
if [ -s "$VENV_LOG" ]; then
    echo "An installed detector was installed again" >&2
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
grep -q 'KVISION_CHECK:-}" = "update-upscayl"' "$root/install.sh"
grep -q 'KVISION_CHECK:-}" = "update-picture"' "$root/install.sh"
grep -q 'KVISION_CHECK:-}" = "update-other"' "$root/install.sh"
grep -q 'KVISION_CHECK:-}" = "install-upscayl"' "$root/install.sh"
grep -q 'KVISION_CHECK:-}" = "install-picture"' "$root/install.sh"
grep -q 'KVISION_CHECK:-}" = "install-other"' "$root/install.sh"
grep -q 'sudo -n true' "$root/install.sh"
grep -q 'The half-made folder was removed.' "$root/install.sh"
grep -q 'Install it to keep pictures from being labeled "Other".' "$root/install.sh"
