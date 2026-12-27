#!/usr/bin/env bash
# The installer says when Upscayl, natural language picture search, or the "Other" picture
# detector is missing, offers to install the missing ones, and stays quiet when
# all three are already in place. A run that cannot ask does not download them
# and does not print the manual steps. Answering no does the same.
# Each update checks only its own tool. Settings can install one declined tool.
# A missing python3-venv package does not leave a half-made environment.
# A yes that fails prints the manual steps.
# --remove-picture-tools removes the three tools and leaves settings alone.
set -euo pipefail

root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
base=$(mktemp -d)
trap 'chmod -R u+w "$base" 2>/dev/null || true; rm -rf "$base"' EXIT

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
unset KVISION_YOLO_GPU KVISION_YOLO_LIVE KVISION_YOLO_ANSWER KVISION_YOLO_LIVE_FORCE KVISION_YOLO_MODEL_DIR || true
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

refuse_manuals() {
    grep -q 'Install them later from Settings, Detection, Picture tools.' "$base/out"
    if grep -q 'https://github.com/upscayl/upscayl-ncnn/releases' "$base/out" \
        || grep -q 'immich-ml\[cpu\]' "$base/out" \
        || grep -q 'sparrow-engine' "$base/out" \
        || grep -q 'Left for a manual install' "$base/out" \
        || grep -q 'Run ./install.sh again in a terminal' "$base/out"; then
        echo "A declined install printed picture-tool install steps" >&2
        exit 1
    fi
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

# Nothing installed, and this run cannot ask: say so, point at Settings, and do not download.
run_check
grep -q 'Upscayl and the natural language picture search are not installed' "$base/out"
grep -q 'AI search stays off.' "$base/out"
grep -q 'Detection picture enhancement will not be available' "$base/out"
grep -q 'Upscayl was not found.' "$base/out"
grep -q 'The natural language picture search is not running.' "$base/out"
grep -q 'The "Other" picture detector is not installed.' "$base/out"
grep -q 'Install it to keep pictures from being labeled "Other".' "$base/out"
grep -q 'Cameras are unaffected' "$base/out"
refuse_manuals
[ ! -s "$UPSCAYL_NET_LOG" ]
[ ! -s "$base/err" ]

# Answering no prints the same short line and no download steps.
run_check missing no
grep -q 'AI search stays off.' "$base/out"
refuse_manuals
[ ! -s "$UPSCAYL_NET_LOG" ]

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
grep -q 'mkdir -p ~/.local/share/kvision/upscayl/models' "$base/out"
grep -q 'upscayl-standard-4x.param' "$base/out"
grep -q 'immich-ml\[cpu\]' "$base/out"
grep -q '127.0.0.1' "$base/out"
grep -q 'sparrow-engine' "$base/out"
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

# The installed commits are the ones KVision asks for. Update stops. Reinstall does not.
model_rev=$(sed -n 's/^IMMICH_MODEL_REV=//p' "$base/tree/install.sh")
ml_rev=$(sed -n 's/^IMMICH_ML_REV=//p' "$base/tree/install.sh")
export PIP_LOG=$base/pip.log
write_picture_record() {
    local site=$HOME/.local/share/kvision/immich-ml/venv/lib/python3.12/site-packages
    mkdir -p "$site/immich_model-0.2.0.dist-info" "$site/immich_ml-4.0.0rc0.dist-info" \
        "$HOME/.local/share/kvision/immich-ml/venv/bin"
    cat > "$HOME/.local/share/kvision/immich-ml/venv/bin/python" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "${PIP_LOG:-/tmp/pip-log-missing}"
if [ "$1" = "-m" ] && [ "$2" = "pip" ] && [ "$3" = "--version" ]; then
    exit 0
fi
exit 1
EOF
    chmod +x "$HOME/.local/share/kvision/immich-ml/venv/bin/python"
    printf '%s\n' "{\"vcs_info\":{\"commit_id\":\"$1\",\"vcs\":\"git\"}}" \
        > "$site/immich_model-0.2.0.dist-info/direct_url.json"
    printf '%s\n' "{\"vcs_info\":{\"commit_id\":\"$2\",\"vcs\":\"git\"}}" \
        > "$site/immich_ml-4.0.0rc0.dist-info/direct_url.json"
}
write_picture_record "$model_rev" "$ml_rev"
: > "$PIP_LOG"
: > "$UPSCAYL_NET_LOG"
PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=update-picture HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'Natural language picture search is already current.' "$base/out"
if grep -q 'install' "$PIP_LOG"; then
    echo "A current picture search was downloaded again" >&2
    exit 1
fi
if [ -s "$UPSCAYL_NET_LOG" ]; then
    echo "A current picture search used the network" >&2
    exit 1
fi
write_picture_record "$model_rev" "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
: > "$PIP_LOG"
PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=update-picture HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'Updating natural language picture search.' "$base/out"
grep -q 'Natural language picture search did not update.' "$base/out"
if grep -q 'already current' "$base/out"; then
    echo "A different picture-search commit was treated as current" >&2
    exit 1
fi
grep -q 'pip install' "$PIP_LOG"
write_picture_record "$model_rev" "$ml_rev"
: > "$PIP_LOG"
PATH="$base/bin:/usr/bin:/bin" KVISION_PICTURE_FORCE=1 KVISION_CHECK=update-picture HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'Reinstalling natural language picture search.' "$base/out"
grep -q 'Natural language picture search did not update.' "$base/out"
if grep -q 'already current' "$base/out"; then
    echo "A forced reinstall stopped because the commits matched" >&2
    exit 1
fi
grep -q 'pip install' "$PIP_LOG"
unset KVISION_PICTURE_FORCE || true
PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=update-other HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'The "Other" picture detector is not installed. Nothing was downloaded.' "$base/out"
[ ! -s "$UPSCAYL_NET_LOG" ]

# An installed detector with the same package and model stops. Reinstall downloads the model again.
other_home=$HOME/.local/share/kvision/other-score
mkdir -p "$other_home/venv/bin" "$other_home/models/yolo26n"
printf 'weights\n' > "$other_home/models/yolo26n/model.onnx"
cat > "$other_home/venv/bin/python" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "${PIP_LOG:-/tmp/pip-log-missing}"
if [ "$1" = "-m" ] && [ "$2" = "pip" ]; then
    case "$3" in
        --version) exit 0 ;;
        show)
            case "$4" in
                sparrow-engine)
                    printf 'Version: 1.2.3\n'
                    exit 0
                    ;;
            esac
            exit 1
            ;;
        install) exit 0 ;;
    esac
    exit 1
fi
if [ "$1" = "-" ]; then
    printf 'model-force %s\n' "$4" >> "${PIP_LOG:-/tmp/pip-log-missing}"
    exit 0
fi
exit 1
EOF
chmod +x "$other_home/venv/bin/python"
: > "$PIP_LOG"
PATH="/usr/bin:/bin" KVISION_CHECK=update-other HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'The "Other" picture detector is already current.' "$base/out"
grep -q 'pip install' "$PIP_LOG"
grep -q 'model-force 0' "$PIP_LOG"
if grep -q 'model-force 1' "$PIP_LOG"; then
    echo "A current detector re-downloaded its model" >&2
    exit 1
fi
: > "$PIP_LOG"
PATH="/usr/bin:/bin" KVISION_OTHER_FORCE=1 KVISION_CHECK=update-other HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'Reinstalling the "Other" picture detector.' "$base/out"
grep -q 'The "Other" picture detector is updated.' "$base/out"
if grep -q 'already current' "$base/out"; then
    echo "A forced detector reinstall stopped because the model was present" >&2
    exit 1
fi
grep -q 'model-force 1' "$PIP_LOG"
unset KVISION_OTHER_FORCE || true
rm -rf "$other_home/models/yolo26n"
: > "$PIP_LOG"
PATH="/usr/bin:/bin" KVISION_CHECK=update-other HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'The "Other" picture detector is updated.' "$base/out"
if grep -q 'already current' "$base/out"; then
    echo "A missing detector model was treated as current" >&2
    exit 1
fi
rm -rf "$other_home"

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

# A recorded release and valid model files stop the Upscayl update. Reinstall downloads again.
cat > "$base/bin/curl" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$UPSCAYL_NET_LOG"
out=
prev=
for arg in "$@"; do
    if [ "$prev" = "-o" ]; then
        out=$arg
    fi
    prev=$arg
done
case "$*" in
    *--help*)
        printf '%s\n' '--no-progress-meter'
        exit 0
        ;;
    *releases/latest*)
        printf '%s\n' 'https://example.test/upscayl-2026-linux.zip' > "$out"
        exit 0
        ;;
esac
exit 1
EOF
chmod +x "$base/bin/curl"
place_ready_upscayl() {
    local dir=$share/models
    mkdir -p "$dir"
    place_bin "$share/upscayl-bin"
    dd if=/dev/zero of="$dir/upscayl-standard-4x.param" bs=1000 count=1 status=none
    dd if=/dev/zero of="$dir/upscayl-standard-4x.bin" bs=1000000 count=1 status=none
    dd if=/dev/zero of="$dir/high-fidelity-4x.param" bs=1000 count=1 status=none
    dd if=/dev/zero of="$dir/high-fidelity-4x.bin" bs=1000000 count=1 status=none
    dd if=/dev/zero of="$dir/upscayl-lite-4x.param" bs=1000 count=1 status=none
    dd if=/dev/zero of="$dir/upscayl-lite-4x.bin" bs=100000 count=1 status=none
}
place_ready_upscayl
printf '%s\n' 'https://example.test/upscayl-2026-linux.zip' > "$share/release-url"
: > "$UPSCAYL_NET_LOG"
PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=update-upscayl HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'Upscayl is already current.' "$base/out"
grep -q 'releases/latest' "$UPSCAYL_NET_LOG"
if grep -q 'resources/models' "$UPSCAYL_NET_LOG"; then
    echo "A current Upscayl downloaded a model" >&2
    exit 1
fi
if grep -q 'example.test/upscayl-2026-linux.zip' "$UPSCAYL_NET_LOG"; then
    echo "A current Upscayl downloaded the program" >&2
    exit 1
fi
printf '%s\n' 'https://example.test/old-linux.zip' > "$share/release-url"
: > "$UPSCAYL_NET_LOG"
PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=update-upscayl HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'Upscayl did not update.' "$base/out"
grep -q 'example.test/upscayl-2026-linux.zip' "$UPSCAYL_NET_LOG"
if grep -q 'resources/models' "$UPSCAYL_NET_LOG"; then
    echo "A failed program download continued into the models" >&2
    exit 1
fi
if grep -q 'already current' "$base/out"; then
    echo "A different Upscayl release was treated as current" >&2
    exit 1
fi
place_ready_upscayl
printf '%s\n' 'https://example.test/upscayl-2026-linux.zip' > "$share/release-url"
: > "$UPSCAYL_NET_LOG"
PATH="$base/bin:/usr/bin:/bin" KVISION_UPSCAYL_FORCE=1 KVISION_CHECK=update-upscayl HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'Reinstalling Upscayl.' "$base/out"
grep -q 'Upscayl did not update.' "$base/out"
grep -q 'example.test/upscayl-2026-linux.zip' "$UPSCAYL_NET_LOG"
if grep -q 'already current' "$base/out"; then
    echo "A forced Upscayl reinstall stopped because the release matched" >&2
    exit 1
fi
unset KVISION_UPSCAYL_FORCE || true
cat > "$base/bin/curl" <<'EOF'
#!/bin/sh
echo curl >> "$UPSCAYL_NET_LOG"
exit 1
EOF
chmod +x "$base/bin/curl"
rm -f "$share/release-url"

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
grep -q 'KVISION_CHECK:-}" = "remove-upscayl"' "$root/install.sh"
grep -q 'KVISION_CHECK:-}" = "remove-picture"' "$root/install.sh"
grep -q 'KVISION_CHECK:-}" = "remove-other"' "$root/install.sh"
grep -q 'KVISION_CHECK:-}" = "install-yolo"' "$root/install.sh"
grep -q 'KVISION_CHECK:-}" = "update-yolo"' "$root/install.sh"
grep -q 'KVISION_CHECK:-}" = "remove-yolo-live"' "$root/install.sh"
grep -q 'KVISION_CHECK:-}" = "yolo-live"' "$root/install.sh"
grep -q -- '--remove-upscayl) check_system; remove_upscayl_tool' "$root/install.sh"
grep -q -- '--remove-picture) check_system; remove_picture_search_tool' "$root/install.sh"
grep -q -- '--remove-other)   check_system; remove_other_tool' "$root/install.sh"
grep -q -- '--yolo-live)      check_system; install_missing_yolo_live' "$root/install.sh"
grep -q -- '--remove-yolo-live) check_system; remove_yolo_live_tool' "$root/install.sh"
grep -q 'add_menu_entry; offer_picture_tools; finish' "$root/install.sh"
if grep -q 'zenity' "$root/install.sh"; then
    echo "The installer still names a dialog program" >&2
    exit 1
fi

# Help lists one remover for each picture tool. This does not install or remove anything.
"$base/tree/install.sh" --help >"$base/out"
grep -q -- '--remove-upscayl' "$base/out"
grep -q -- '--remove-picture' "$base/out"
grep -q -- '--remove-other' "$base/out"
grep -q -- '--yolo-live' "$base/out"
grep -q -- '--remove-yolo-live' "$base/out"
if grep -q -- '--remove-picture-tools' "$base/out"; then
    echo "Help still offers to remove every picture tool at once" >&2
    exit 1
fi

# Removal uses a fake home. systemctl is a stub so the real user service is not touched.
# pgrep is a stub so a real picture service is not signaled.
cat > "$base/bin/systemctl" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$SYSTEMCTL_LOG"
exit 0
EOF
cat > "$base/bin/pgrep" <<'EOF'
#!/bin/sh
exit 0
EOF
cat > "$base/bin/zenity" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$ZENITY_LOG"
printf '%s\n' 'picture-tools-secret-do-not-log'
exit 0
EOF
chmod +x "$base/bin/systemctl" "$base/bin/pgrep" "$base/bin/zenity"
SYSTEMCTL_LOG="$base/systemctl.log"
ZENITY_LOG="$base/zenity.log"
SUDO_LOG="$base/sudo-remove.log"
export SYSTEMCTL_LOG ZENITY_LOG SUDO_LOG
: > "$SYSTEMCTL_LOG"
: > "$ZENITY_LOG"
: > "$SUDO_LOG"

cat > "$base/bin/sudo" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$SUDO_LOG"
if [ "$1" = "-S" ]; then
    IFS= read -r _pw || true
fi
for arg in "$@"; do
    case "$arg" in
        "$HOME"/.local/share/kvision/upscayl|"$HOME"/.local/share/kvision/immich-ml|"$HOME"/.local/share/kvision/other-score|"$HOME"/.cache/immich_ml)
            chmod u+w "$HOME/.local/share/kvision" 2>/dev/null || true
            rm -rf "$arg"
            ;;
    esac
done
exit 0
EOF
chmod +x "$base/bin/sudo"

run_remove() {
    local check=$1
    local mode=${2:-terminal}
    local rc=0
    : > "$base/out"
    : > "$base/err"
    if [ "$mode" = "gui-password" ]; then
        printf '%s\n' 'picture-tools-secret-do-not-log' | \
            env -u XDG_CACHE_HOME -u XDG_CONFIG_HOME -u XDG_DATA_HOME \
            PATH="$base/bin:/usr/bin:/bin" HOME="$base/home" DISPLAY=:99 \
            KVISION_REMOVE_GUI=1 KVISION_SUDO_STDIN=1 KVISION_CHECK="$check" \
            "$base/tree/install.sh" >"$base/out" 2>"$base/err" || rc=$?
    elif [ "$mode" = "gui-empty" ]; then
        printf '\n' | \
            env -u XDG_CACHE_HOME -u XDG_CONFIG_HOME -u XDG_DATA_HOME \
            PATH="$base/bin:/usr/bin:/bin" HOME="$base/home" DISPLAY=:99 \
            KVISION_REMOVE_GUI=1 KVISION_SUDO_STDIN=1 KVISION_CHECK="$check" \
            "$base/tree/install.sh" >"$base/out" 2>"$base/err" || rc=$?
    elif [ "$mode" = "gui" ]; then
        env -u XDG_CACHE_HOME -u XDG_CONFIG_HOME -u XDG_DATA_HOME \
            PATH="$base/bin:/usr/bin:/bin" HOME="$base/home" DISPLAY=:99 \
            KVISION_REMOVE_GUI=1 KVISION_CHECK="$check" \
            "$base/tree/install.sh" >"$base/out" 2>"$base/err" </dev/null || rc=$?
    else
        env -u XDG_CACHE_HOME -u XDG_CONFIG_HOME -u XDG_DATA_HOME \
            PATH="$base/bin:/usr/bin:/bin" HOME="$base/home" DISPLAY=:99 \
            KVISION_CHECK="$check" \
            "$base/tree/install.sh" >"$base/out" 2>"$base/err" </dev/null || rc=$?
    fi
    REMOVE_RC=$rc
}

no_dialog_program() {
    if [ -s "$ZENITY_LOG" ]; then
        echo "A picture-tool removal opened a dialog program" >&2
        exit 1
    fi
}

secret_hidden() {
    if grep -q 'picture-tools-secret-do-not-log' "$base/out" "$base/err" "$SUDO_LOG" "$SYSTEMCTL_LOG" "$ZENITY_LOG"; then
        echo "The picture-tool password was written to a log" >&2
        exit 1
    fi
}

settings_kept() {
    grep -q 'keep-settings' "$HOME/.config/KVision/KVision.conf"
    grep -q 'keep-model' "$HOME/.config/KVision/picture-model"
    grep -q 'keep-cache' "$HOME/.cache/huggingface/keep"
    [ -f "$HOME/.local/share/kvision/yt-dlp" ]
}

place_tools() {
    local share=$HOME/.local/share/kvision
    chmod u+w "$share" 2>/dev/null || true
    mkdir -p "$share/upscayl" "$share/immich-ml/venv/bin" "$share/other-score" \
        "$share/yolo-live/models" \
        "$HOME/.cache/immich_ml" "$HOME/.cache/huggingface" "$HOME/.config/KVision" \
        "$HOME/.config/systemd/user"
    printf 'bin\n' > "$share/upscayl/upscayl-bin"
    printf 'venv\n' > "$share/immich-ml/venv/bin/python"
    printf 'other\n' > "$share/other-score/ready"
    printf 'live\n' > "$share/yolo-live/models/yolo26n.ncnn.param"
    printf 'yt\n' > "$share/yt-dlp"
    printf 'cache\n' > "$HOME/.cache/immich_ml/x"
    printf 'keep-cache\n' > "$HOME/.cache/huggingface/keep"
    printf 'keep-settings\n' > "$HOME/.config/KVision/KVision.conf"
    printf 'keep-model\n' > "$HOME/.config/KVision/picture-model"
}

# Each tool is removed on its own. The others stay. No password, and no dialog program.
place_tools
cat > "$HOME/.config/systemd/user/kvision-picture.service" <<'EOF'
ExecStart=/tmp/nope/python -m uvicorn immich_ml.main:app --host 127.0.0.1 --port 3003
EOF
: > "$SYSTEMCTL_LOG"
: > "$ZENITY_LOG"
: > "$SUDO_LOG"
run_remove remove-upscayl
[ "$REMOVE_RC" -eq 0 ]
grep -q 'Upscayl was removed.' "$base/out"
[ ! -e "$HOME/.local/share/kvision/upscayl" ]
[ -d "$HOME/.local/share/kvision/immich-ml" ]
[ -f "$HOME/.local/share/kvision/other-score/ready" ]
[ -f "$HOME/.config/systemd/user/kvision-picture.service" ]
[ ! -s "$SYSTEMCTL_LOG" ]
[ ! -s "$SUDO_LOG" ]
no_dialog_program
settings_kept

: > "$SYSTEMCTL_LOG"
run_remove remove-picture
[ "$REMOVE_RC" -eq 0 ]
grep -q 'Natural language picture search was stopped.' "$base/out"
grep -q 'Natural language picture search was removed.' "$base/out"
grep -q 'disable --now kvision-picture.service' "$SYSTEMCTL_LOG"
[ ! -e "$HOME/.local/share/kvision/immich-ml" ]
[ ! -e "$HOME/.cache/immich_ml" ]
[ ! -e "$HOME/.config/systemd/user/kvision-picture.service" ]
[ -f "$HOME/.local/share/kvision/other-score/ready" ]
no_dialog_program
settings_kept

: > "$SYSTEMCTL_LOG"
run_remove remove-other
[ "$REMOVE_RC" -eq 0 ]
grep -q 'The "Other" picture detector was removed.' "$base/out"
[ ! -e "$HOME/.local/share/kvision/other-score" ]
[ ! -s "$SYSTEMCTL_LOG" ]
no_dialog_program
settings_kept

# A terminal that cannot ask does not open a dialog, even when a display is set.
place_tools
chmod a-w "$HOME/.local/share/kvision"
: > "$SYSTEMCTL_LOG"
: > "$ZENITY_LOG"
: > "$SUDO_LOG"
run_remove remove-upscayl terminal
[ "$REMOVE_RC" -eq 1 ]
grep -q 'Run this again in a terminal and enter the password there.' "$base/out"
grep -q 'Upscayl could not be removed.' "$base/out"
[ -d "$HOME/.local/share/kvision/upscayl" ]
[ -d "$HOME/.local/share/kvision/immich-ml" ]
[ ! -s "$SUDO_LOG" ]
no_dialog_program
settings_kept
chmod u+w "$HOME/.local/share/kvision"

# Settings asks KVision for a password. The script does not open a dialog or call sudo yet.
place_tools
chmod a-w "$HOME/.local/share/kvision"
: > "$ZENITY_LOG"
: > "$SUDO_LOG"
run_remove remove-upscayl gui
[ "$REMOVE_RC" -eq 1 ]
grep -q 'PICTURE_TOOLS_NEED_PASSWORD' "$base/out"
grep -q 'Administrator permission is needed' "$base/out"
[ -d "$HOME/.local/share/kvision/upscayl" ]
[ -d "$HOME/.local/share/kvision/immich-ml" ]
[ -f "$HOME/.local/share/kvision/other-score/ready" ]
[ ! -s "$SUDO_LOG" ]
no_dialog_program
chmod u+w "$HOME/.local/share/kvision"

# The password from the Settings dialog removes only the tool that was chosen.
place_tools
chmod a-w "$HOME/.local/share/kvision"
: > "$ZENITY_LOG"
: > "$SUDO_LOG"
run_remove remove-upscayl gui-password
[ "$REMOVE_RC" -eq 0 ]
grep -q 'Upscayl was removed.' "$base/out"
grep -q -- '-S' "$SUDO_LOG"
grep -q '/upscayl' "$SUDO_LOG"
if grep -q 'immich-ml' "$SUDO_LOG" || grep -q 'other-score' "$SUDO_LOG"; then
    echo "Removing Upscayl also asked to remove another tool" >&2
    exit 1
fi
[ ! -e "$HOME/.local/share/kvision/upscayl" ]
[ -d "$HOME/.local/share/kvision/immich-ml" ]
[ -f "$HOME/.local/share/kvision/other-score/ready" ]
no_dialog_program
secret_hidden
settings_kept
chmod u+w "$HOME/.local/share/kvision"

# An empty password does not call sudo.
place_tools
chmod a-w "$HOME/.local/share/kvision"
: > "$SUDO_LOG"
: > "$ZENITY_LOG"
run_remove remove-other gui-empty
[ "$REMOVE_RC" -eq 1 ]
grep -q 'The password was not entered.' "$base/out"
[ -d "$HOME/.local/share/kvision/other-score" ]
[ -d "$HOME/.local/share/kvision/upscayl" ]
[ ! -s "$SUDO_LOG" ]
no_dialog_program
chmod u+w "$HOME/.local/share/kvision"

# A service unit that is not KVision's is left alone when picture search is removed.
place_tools
printf 'Description=Something else\n' > "$HOME/.config/systemd/user/kvision-picture.service"
: > "$SYSTEMCTL_LOG"
: > "$ZENITY_LOG"
: > "$SUDO_LOG"
run_remove remove-picture
[ "$REMOVE_RC" -eq 0 ]
[ ! -s "$SYSTEMCTL_LOG" ]
grep -q 'Something else' "$HOME/.config/systemd/user/kvision-picture.service"
[ ! -e "$HOME/.local/share/kvision/immich-ml" ]
[ -d "$HOME/.local/share/kvision/upscayl" ]
[ -f "$HOME/.local/share/kvision/other-score/ready" ]
no_dialog_program
settings_kept

# A link that points outside the picture-tool folder is not removed.
place_tools
rm -rf "$HOME/.local/share/kvision/upscayl"
ln -s "$HOME/.config/KVision" "$HOME/.local/share/kvision/upscayl"
: > "$SUDO_LOG"
: > "$ZENITY_LOG"
run_remove remove-upscayl
[ "$REMOVE_RC" -eq 1 ]
grep -q 'Refusing to remove' "$base/out"
grep -q 'Upscayl could not be removed.' "$base/out"
[ -L "$HOME/.local/share/kvision/upscayl" ]
[ -d "$HOME/.local/share/kvision/immich-ml" ]
settings_kept
[ ! -s "$SUDO_LOG" ]
no_dialog_program
rm -f "$HOME/.local/share/kvision/upscayl"

# A missing tool stays missing, and the others are not touched.
rm -rf "$HOME/.local/share/kvision/upscayl"
run_remove remove-upscayl
[ "$REMOVE_RC" -eq 0 ]
grep -q 'Upscayl is not installed.' "$base/out"
[ -d "$HOME/.local/share/kvision/immich-ml" ]
[ -f "$HOME/.local/share/kvision/other-score/ready" ]
settings_kept

# Downloads hide curl's progress meter. A missing file still prints the error.
grep -q 'curl --no-progress-meter' "$root/install.sh"
if grep -n 'curl -fL' "$root/install.sh"; then
    echo "A download still calls curl without hiding the meter" >&2
    exit 1
fi
if [ -x /usr/bin/curl ]; then
    quiet=$(LC_ALL=C /usr/bin/curl --no-progress-meter -fL -o /dev/null "file://$base/no-such-meter" 2>&1 || true)
    case "$quiet" in
        *'% Total'*) echo "curl --no-progress-meter still printed the meter" >&2; exit 1 ;;
    esac
    case "$quiet" in
        *"Couldn't open file"*) ;;
        *) echo "a failed quiet curl hid the error" >&2; exit 1 ;;
    esac
fi

# Live boxes are a separate question. No discrete card is not asked. A no leaves the folder out.
PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=yolo-live KVISION_YOLO_GPU=none HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
if grep -q 'Install YOLO26n live boxes now?' "$base/out"; then
    echo "A computer with no discrete card was asked about live boxes" >&2
    exit 1
fi
rm -rf "$HOME/.local/share/kvision/yolo-live"
PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=yolo-live KVISION_YOLO_GPU=discrete \
    KVISION_YOLO_LIVE=missing HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err" </dev/null
grep -q 'The right-click YOLO26n Boxes row stays off.' "$base/out"
if grep -q 'ncnn==' "$base/out"; then
    echo "A declined live-box install printed the manual steps" >&2
    exit 1
fi
if [ -e "$HOME/.local/share/kvision/yolo-live" ]; then
    echo "A declined live-box install created the folder" >&2
    exit 1
fi
PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=yolo-live KVISION_YOLO_GPU=discrete \
    KVISION_YOLO_LIVE=ready HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
if grep -q 'Install YOLO26n live boxes now?' "$base/out"; then
    echo "Installed live boxes were offered again" >&2
    exit 1
fi
PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=install-yolo KVISION_YOLO_LIVE=ready HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'YOLO26n live boxes are already installed.' "$base/out"
rm -rf "$HOME/.local/share/kvision/yolo-live"
PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=update-yolo HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'YOLO26n live boxes are not installed. Nothing was downloaded.' "$base/out"

# The stub Python records pip and stands in for the virtual environment.
cat > "$base/bin/python3" << 'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$PIP_LOG"
if [ "$1" = "-m" ] && [ "$2" = "venv" ]; then
    dest=
    for arg in "$@"; do
        dest=$arg
    done
    mkdir -p "$dest/bin"
    cat > "$dest/bin/python" << 'PY'
#!/bin/sh
printf '%s\n' "$*" >> "$PIP_LOG"
if [ "$1" = "-m" ] && [ "$2" = "pip" ]; then
    case "$3" in
        --version) exit 0 ;;
        show)
            case "$4" in
                ncnn) printf 'Version: 1.0.20261020\n'; exit 0 ;;
                pillow) printf 'Version: 13.0.0\n'; exit 0 ;;
                numpy) printf 'Version: 2.5.5\n'; exit 0 ;;
            esac
            exit 1
            ;;
        install) exit 0 ;;
    esac
fi
exit 1
PY
    chmod +x "$dest/bin/python"
    exit 0
fi
exit 0
EOF
chmod +x "$base/bin/python3"
: > "$PIP_LOG"
PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=install-yolo \
    KVISION_YOLO_MODEL_DIR="$root/tools/yolo-live-model" HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'YOLO26n live boxes are installed.' "$base/out"
grep -q 'ncnn==1.0.20261020' "$PIP_LOG"
[ -x "$HOME/.local/share/kvision/yolo-live/venv/bin/python" ]
param_sum=$(sha256sum "$HOME/.local/share/kvision/yolo-live/models/yolo26n.ncnn.param" | awk 'NR == 1 { print $1 }')
bin_sum=$(sha256sum "$HOME/.local/share/kvision/yolo-live/models/yolo26n.ncnn.bin" | awk 'NR == 1 { print $1 }')
[ "$param_sum" = "7b48742b87cb21f4c1281535f622cdba20ecc348e3c8f85cf11a49f35a5dc289" ]
[ "$bin_sum" = "6a024c653147ba0e755cc2bf111ffc3e0d7df18500bea41d7f6044b11070b20c" ]
grep -q 'yolo26n' "$HOME/.local/share/kvision/yolo-live/ready"
if [ -d "$HOME/.local/share/kvision/other-score/venv" ]; then
    echo "Installing live boxes also built the Other detector" >&2
    exit 1
fi
: > "$PIP_LOG"
PATH="$base/bin:/usr/bin:/bin" KVISION_CHECK=update-yolo \
    KVISION_YOLO_MODEL_DIR="$root/tools/yolo-live-model" HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'YOLO26n live boxes are already current.' "$base/out"
bad=$base/bad-model
mkdir -p "$bad"
printf 'nope\n' > "$bad/yolo26n.ncnn.param"
printf 'nope\n' > "$bad/yolo26n.ncnn.bin"
kept=$(sha256sum "$HOME/.local/share/kvision/yolo-live/models/yolo26n.ncnn.bin" | awk 'NR == 1 { print $1 }')
PATH="$base/bin:/usr/bin:/bin" KVISION_YOLO_LIVE_FORCE=1 KVISION_CHECK=update-yolo \
    KVISION_YOLO_MODEL_DIR="$bad" HOME="$base/home" \
    "$base/tree/install.sh" >"$base/out" 2>"$base/err"
grep -q 'The YOLO26n live model in this folder did not match.' "$base/out"
grep -q 'YOLO26n live boxes did not update.' "$base/out"
now=$(sha256sum "$HOME/.local/share/kvision/yolo-live/models/yolo26n.ncnn.bin" | awk 'NR == 1 { print $1 }')
[ "$now" = "$kept" ]
unset KVISION_YOLO_LIVE_FORCE || true

# Removing live boxes leaves the other tools.
place_tools
run_remove remove-other
[ "$REMOVE_RC" -eq 0 ]
[ -f "$HOME/.local/share/kvision/yolo-live/models/yolo26n.ncnn.param" ]
place_tools
run_remove remove-yolo-live
[ "$REMOVE_RC" -eq 0 ]
grep -q 'YOLO26n live boxes were removed.' "$base/out"
[ ! -e "$HOME/.local/share/kvision/yolo-live" ]
[ -f "$HOME/.local/share/kvision/other-score/ready" ]
[ -d "$HOME/.local/share/kvision/upscayl" ]
[ -d "$HOME/.local/share/kvision/immich-ml" ]
settings_kept
