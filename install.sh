#!/usr/bin/env bash
# KVision installer for Debian, Ubuntu and Linux Mint.
#
#   ./install.sh              install dependencies, build, add yt-dlp for YouTube, add a menu entry
#   ./install.sh --update     pull the latest version, start this script again if it changed, rebuild, update KVision's yt-dlp, refresh the menu entry, restart the background logger
#   Settings, Update KVision  does that update, and switches to master. The output stays on that screen.
#   ./install.sh --uninstall  remove the menu entry, KVision's yt-dlp, and the build (keeps this folder and your settings)
#   ./install.sh --remove-upscayl   remove Upscayl only (keeps KVision, settings, saved pictures, and the other tools)
#   ./install.sh --remove-picture  remove natural language picture search only
#   ./install.sh --remove-other    remove the "Other" picture detector only
#   ./install.sh --yolo-live      install YOLO26n live boxes without rebuilding
#   ./install.sh --remove-yolo-live  remove YOLO26n live boxes only
#   ./install.sh --no-youtube skip the yt-dlp download (can be combined with --update)
#
# Installing packages uses sudo. KVision itself is installed for the current user.
# Removing a picture-tool file this user cannot delete also uses sudo. From a
# terminal, the password is typed at the prompt. Settings asks in a dialog.
# A yt-dlp you already have is left alone. The download is the official standalone
# binary in ~/.local/share/kvision/. If that download fails, KVision still installs.
# The mpv library is only for YouTube in Watch TV. If it cannot be installed,
# KVision still installs and says so. Cameras are unaffected.
# An NVIDIA card is only reported. The proprietary driver and nvidia-vaapi-driver
# are not installed. Intel and AMD need nothing from this check.
# After KVision is installed, Upscayl, the natural language picture search, and the
# "Other" picture detector are offered when they are missing. The detector is
# offered so pictures are not left labeled "Other". Answering yes installs the
# missing ones. A no, or a run that cannot ask, leaves them out and says to
# install them later from Settings, Detection, Picture tools. A failed install
# prints the manual steps. Cameras still install. The graphics driver is not installed.
# Settings updates each installed tool on its own, and removes each one on its own.
# A missing tool stays missing until Settings installs that one tool.
# An update does not install a missing tool. A removal does not remove the other tools.
# YOLO26n live boxes are another picture tool. When a discrete AMD or NVIDIA
# card is present and the live model is missing, the installer asks. No card
# skips the question and does not install them. Answering yes installs the
# Vulkan runner and the model. Answering no leaves them out, and the right-click
# YOLO26n Boxes row stays off. Settings, Detection, Picture tools can install,
# update, or remove them later, one tool at a time. ./install.sh --yolo-live
# installs them without rebuilding. ./install.sh --remove-yolo-live removes only
# that tool. The card holds the model only while the boxes are on. Closing
# KVision lets it go. Turning every camera off lets it go after a few seconds.
# No CUDA build and no ROCm are installed.
# Hold to talk keeps the tile audible with libwebrtc-audio-processing.
# The runtime library and the development package are both installed.
# If that library is missing, the tile is silenced while you talk.
# Natural language picture search and the detector need python3-venv. On Debian, Python can
# be installed while that package is not, and a failed attempt leaves a half-made
# folder. The installer installs the package, or prints the command when it
# cannot ask for a password, and removes a half-made folder.
# When natural language picture search is installed, the installer reads the published
# English model test and asks which model to download. Enter takes the
# recommended model. The name is kept on a later update. At the end it says
# to index the saved pictures from Settings, Detection, Picture tools.
set -euo pipefail

ROOT=$(CDPATH= cd -- "$(dirname -- "$(readlink -f "$0")")" && pwd)
DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}
DESKTOP_FILE=$DATA_HOME/applications/kvision.desktop
ICON_FILE=$DATA_HOME/icons/hicolor/256x256/apps/kvision.png
LOG=$ROOT/install.log
# YouTube Watch TV needs yt-dlp. The apt package is often too old to update itself,
# so this copy is the official standalone binary and the only one --update refreshes.
YTDLP_DIR=$DATA_HOME/kvision
YTDLP_BIN=$YTDLP_DIR/yt-dlp
NO_YOUTUBE=0
# Printed again at the end when YouTube's library could not be installed.
YOUTUBE_PLAYER_NOTE=
# Printed again at the end when an NVIDIA card has no VA-API package.
NVIDIA_VAAPI_NOTE=
# Printed again at the end when Upscayl, natural language picture search, or the detector was left out.
UPSCAYL_NOTE=
IMMICH_NOTE=
OTHER_NOTE=
# Printed at the end when a picture model was chosen.
PICTURE_MODEL_NOTE=
PICTURE_INDEX_NOTE=
# Built-in model when the published test cannot be read.
PICTURE_MODEL_FALLBACK=ViT-B-16-SigLIP2__webli
PICTURE_MODEL_PAGE=https://docs.immich.app/features/searching/
# Natural language picture search KVision was tried with. The CPU extra avoids a graphics build.
IMMICH_ML_REV=a88c60d46e8140536407656fd89468d0e66c9266
IMMICH_MODEL_REV=0de5234e6cc35ebc24edf6251e151df784559cb9
UPSCAYL_HOME=$HOME/.local/share/kvision/upscayl
IMMICH_HOME=$HOME/.local/share/kvision/immich-ml
IMMICH_VENV=$IMMICH_HOME/venv
OTHER_HOME=$HOME/.local/share/kvision/other-score
OTHER_VENV=$OTHER_HOME/venv
OTHER_MODEL=yolo26n
YOLO_LIVE_HOME=$HOME/.local/share/kvision/yolo-live
YOLO_LIVE_VENV=$YOLO_LIVE_HOME/venv
YOLO_LIVE_MODEL=$ROOT/tools/yolo-live-model
YOLO_LIVE_PARAM_SHA=7b48742b87cb21f4c1281535f622cdba20ecc348e3c8f85cf11a49f35a5dc289
YOLO_LIVE_BIN_SHA=6a024c653147ba0e755cc2bf111ffc3e0d7df18500bea41d7f6044b11070b20c
YOLO_LIVE_NOTE=
PICTURE_UNIT=$HOME/.config/systemd/user/kvision-picture.service

PACKAGES=(
    build-essential cmake git pkg-config
    qtbase5-dev qtdeclarative5-dev qtmultimedia5-dev qtquickcontrols2-5-dev
    qttools5-dev libqt5svg5-dev libgtest-dev
    qml-module-qtquick-controls2 qml-module-qtquick-layouts
    qml-module-qtquick-window2 qml-module-qtquick-dialogs
    qml-module-qt-labs-settings qml-module-qt-labs-platform
    qml-module-qt-labs-folderlistmodel qml-module-qtmultimedia
    qml-module-qtgraphicaleffects libqt5multimedia5-plugins qtwayland5
    ffmpeg libavcodec-dev libavformat-dev libavutil-dev libswscale-dev
    libswresample-dev libavdevice-dev libva-dev libgl-dev libglx-dev libx11-dev
    python3-venv
    # Hold to talk keeps the tile audible. The library is used at run time; the -dev package is needed to build.
    libwebrtc-audio-processing1 libwebrtc-audio-processing-dev
)

# YouTube in Watch TV. Kept off the required list so a failure here cannot
# roll back the camera packages or stop the install.
WATCH_TV_PACKAGES=(libmpv-dev)

say()  { printf '\n\033[1;36m==> %s\033[0m\n' "$*"; }
fail() { printf '\n\033[1;31mError:\033[0m %s\n' "$*" >&2; exit 1; }

usage() {
    awk 'NR == 1 { next } /^#/ { sub(/^# ?/, ""); print; next } { exit }' "$0"
}

check_system() {
    [ "$(id -u)" -ne 0 ] || fail "Do not run this as root. Run it as your normal user; it asks for your password only when it installs packages."
    [ -f "$ROOT/CMakeLists.txt" ] && [ -d "$ROOT/src" ] || fail "Run this script from inside the KVision folder."
    command -v apt-get >/dev/null 2>&1 || fail "This installer supports Debian, Ubuntu and Linux Mint (it needs apt). On another distribution, install the Qt 5 and FFmpeg development packages yourself and run ./kvision (see README.md)."
}

# A terminal uses sudo's own prompt. Settings sets KVISION_UPDATE_GUI.
# The password is read once. It is not an argument and it is not printed.
# Without one, Settings is told to ask, and this script stops before apt waits.
GUI_SUDO_PASS=
GUI_SUDO_PASS_READ=0

clear_gui_pass() {
    GUI_SUDO_PASS=
    GUI_SUDO_PASS_READ=0
}

gui_sudo() {
    if [ "${KVISION_UPDATE_GUI:-}" != 1 ]; then
        sudo "$@"
        return
    fi
    if sudo -n true 2>/dev/null; then
        sudo -n "$@"
        return
    fi
    if [ "${KVISION_SUDO_STDIN:-}" != 1 ]; then
        echo "KVISION_NEEDS_PASSWORD"
        exit 2
    fi
    if [ "$GUI_SUDO_PASS_READ" -eq 0 ]; then
        GUI_SUDO_PASS_READ=1
        IFS= read -r GUI_SUDO_PASS || true
    fi
    if [ -z "${GUI_SUDO_PASS:-}" ]; then
        echo "The password was not entered."
        clear_gui_pass
        return 1
    fi
    local rc=0
    printf '%s\n' "$GUI_SUDO_PASS" | sudo -S -p '' -- "$@" || rc=$?
    return "$rc"
}

install_dependencies() {
    local missing=() p
    for p in "${PACKAGES[@]}"; do
        dpkg-query -W -f='${db:Status-Status}' "$p" 2>/dev/null | grep -qx installed || missing+=("$p")
    done
    if [ "${#missing[@]}" -eq 0 ]; then
        say "All required packages are already installed"
        install_watch_tv_library
        return
    fi
    say "Installing ${#missing[@]} missing packages (your password is needed once)"
    gui_sudo apt-get update || { clear_gui_pass; fail "Package installation failed. Check your internet connection and that the 'universe' repository is enabled (sudo add-apt-repository universe), then run ./install.sh again."; }
    gui_sudo apt-get install -y "${missing[@]}" || { clear_gui_pass; fail "Package installation failed. Check your internet connection and that the 'universe' repository is enabled (sudo add-apt-repository universe), then run ./install.sh again."; }
    install_watch_tv_library
}

# The camera packages are already installed. This library is only the YouTube
# player. A failure is reported and the install continues.
install_watch_tv_library() {
    local missing=() p
    for p in "${WATCH_TV_PACKAGES[@]}"; do
        [ -n "$p" ] || continue
        dpkg-query -W -f='${db:Status-Status}' "$p" 2>/dev/null | grep -qx installed || missing+=("$p")
    done
    if [ "${#missing[@]}" -gt 0 ]; then
        say "Installing YouTube support for Watch TV"
        if ! gui_sudo apt-get install -y "${missing[@]}"; then
            clear_gui_pass
            YOUTUBE_PLAYER_NOTE="YouTube in Watch TV was left out. The mpv library did not install. KVision is installed. Cameras are unaffected."
            echo "$YOUTUBE_PLAYER_NOTE"
            return 0
        fi
    fi
    clear_gui_pass
    if ! command -v pkg-config >/dev/null 2>&1 || ! pkg-config --exists mpv; then
        YOUTUBE_PLAYER_NOTE="YouTube in Watch TV was left out. The mpv library was not found. KVision is installed. Cameras are unaffected."
        echo "$YOUTUBE_PLAYER_NOTE"
    fi
}

build() {
    say "Building KVision. This takes a few minutes the first time; please wait"
    # Settings asks to see the build as it runs. A terminal keeps the quiet log.
    if [ "${KVISION_SHOW_BUILD:-}" = 1 ]; then
        {
            cmake -S "$ROOT" -B "$ROOT/build" -DCMAKE_BUILD_TYPE=Release
            cmake --build "$ROOT/build" -j"$(nproc)"
        } 2>&1 | tee "$LOG" || fail "The build failed. The full log is in $LOG"
    else
        {
            cmake -S "$ROOT" -B "$ROOT/build" -DCMAKE_BUILD_TYPE=Release
            cmake --build "$ROOT/build" -j"$(nproc)"
        } >"$LOG" 2>&1 || {
            tail -n 25 "$LOG" >&2
            fail "The build failed. The full log is in $LOG"
        }
    fi
    [ -x "$ROOT/build/kvision" ] || fail "The build finished but the program was not created. See $LOG"
}

add_menu_entry() {
    say "Adding KVision to your applications menu"
    mkdir -p "$(dirname "$DESKTOP_FILE")" "$(dirname "$ICON_FILE")"
    cp "$ROOT/images/256.png" "$ICON_FILE"
    cat >"$DESKTOP_FILE" <<EOF
[Desktop Entry]
Type=Application
Name=KVision
GenericName=Video streams viewer
Comment=Live Hikvision and RTSP camera walls, playback and PTZ
Icon=kvision
Exec="$ROOT/kvision"
Path=$ROOT
Terminal=false
Categories=AudioVideo;Video;Viewer;
Keywords=cctv;camera;hikvision;nvr;viewer;
StartupWMClass=kvision
EOF
    command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$(dirname "$DESKTOP_FILE")" 2>/dev/null || true
    command -v gtk-update-icon-cache >/dev/null 2>&1 && gtk-update-icon-cache -q -t "$DATA_HOME/icons/hicolor" 2>/dev/null || true
}

# Official release names. armv7l publishes a zip only, so it is left for the user to install.
ytdlp_asset_name() {
    case "$(uname -m)" in
        x86_64) printf '%s\n' yt-dlp_linux ;;
        aarch64|arm64) printf '%s\n' yt-dlp_linux_aarch64 ;;
        *) return 1 ;;
    esac
}

# Curl 8 prints the progress meter even when the output is not a terminal.
# The meter uses carriage returns, which the Picture tools result wraps into
# broken columns. Errors, including a retry after HTTP 503, stay visible.
curl_get() {
    if [ -z "${KVISION_CURL_NO_METER:-}" ]; then
        if curl --help all 2>/dev/null | grep -q -- '--no-progress-meter'; then
            KVISION_CURL_NO_METER=1
        else
            KVISION_CURL_NO_METER=0
        fi
    fi
    if [ "$KVISION_CURL_NO_METER" = 1 ]; then
        curl --no-progress-meter "$@"
    else
        curl -sS "$@"
    fi
}

fetch_url() {
    local url=$1 dest=$2
    if command -v curl >/dev/null 2>&1; then
        curl_get -fL --retry 3 --retry-delay 2 --connect-timeout 20 -o "$dest" "$url"
    else
        wget -q -O "$dest" "$url"
    fi
}

# Download into a temp file, check it against the release's SHA-256 list, then
# move it into place. A failed check never leaves a half-written program behind.
download_ytdlp() {
    local asset tmp url expected actual
    if ! asset=$(ytdlp_asset_name); then
        echo "This processor ($(uname -m)) has no standalone yt-dlp build KVision can install."
        return 1
    fi
    if ! command -v curl >/dev/null 2>&1 && ! command -v wget >/dev/null 2>&1; then
        echo "curl or wget is needed to download yt-dlp."
        return 1
    fi
    if ! command -v sha256sum >/dev/null 2>&1; then
        echo "sha256sum is needed to check yt-dlp before it is installed."
        return 1
    fi
    tmp=$(mktemp -d) || return 1
    url="https://github.com/yt-dlp/yt-dlp/releases/latest/download"
    if ! fetch_url "$url/$asset" "$tmp/$asset"; then
        rm -rf "$tmp"
        echo "Could not download yt-dlp."
        return 1
    fi
    if ! fetch_url "$url/SHA2-256SUMS" "$tmp/SHA2-256SUMS"; then
        rm -rf "$tmp"
        echo "Could not download the yt-dlp checksum list."
        return 1
    fi
    if ! expected=$(awk -v name="$asset" '$2 == name { print $1; found = 1; exit } END { if (!found) exit 1 }' "$tmp/SHA2-256SUMS"); then
        rm -rf "$tmp"
        echo "The checksum list has no entry for $asset."
        return 1
    fi
    actual=$(sha256sum "$tmp/$asset" | awk '{ print $1 }')
    if [ -z "$actual" ] || [ "$expected" != "$actual" ]; then
        rm -rf "$tmp"
        echo "The yt-dlp download did not match its checksum."
        return 1
    fi
    if ! mkdir -p "$YTDLP_DIR"; then
        rm -rf "$tmp"
        echo "Could not create $YTDLP_DIR."
        return 1
    fi
    if ! install -m 755 "$tmp/$asset" "$YTDLP_BIN"; then
        rm -rf "$tmp"
        echo "Could not save yt-dlp to $YTDLP_BIN."
        return 1
    fi
    rm -rf "$tmp"
    if ! "$YTDLP_BIN" --version >/dev/null 2>&1; then
        rm -f "$YTDLP_BIN"
        echo "The downloaded yt-dlp did not run."
        return 1
    fi
}

# mode is "install" or "update". Update runs yt-dlp -U on this copy only.
# A link at that path is someone else's program and is not replaced.
ensure_ytdlp() {
    local mode=$1
    if [ "$NO_YOUTUBE" -eq 1 ]; then
        return 0
    fi
    if [ -L "$YTDLP_BIN" ]; then
        echo "Leaving the yt-dlp link at $YTDLP_BIN alone."
        return 0
    fi
    if [ -x "$YTDLP_BIN" ]; then
        if [ "$mode" = update ]; then
            say "Updating yt-dlp"
            if ! "$YTDLP_BIN" -U; then
                echo "Could not update yt-dlp. The copy already installed was left in place."
            fi
        else
            say "yt-dlp is already installed for KVision"
        fi
        return 0
    fi
    say "Installing yt-dlp for YouTube"
    if ! download_ytdlp; then
        echo "YouTube stays out of Watch TV until yt-dlp is available. Cameras are unaffected."
    fi
}

remove_owned_ytdlp() {
    if [ -f "$YTDLP_BIN" ] && [ ! -L "$YTDLP_BIN" ]; then
        rm -f "$YTDLP_BIN"
        rmdir "$YTDLP_DIR" 2>/dev/null || true
        echo "KVision's copy of yt-dlp was removed."
    fi
}

# The copy that is running already read its package list. A download can replace
# this file with one that names a new package. Start that file so it installs
# what it requires. Three starts is the limit, so a file that keeps changing
# cannot loop.
installer_hash() {
    sha256sum "$1" | awk '{ print $1 }'
}

maybe_restart_installer() {
    local started=$1 now generation
    now=$(installer_hash "$ROOT/install.sh")
    [ -n "$started" ] && [ "$now" != "$started" ] || return 0
    generation=${KVISION_UPDATE_REEXEC:-0}
    case $generation in
        ''|*[!0-9]*) generation=0 ;;
    esac
    if [ "$generation" -ge 3 ]; then
        echo "The installer changed again. Continuing with this copy."
        return 0
    fi
    say "The installer changed. Starting the updated one"
    generation=$((generation + 1))
    if [ "$NO_YOUTUBE" -eq 1 ]; then
        KVISION_UPDATE_REEXEC=$generation exec "$ROOT/install.sh" --no-youtube --update
    fi
    KVISION_UPDATE_REEXEC=$generation exec "$ROOT/install.sh" --update
}

# The background detection logger (a systemd user service, set up from KVision's General settings) keeps running the old
# build until it is restarted, so restart it after an update. Nothing happens when it is not installed or not running.
restart_background_logger() {
    command -v systemctl >/dev/null 2>&1 || return 0
    if systemctl --user is-active --quiet kvision-events.service 2>/dev/null; then
        say "Restarting the background detection logger"
        systemctl --user restart kvision-events.service 2>/dev/null \
            || echo "Could not restart it. Run: systemctl --user restart kvision-events"
    fi
}

# Hardware decode asks through VA-API. The normal NVIDIA driver does not answer,
# and this script does not install a display driver. A missing package is a note.
warn_nvidia_decode() {
    local dev vendor class nvidia=0 other=0 pci_root
    # A normal install leaves these unset. A test can point them at a fixture.
    pci_root=${KVISION_PCI_DEVICES:-/sys/bus/pci/devices}
    for dev in "$pci_root"/*; do
        [ -r "$dev/vendor" ] && [ -r "$dev/class" ] || continue
        vendor=$(cat "$dev/vendor" 2>/dev/null || true)
        class=$(cat "$dev/class" 2>/dev/null || true)
        case $class in
            0x0300*|0x0302*|0x0380*) ;;
            *) continue ;;
        esac
        if [ "$vendor" = "0x10de" ]; then
            nvidia=1
        else
            other=1
        fi
    done
    [ "$nvidia" -eq 1 ] || return 0

    local pkg=0 driver=0
    if [ "${KVISION_NVIDIA_VAAPI_PKG:-}" = "installed" ]; then
        pkg=1
    elif [ "${KVISION_NVIDIA_VAAPI_PKG:-}" = "missing" ]; then
        pkg=0
    elif dpkg-query -W -f='${db:Status-Status}' nvidia-vaapi-driver 2>/dev/null | grep -qx installed; then
        pkg=1
    fi
    if [ "${KVISION_NVIDIA_DRIVER:-}" = "active" ]; then
        driver=1
    elif [ "${KVISION_NVIDIA_DRIVER:-}" = "inactive" ]; then
        driver=0
    elif [ -e /dev/nvidiactl ] || [ -d /proc/driver/nvidia ]; then
        driver=1
    fi
    if [ "$pkg" -eq 1 ] && [ "$driver" -eq 1 ]; then
        return 0
    fi

    if [ "$pkg" -eq 1 ]; then
        NVIDIA_VAAPI_NOTE="The package nvidia-vaapi-driver is installed, and the proprietary NVIDIA driver is not in use. Hardware decode stays on the processor until that driver is in use. Install the proprietary driver from your distribution's repositories, then log out and back in. Do not use the driver file from NVIDIA's website. The manual's Hardware decode section says the same thing."
    elif [ "$other" -eq 1 ]; then
        NVIDIA_VAAPI_NOTE="An NVIDIA card is present, and nvidia-vaapi-driver is not installed. Intel or AMD graphics on this computer answer VA-API with their normal driver, and nothing else is required when that chip is in use. If the pictures stay on the processor, install the proprietary NVIDIA driver from your distribution's repositories, then that distribution's nvidia-vaapi-driver package. On Debian, Ubuntu, and related systems: sudo apt install nvidia-vaapi-driver. Log out and back in. Do not use the driver file from NVIDIA's website. The manual's Hardware decode section says the same thing. KVision does not install either piece."
    elif [ "$driver" -eq 1 ]; then
        NVIDIA_VAAPI_NOTE="The NVIDIA driver is installed, and nvidia-vaapi-driver is not. Hardware decode stays on the processor until that package is installed from your distribution's repositories. On Debian, Ubuntu, and related systems: sudo apt install nvidia-vaapi-driver. Log out and back in. The manual's Hardware decode section says the same thing. KVision does not install it."
    else
        NVIDIA_VAAPI_NOTE="This computer's graphics card is NVIDIA, and the proprietary driver is not in use. Hardware decode asks through VA-API. The open-source driver does not answer, so the pictures stay on the processor. Install the proprietary NVIDIA driver from your distribution's repositories, then that distribution's nvidia-vaapi-driver package. On Debian, Ubuntu, and related systems: sudo apt install nvidia-vaapi-driver. Log out and back in. Do not use the driver file from NVIDIA's website. The manual's Hardware decode section says the same thing. KVision does not install either piece."
    fi
    printf '\n\033[1;33mNVIDIA hardware decode\033[0m\n%s\n' "$NVIDIA_VAAPI_NOTE"
}

# Detection pictures can be enlarged by Upscayl. The program looks for
# upscayl-bin on the path, beside KVision, then in the user data folder, and
# for the Standard model beside that program.
upscayl_bin_path() {
    local candidate
    if candidate=$(command -v upscayl-bin 2>/dev/null); then
        if [ -f "$candidate" ] && [ -x "$candidate" ]; then
            printf '%s\n' "$candidate"
            return 0
        fi
    fi
    for candidate in "$ROOT/build/upscayl-bin" "$UPSCAYL_HOME/upscayl-bin"; do
        if [ -f "$candidate" ] && [ -x "$candidate" ]; then
            printf '%s\n' "$candidate"
            return 0
        fi
    done
    return 1
}

upscayl_ready() {
    local bin parent dir
    bin=$(upscayl_bin_path) || return 1
    parent=$(dirname -- "$bin")
    for dir in "$parent/models" "$parent" "$UPSCAYL_HOME/models" "$ROOT/build/models"; do
        if [ -f "$dir/upscayl-standard-4x.param" ] && [ -f "$dir/upscayl-standard-4x.bin" ]; then
            return 0
        fi
    done
    return 1
}

# KVISION_PICTURE_SERVICE is for the installer test. A normal run pings the port.
immich_ready() {
    case "${KVISION_PICTURE_SERVICE:-}" in
        running) return 0 ;;
        missing) return 1 ;;
    esac
    command -v python3 >/dev/null 2>&1 || return 1
    python3 -c 'import socket, sys
try:
    sock = socket.create_connection(("127.0.0.1", 3003), 1)
except OSError:
    sys.exit(1)
sock.settimeout(2)
try:
    sock.sendall(b"GET /ping HTTP/1.0\r\nHost: 127.0.0.1\r\n\r\n")
    data = b""
    while len(data) < 400:
        chunk = sock.recv(400)
        if not chunk:
            break
        data += chunk
finally:
    sock.close()
sys.exit(0 if b"pong" in data else 1)
' >/dev/null 2>&1
}

upscayl_manual() {
    cat <<'EOF'
Download the Linux command-line build from https://github.com/upscayl/upscayl-ncnn/releases and unpack upscayl-bin. Then run:

    mkdir -p ~/.local/share/kvision/upscayl/models
    cp upscayl-bin ~/.local/share/kvision/upscayl/
    chmod +x ~/.local/share/kvision/upscayl/upscayl-bin

Download upscayl-standard-4x.param and upscayl-standard-4x.bin from https://github.com/upscayl/upscayl/tree/main/resources/models and put both files in ~/.local/share/kvision/upscayl/models. High fidelity is high-fidelity-4x, and Fast is upscayl-lite-4x. Those two are optional and go in the same folder. Cameras are unaffected. The manual's Installation section says the same thing.
EOF
}

immich_manual() {
    cat <<EOF
Install Python 3 and the python3-venv package from your distribution. Debian also asks for the matching python3.X-venv package, and installing python3-venv pulls that in. If the installer cannot ask for your password, run: sudo apt install python3-venv
Then press Install again. The installer removes a half-made folder. If one is still there, delete it with rm -rf ~/.local/share/kvision/immich-ml. Then run:

    python3 -m venv ~/.local/share/kvision/immich-ml/venv
    ~/.local/share/kvision/immich-ml/venv/bin/python -m pip install --upgrade pip
    ~/.local/share/kvision/immich-ml/venv/bin/pip install 'immich-model @ git+https://github.com/immich-app/ml-models.git@${IMMICH_MODEL_REV}'
    ~/.local/share/kvision/immich-ml/venv/bin/pip install 'immich-ml[cpu] @ git+https://github.com/immich-app/immich.git@${IMMICH_ML_REV}#subdirectory=machine-learning'

Start it on this computer only. The cpu extra is the build KVision uses. Do not install a graphics build of that library.

    MACHINE_LEARNING_MODEL_TTL=0 ~/.local/share/kvision/immich-ml/venv/bin/python -m uvicorn immich_ml.main:app --host 127.0.0.1 --port 3003

Cameras are unaffected. The manual's Installation section says the same thing.
EOF
}

remember_upscayl() {
    UPSCAYL_NOTE="$1

$(upscayl_manual)"
    printf '\n%s\n' "$UPSCAYL_NOTE"
}

remember_immich() {
    IMMICH_NOTE="$1

$(immich_manual)"
    printf '\n%s\n' "$IMMICH_NOTE"
}

# KVISION_OTHER_SCORE is for the installer test. A normal run looks for the program and the model marker.
other_score_ready() {
    case "${KVISION_OTHER_SCORE:-}" in
        ready) return 0 ;;
        missing) return 1 ;;
    esac
    [ -x "$OTHER_VENV/bin/python" ] || return 1
    [ -f "$OTHER_HOME/ready" ] || return 1
}

other_manual() {
    cat <<EOF
Install Python 3 and the python3-venv package from your distribution. Debian also asks for the matching python3.X-venv package, and installing python3-venv pulls that in. If the installer cannot ask for your password, run: sudo apt install python3-venv
Then press Install again. The installer removes a half-made folder. If one is still there, delete it with rm -rf ~/.local/share/kvision/other-score. Then run:

    python3 -m venv ~/.local/share/kvision/other-score/venv
    ~/.local/share/kvision/other-score/venv/bin/python -m pip install onnxruntime pillow

Use those CPU packages. Do not install sparrow-engine-gpu, onnxruntime-gpu, or onnxruntime-rocm. Download yolo26n.onnx from https://github.com/ultralytics/assets/releases/download/v8.4.0/yolo26n.onnx into ~/.local/share/kvision/other-score/models/yolo26n/yolo26n.onnx. A person is Human. A bicycle, car, motorcycle, airplane, bus, train, truck, or boat is Vehicle. A bird, cat, dog, horse, sheep, cow, elephant, bear, zebra, or giraffe is Animal. Anything else stays Other. Install it to keep pictures from being labeled "Other". Cameras are unaffected.
EOF
}

remember_other() {
    OTHER_NOTE="$1

$(other_manual)"
    printf '\n%s\n' "$OTHER_NOTE"
}

# True when this environment's Python can run pip. A half-made folder has python and no pip.
python_venv_has_pip() {
    local py=$1/bin/python
    [ -x "$py" ] || return 1
    if command -v timeout >/dev/null 2>&1; then
        timeout 15 "$py" -m pip --version >/dev/null 2>&1
    else
        "$py" -m pip --version >/dev/null 2>&1
    fi
}

# Only natural language picture search, the detector, and YOLO26n live boxes. Nowhere else is removed.
python_venv_dest_ok() {
    case "$1" in
        */kvision/immich-ml/venv|*/kvision/other-score/venv|*/kvision/yolo-live/venv) return 0 ;;
        *) return 1 ;;
    esac
}

remove_half_made_venv() {
    python_venv_dest_ok "$1" || return 1
    if [ -d "$1" ]; then
        echo "A previous attempt left a half-made Python environment. It was removed."
        rm -rf "$1"
    fi
}

# On Debian, import venv succeeds while python3-venv is missing. python3 -m venv
# then prints "apt install python3.X-venv" and leaves a half-made folder.
# A terminal install can ask for the password. Settings cannot, so it prints the command.
install_python3_venv_package() {
    local verpkg
    verpkg=$(python3 -c 'import sys; print("python%d.%d-venv" % sys.version_info[:2])' 2>/dev/null || true)
    echo "The Python virtual environment is not installed."
    echo "The python3-venv package is needed. Without it, this extra cannot be installed."
    if [ -n "$verpkg" ]; then
        echo "This Python asks for the $verpkg package. Installing python3-venv installs it."
    fi
    if ! command -v sudo >/dev/null 2>&1 || ! command -v apt-get >/dev/null 2>&1; then
        echo "From a terminal run: sudo apt install python3-venv"
        return 1
    fi
    local pkgs=(python3-venv)
    if [ -n "$verpkg" ] && [ "$verpkg" != "python3-venv" ]; then
        pkgs+=("$verpkg")
    fi
    if [ ! -t 0 ]; then
        if ! DEBIAN_FRONTEND=noninteractive sudo -n true; then
            echo "This install cannot ask for your password."
            echo "From a terminal run: sudo apt install python3-venv"
            echo "Then press Install again."
            return 1
        fi
    fi
    echo "Installing the python3-venv package."
    if [ -t 0 ]; then
        DEBIAN_FRONTEND=noninteractive sudo apt-get update || { echo "The package list could not be updated."; return 1; }
        DEBIAN_FRONTEND=noninteractive sudo apt-get install -y "${pkgs[@]}" || { echo "The python3-venv package did not install."; return 1; }
    else
        DEBIAN_FRONTEND=noninteractive sudo -n apt-get update || { echo "The package list could not be updated."; return 1; }
        DEBIAN_FRONTEND=noninteractive sudo -n apt-get install -y "${pkgs[@]}" || { echo "The python3-venv package did not install."; return 1; }
    fi
    return 0
}

# Creates $1 so its Python can run pip. A working environment is left in place.
# A half-made folder is removed. If the package is still missing, no folder is created.
ensure_python_venv() {
    local dest=$1
    python_venv_dest_ok "$dest" || { echo "Refusing to replace this Python environment."; return 1; }
    if python_venv_has_pip "$dest"; then
        return 0
    fi
    if [ -d "$dest" ]; then
        remove_half_made_venv "$dest" || return 1
    fi
    if ! python3 -c 'import ensurepip' >/dev/null 2>&1; then
        install_python3_venv_package || return 1
        if ! python3 -c 'import ensurepip' >/dev/null 2>&1; then
            echo "The python3-venv package is still missing, so the environment was not created."
            return 1
        fi
    fi
    mkdir -p "$(dirname -- "$dest")" || return 1
    if ! python3 -m venv --clear "$dest"; then
        rm -rf "$dest"
        echo "The Python environment was not created. The half-made folder was removed."
        return 1
    fi
    if ! python_venv_has_pip "$dest"; then
        rm -rf "$dest"
        echo "The Python environment was not created. The half-made folder was removed."
        return 1
    fi
    return 0
}

# The CPU detector. A graphics package is refused. A failure does not stop the camera install.
install_other_score() {
    local py force=0
    if [ "${KVISION_OTHER_FORCE:-}" = 1 ]; then
        force=1
    fi
    if ! command -v python3 >/dev/null 2>&1; then
        echo "Python 3 is needed for the \"Other\" picture detector."
        return 1
    fi
    if ! python3 -c 'import sys; raise SystemExit(0 if sys.version_info[0] >= 3 else 1)' >/dev/null 2>&1; then
        echo "Python 3 is needed for the \"Other\" picture detector."
        return 1
    fi
    if ! ensure_python_venv "$OTHER_VENV"; then
        return 1
    fi
    py=$OTHER_VENV/bin/python
    "$py" -m pip install --upgrade pip || return 1
    "$py" -m pip install --upgrade sparrow-engine onnxruntime pillow || return 1
    if "$py" -m pip show sparrow-engine-gpu >/dev/null 2>&1 \
        || "$py" -m pip show onnxruntime-gpu >/dev/null 2>&1 \
        || "$py" -m pip show onnxruntime-rocm >/dev/null 2>&1; then
        echo "The \"Other\" picture detector picked a graphics build. That build is not used."
        return 1
    fi
    if ! "$py" -m pip show sparrow-engine >/dev/null 2>&1; then
        echo "The \"Other\" picture detector did not install."
        return 1
    fi
    mkdir -p "$OTHER_HOME/models" || return 1
    if ! SPARROW_ENGINE_DEVICE=cpu SPARROW_ENGINE_MODEL_DIR="$OTHER_HOME/models" \
        "$py" - "$OTHER_HOME/models" "$OTHER_MODEL" "$force" <<'PY'
import hashlib
import os
import sys
import urllib.request

dest, model, force = sys.argv[1], sys.argv[2], sys.argv[3] == "1"
os.environ["SPARROW_ENGINE_DEVICE"] = "cpu"
os.environ.pop("CUDA_VISIBLE_DEVICES", None)
if model != "yolo26n":
    sys.exit(1)
url = "https://github.com/ultralytics/assets/releases/download/v8.4.0/yolo26n.onnx"
digest = "2e947b787d9e787b93a16772a5f55b1d4d8c4d86f53146149c5d6a642442d6f7"
folder = os.path.join(dest, model)
os.makedirs(folder, exist_ok=True)
path = os.path.join(folder, "yolo26n.onnx")
partial = path + ".part"

def file_digest(file_path):
    hashed = hashlib.sha256()
    with open(file_path, "rb") as handle:
        while True:
            block = handle.read(1024 * 1024)
            if not block:
                break
            hashed.update(block)
    return hashed.hexdigest()

if os.path.isfile(path) and not force and file_digest(path) == digest:
    sys.exit(0)
try:
    request = urllib.request.Request(url, headers={"User-Agent": "KVision-installer"})
    with urllib.request.urlopen(request, timeout=60) as response, open(partial, "wb") as handle:
        while True:
            block = response.read(1024 * 1024)
            if not block:
                break
            handle.write(block)
    if file_digest(partial) != digest:
        raise ValueError("checksum")
    os.replace(partial, path)
except Exception:
    if os.path.exists(partial):
        os.remove(partial)
    raise
PY
    then
        echo "The \"Other\" picture model did not download."
        return 1
    fi
    printf '%s\n' "$OTHER_MODEL" > "$OTHER_HOME/ready"
    return 0
}

confirm_picture_install() {
    case "${KVISION_INSTALL_EXTRAS:-}" in
        yes|y|Y) return 0 ;;
        no|n|N) return 1 ;;
    esac
    if [ ! -t 0 ]; then
        return 1
    fi
    local answer
    printf 'Install the missing picture tools now? [y/N] '
    if ! read -r answer; then
        return 1
    fi
    case "$answer" in
        y|Y|yes|YES) return 0 ;;
        *) return 1 ;;
    esac
}

fetch_url_named() {
    local url=$1 dest=$2
    if command -v curl >/dev/null 2>&1; then
        curl_get -fL --retry 3 --retry-delay 2 --connect-timeout 20 -A 'KVision-installer' -o "$dest" "$url"
    else
        wget -q -O "$dest" --user-agent='KVision-installer' "$url"
    fi
}

# A model file is usable when it is present, large enough, and not a Git LFS pointer.
upscayl_file_ready() {
    local dest=$1 min=$2 size
    [ -f "$dest" ] || return 1
    size=$(wc -c < "$dest")
    [ "$size" -ge "$min" ] || return 1
    ! grep -q 'git-lfs.github.com' "$dest"
}

upscayl_standard_ready() {
    upscayl_file_ready "$UPSCAYL_HOME/models/upscayl-standard-4x.param" 1000 \
        && upscayl_file_ready "$UPSCAYL_HOME/models/upscayl-standard-4x.bin" 1000000
}

fetch_upscayl_model() {
    local name=$1 min=$2 dest=$3 tmp size
    if [ "${KVISION_UPSCAYL_FORCE:-}" != 1 ] && upscayl_file_ready "$dest" "$min"; then
        return 0
    fi
    tmp=$(mktemp) || return 1
    if ! fetch_url_named "https://raw.githubusercontent.com/upscayl/upscayl/main/resources/models/$name" "$tmp"; then
        rm -f "$tmp"
        return 1
    fi
    if grep -q 'git-lfs.github.com' "$tmp"; then
        rm -f "$tmp"
        return 1
    fi
    size=$(wc -c < "$tmp")
    if [ "$size" -lt "$min" ]; then
        rm -f "$tmp"
        return 1
    fi
    mkdir -p "$(dirname -- "$dest")" || { rm -f "$tmp"; return 1; }
    mv "$tmp" "$dest"
}

# The Linux zip from the latest Upscayl release. Empty on failure.
upscayl_latest_zip_url() {
    local tmp url
    tmp=$(mktemp) || return 1
    if ! fetch_url_named "https://api.github.com/repos/upscayl/upscayl-ncnn/releases/latest" "$tmp"; then
        rm -f "$tmp"
        return 1
    fi
    url=$(grep -o 'https://[^"[:space:]]*-linux\.zip' "$tmp" | head -n 1 || true)
    rm -f "$tmp"
    [ -n "$url" ] || return 1
    printf '%s\n' "$url"
}

# Saves one release zip as upscayl-bin and records its address.
upscayl_save_release() {
    local url=$1 tmp unpack saved bin
    if ! command -v curl >/dev/null 2>&1 && ! command -v wget >/dev/null 2>&1; then
        echo "curl or wget is needed to download Upscayl."
        return 1
    fi
    case "$(uname -m)" in
        x86_64|amd64) ;;
        *)
            echo "This installer places the x86-64 Upscayl build. This computer is $(uname -m)."
            return 1
            ;;
    esac
    tmp=$(mktemp -d) || return 1
    if ! fetch_url_named "$url" "$tmp/upscayl.zip"; then
        rm -rf "$tmp"
        echo "Could not download Upscayl."
        return 1
    fi
    unpack=$tmp/unpack
    mkdir -p "$unpack" || { rm -rf "$tmp"; return 1; }
    if command -v unzip >/dev/null 2>&1; then
        if ! unzip -q -o "$tmp/upscayl.zip" -d "$unpack"; then
            rm -rf "$tmp"
            echo "Could not unpack Upscayl."
            return 1
        fi
    elif command -v python3 >/dev/null 2>&1; then
        if ! python3 -m zipfile -e "$tmp/upscayl.zip" "$unpack"; then
            rm -rf "$tmp"
            echo "Could not unpack Upscayl."
            return 1
        fi
    else
        rm -rf "$tmp"
        echo "unzip is needed to unpack Upscayl."
        return 1
    fi
    saved=$(find "$unpack" -type f -name upscayl-bin -print | head -n 1 || true)
    case "$saved" in
        "$unpack"/*) ;;
        *)
            rm -rf "$tmp"
            echo "The Upscayl download did not contain upscayl-bin."
            return 1
            ;;
    esac
    mkdir -p "$UPSCAYL_HOME" || { rm -rf "$tmp"; return 1; }
    if ! install -m 755 "$saved" "$UPSCAYL_HOME/upscayl-bin"; then
        rm -rf "$tmp"
        echo "Could not save upscayl-bin."
        return 1
    fi
    rm -rf "$tmp"
    bin=$UPSCAYL_HOME/upscayl-bin
    if ! "$bin" -h >/dev/null 2>"$UPSCAYL_HOME/upscayl-start.err"; then
        if grep -q 'error while loading shared libraries' "$UPSCAYL_HOME/upscayl-start.err"; then
            rm -f "$UPSCAYL_HOME/upscayl-start.err"
            echo "Upscayl did not start. A library it needs is missing."
            return 1
        fi
    fi
    rm -f "$UPSCAYL_HOME/upscayl-start.err"
    printf '%s\n' "$url" > "$UPSCAYL_HOME/release-url"
    return 0
}

upscayl_fetch_models() {
    local optional=0
    mkdir -p "$UPSCAYL_HOME/models" || return 1
    if ! fetch_upscayl_model upscayl-standard-4x.param 1000 "$UPSCAYL_HOME/models/upscayl-standard-4x.param"; then
        echo "Could not download the Standard Upscayl model."
        return 1
    fi
    if ! fetch_upscayl_model upscayl-standard-4x.bin 1000000 "$UPSCAYL_HOME/models/upscayl-standard-4x.bin"; then
        echo "Could not download the Standard Upscayl model."
        return 1
    fi
    fetch_upscayl_model high-fidelity-4x.param 1000 "$UPSCAYL_HOME/models/high-fidelity-4x.param" || optional=1
    fetch_upscayl_model high-fidelity-4x.bin 1000000 "$UPSCAYL_HOME/models/high-fidelity-4x.bin" || optional=1
    fetch_upscayl_model upscayl-lite-4x.param 1000 "$UPSCAYL_HOME/models/upscayl-lite-4x.param" || optional=1
    fetch_upscayl_model upscayl-lite-4x.bin 100000 "$UPSCAYL_HOME/models/upscayl-lite-4x.bin" || optional=1
    if [ "$optional" -eq 1 ]; then
        UPSCAYL_NOTE="Upscayl is installed. High fidelity or Fast did not download.

Download high-fidelity-4x.param, high-fidelity-4x.bin, upscayl-lite-4x.param, and upscayl-lite-4x.bin from https://github.com/upscayl/upscayl/tree/main/resources/models and put them in ~/.local/share/kvision/upscayl/models."
        printf '\n%s\n' "$UPSCAYL_NOTE"
    fi
    return 0
}

upscayl_optional_ready() {
    upscayl_file_ready "$UPSCAYL_HOME/models/high-fidelity-4x.param" 1000 \
        && upscayl_file_ready "$UPSCAYL_HOME/models/high-fidelity-4x.bin" 1000000 \
        && upscayl_file_ready "$UPSCAYL_HOME/models/upscayl-lite-4x.param" 1000 \
        && upscayl_file_ready "$UPSCAYL_HOME/models/upscayl-lite-4x.bin" 100000
}

upscayl_path_note() {
    if command -v upscayl-bin >/dev/null 2>&1; then
        local found
        found=$(command -v upscayl-bin)
        if [ "$found" != "$UPSCAYL_HOME/upscayl-bin" ]; then
            echo "Saved the new Upscayl in $UPSCAYL_HOME. A copy earlier on the program path is still the one KVision runs."
        fi
    fi
}

install_upscayl() {
    if [ "${KVISION_UPSCAYL_FORCE:-}" = 1 ] || ! upscayl_bin_path >/dev/null; then
        local url
        url=$(upscayl_latest_zip_url) || {
            echo "Could not find the Upscayl download."
            return 1
        }
        upscayl_save_release "$url" || return 1
    fi
    upscayl_fetch_models
}

immich_code_ready() {
    [ -x "$IMMICH_VENV/bin/python" ] || return 1
    "$IMMICH_VENV/bin/python" -c 'import immich_ml' >/dev/null 2>&1
}

write_picture_unit() {
    mkdir -p "$(dirname -- "$PICTURE_UNIT")" || return 1
    cat > "$PICTURE_UNIT" <<EOF
[Unit]
Description=KVision natural language picture search
After=network-online.target

[Service]
Type=simple
Environment=MACHINE_LEARNING_MODEL_TTL=0
Environment=IMMICH_HOST=127.0.0.1
Environment=IMMICH_PORT=3003
ExecStart=$IMMICH_VENV/bin/python -m uvicorn immich_ml.main:app --host 127.0.0.1 --port 3003
Restart=on-failure
RestartSec=3

[Install]
WantedBy=default.target
EOF
}

start_picture_service() {
    local i used_systemd=0
    write_picture_unit || return 1
    if command -v systemctl >/dev/null 2>&1; then
        if systemctl --user daemon-reload && systemctl --user enable --now kvision-picture.service; then
            used_systemd=1
        else
            systemctl --user disable --now kvision-picture.service >/dev/null 2>&1 || true
        fi
    fi
    if [ "$used_systemd" -eq 1 ]; then
        i=0
        while [ "$i" -lt 20 ]; do
            if immich_ready; then
                return 0
            fi
            i=$((i + 1))
            sleep 1
        done
        echo "Natural language picture search was installed and did not answer on 127.0.0.1 port 3003."
        return 1
    fi
    mkdir -p "$IMMICH_HOME" || return 1
    setsid env MACHINE_LEARNING_MODEL_TTL=0 IMMICH_HOST=127.0.0.1 IMMICH_PORT=3003 \
        "$IMMICH_VENV/bin/python" -m uvicorn immich_ml.main:app --host 127.0.0.1 --port 3003 \
        >>"$IMMICH_HOME/service.log" 2>&1 </dev/null &
    i=0
    while [ "$i" -lt 20 ]; do
        if immich_ready; then
            echo "Natural language picture search is running until this login ends."
            return 0
        fi
        i=$((i + 1))
        sleep 1
    done
    echo "Natural language picture search did not answer on 127.0.0.1 port 3003."
    return 1
}

install_immich() {
    local py
    if ! command -v python3 >/dev/null 2>&1; then
        echo "Python 3 is needed for natural language picture search."
        return 1
    fi
    if ! python3 -c 'import sys; raise SystemExit(0 if sys.version_info[0] >= 3 else 1)' >/dev/null 2>&1; then
        echo "Python 3 is needed for natural language picture search."
        return 1
    fi
    if ! immich_code_ready; then
        # The venv module is present even when python3-venv is not. ensurepip
        # is the piece that package provides, and creating an environment fails
        # without it and leaves a half-made folder.
        if ! ensure_python_venv "$IMMICH_VENV"; then
            return 1
        fi
        py=$IMMICH_VENV/bin/python
        "$py" -m pip install --upgrade pip || return 1
        "$py" -m pip install "immich-model @ git+https://github.com/immich-app/ml-models.git@${IMMICH_MODEL_REV}" || return 1
        "$py" -m pip install "immich-ml[cpu] @ git+https://github.com/immich-app/immich.git@${IMMICH_ML_REV}#subdirectory=machine-learning" || return 1
        if "$py" -m pip show onnxruntime-rocm >/dev/null 2>&1 || "$py" -m pip show onnxruntime-gpu >/dev/null 2>&1; then
            echo "Natural language picture search picked a graphics build. That build is not used."
            rm -rf "$IMMICH_VENV"
            return 1
        fi
        if ! "$py" -m pip show onnxruntime >/dev/null 2>&1; then
            echo "The CPU picture library did not install."
            rm -rf "$IMMICH_VENV"
            return 1
        fi
    fi
    start_picture_service
}

stop_picture_service() {
    if [ -f "$PICTURE_UNIT" ] && grep -q 'immich_ml.main:app' "$PICTURE_UNIT"; then
        if command -v systemctl >/dev/null 2>&1; then
            systemctl --user disable --now kvision-picture.service >/dev/null 2>&1 || true
        fi
        rm -f "$PICTURE_UNIT"
        echo "Natural language picture search was stopped. Its files remain in $IMMICH_HOME."
    fi
}

# Stops natural language picture search this installer started, then starts it again.
# A process that is not that service is left alone.
restart_picture_service() {
    local restarted=0 pid exe
    if [ -f "$PICTURE_UNIT" ] && grep -q 'immich_ml.main:app' "$PICTURE_UNIT" && command -v systemctl >/dev/null 2>&1; then
        if systemctl --user restart kvision-picture.service; then
            restarted=1
        fi
    fi
    if [ "$restarted" -eq 0 ]; then
        for pid in $(pgrep -f 'immich_ml.main:app' 2>/dev/null || true); do
            exe=$(readlink -f "/proc/$pid/exe" 2>/dev/null || true)
            case "$exe" in
                "$IMMICH_VENV"/bin/python|"$IMMICH_VENV"/bin/python3)
                    kill "$pid" 2>/dev/null || true
                    ;;
            esac
        done
        sleep 1
        start_picture_service
        return
    fi
    local i=0
    while [ "$i" -lt 20 ]; do
        if immich_ready; then
            return 0
        fi
        i=$((i + 1))
        sleep 1
    done
    echo "Natural language picture search was updated and did not answer on 127.0.0.1 port 3003."
    return 1
}

# Reinstalls the CPU build KVision uses. A missing service is not installed.
update_immich_cpu() {
    local py=$IMMICH_VENV/bin/python
    [ -x "$py" ] || return 1
    "$py" -m pip install --upgrade pip || return 1
    "$py" -m pip install --upgrade "immich-model @ git+https://github.com/immich-app/ml-models.git@${IMMICH_MODEL_REV}" || return 1
    "$py" -m pip install --upgrade "immich-ml[cpu] @ git+https://github.com/immich-app/immich.git@${IMMICH_ML_REV}#subdirectory=machine-learning" || return 1
    if "$py" -m pip show onnxruntime-rocm >/dev/null 2>&1 || "$py" -m pip show onnxruntime-gpu >/dev/null 2>&1; then
        echo "Natural language picture search picked a graphics build. That build is not used. The installed copy was left as it was."
        return 1
    fi
    if ! "$py" -m pip show onnxruntime >/dev/null 2>&1; then
        echo "The CPU picture library did not install."
        return 1
    fi
    restart_picture_service
}

# Replaces an installed Upscayl. A missing copy stays missing.
# Update asks which program zip is current and leaves a valid model file.
# KVISION_UPSCAYL_FORCE=1 downloads the program and the models again.
update_upscayl() {
    if ! upscayl_bin_path >/dev/null 2>&1 && [ ! -x "$UPSCAYL_HOME/upscayl-bin" ]; then
        echo "Upscayl is not installed. Nothing was downloaded."
        return 0
    fi
    if [ "${KVISION_UPSCAYL_FORCE:-}" = 1 ]; then
        echo "Reinstalling Upscayl."
        if install_upscayl; then
            echo "Upscayl is updated."
            upscayl_path_note
        else
            echo "Upscayl did not update."
        fi
        return 0
    fi
    echo "Updating Upscayl."
    local url marker changed=0 had_standard=0 had_optional=0
    if upscayl_standard_ready; then
        had_standard=1
    fi
    if upscayl_optional_ready; then
        had_optional=1
    fi
    if url=$(upscayl_latest_zip_url); then
        marker=$(cat "$UPSCAYL_HOME/release-url" 2>/dev/null || true)
        if [ "$url" != "$marker" ]; then
            if ! upscayl_save_release "$url"; then
                echo "Upscayl did not update."
                return 0
            fi
            changed=1
        fi
    elif [ "$had_standard" -eq 1 ]; then
        echo "The Upscayl program version could not be checked. The installed files were left in place."
        return 0
    else
        echo "The Upscayl program version could not be checked."
    fi
    if ! upscayl_fetch_models; then
        echo "Upscayl did not update."
        return 0
    fi
    if [ "$had_standard" -eq 0 ] || { [ "$had_optional" -eq 0 ] && upscayl_optional_ready; }; then
        changed=1
    fi
    if [ "$changed" -eq 1 ]; then
        echo "Upscayl is updated."
        upscayl_path_note
    elif [ -z "${UPSCAYL_NOTE:-}" ]; then
        echo "Upscayl is already current."
    fi
    return 0
}

# The commit pip recorded for one installed package, from its direct_url.json.
picture_installed_commit() {
    local name=$1 dir file commit
    for dir in "$IMMICH_VENV"/lib/python*/site-packages/"${name}"-*.dist-info; do
        [ -d "$dir" ] || continue
        file=$dir/direct_url.json
        [ -f "$file" ] || continue
        commit=$(sed -n 's/.*"commit_id"[[:space:]]*:[[:space:]]*"\([0-9a-f][0-9a-f]*\)".*/\1/p' "$file" | head -n 1)
        [ -n "$commit" ] || return 1
        printf '%s\n' "$commit"
        return 0
    done
    return 1
}

# True when both installed copies are the commits this installer asks for.
picture_search_current() {
    local model ml
    model=$(picture_installed_commit immich_model) || return 1
    ml=$(picture_installed_commit immich_ml) || return 1
    [ "$model" = "$IMMICH_MODEL_REV" ] && [ "$ml" = "$IMMICH_ML_REV" ]
}

# Reinstalls natural language picture search when its files are already here.
# A missing service stays missing. The same two commits stop the update.
# KVISION_PICTURE_FORCE=1 downloads them again.
update_picture_service() {
    if ! python_venv_has_pip "$IMMICH_VENV"; then
        if [ -d "$IMMICH_VENV" ]; then
            remove_half_made_venv "$IMMICH_VENV" || true
        fi
        echo "Natural language picture search is not installed. Nothing was downloaded."
        return 0
    fi
    if [ "${KVISION_PICTURE_FORCE:-}" != 1 ] && picture_search_current; then
        echo "Natural language picture search is already current."
        return 0
    fi
    if [ "${KVISION_PICTURE_FORCE:-}" = 1 ]; then
        echo "Reinstalling natural language picture search."
    else
        echo "Updating natural language picture search."
    fi
    if update_immich_cpu; then
        echo "Natural language picture search is updated."
    else
        echo "Natural language picture search did not update."
    fi
    return 0
}

# True when the detector model directory already holds a file.
other_model_present() {
    [ -d "$OTHER_HOME/models/$OTHER_MODEL" ] || return 1
    [ -n "$(find "$OTHER_HOME/models/$OTHER_MODEL" -type f -print -quit)" ]
}

other_model_stamp() {
    find "$OTHER_HOME/models/$OTHER_MODEL" -type f -printf '%T@\n' 2>/dev/null | sort -n | tail -n 1 || true
}

other_package_version() {
    "$1" -m pip show sparrow-engine 2>/dev/null | sed -n 's/^Version: //p' | head -n 1 || true
}

# Reinstalls the CPU detector when its program is already here. A missing detector stays missing.
# Update asks pip for a newer package and leaves an installed model unless its checksum changed.
# KVISION_OTHER_FORCE=1 downloads the model again.
update_other_score() {
    local py before_ver after_ver before_stamp after_stamp had=0
    if ! python_venv_has_pip "$OTHER_VENV"; then
        if [ -d "$OTHER_VENV" ]; then
            remove_half_made_venv "$OTHER_VENV" || true
        fi
        echo "The \"Other\" picture detector is not installed. Nothing was downloaded."
        return 0
    fi
    if [ "${KVISION_OTHER_FORCE:-}" = 1 ]; then
        echo "Reinstalling the \"Other\" picture detector."
        if install_other_score && other_score_ready; then
            echo "The \"Other\" picture detector is updated."
        else
            echo "The \"Other\" picture detector did not update."
        fi
        return 0
    fi
    echo "Updating the \"Other\" picture detector."
    py=$OTHER_VENV/bin/python
    if other_model_present; then
        had=1
    fi
    before_ver=$(other_package_version "$py")
    before_stamp=$(other_model_stamp)
    if install_other_score && other_score_ready; then
        after_ver=$(other_package_version "$py")
        after_stamp=$(other_model_stamp)
        if [ "$had" -eq 1 ] && [ -n "$before_ver" ] && [ "$before_ver" = "$after_ver" ] \
            && [ "$before_stamp" = "$after_stamp" ]; then
            echo "The \"Other\" picture detector is already current."
        else
            echo "The \"Other\" picture detector is updated."
        fi
    else
        echo "The \"Other\" picture detector did not update."
    fi
    return 0
}

# Installs one missing tool from Settings. An installed tool is left as it is.
# A yes here does not install the other two.
install_missing_upscayl() {
    if upscayl_ready; then
        echo "Upscayl is already installed."
        return 0
    fi
    echo "Installing Upscayl."
    if install_upscayl && upscayl_ready; then
        echo "Upscayl is installed."
    else
        remember_upscayl "Upscayl did not install."
    fi
    return 0
}

install_missing_picture() {
    if immich_ready; then
        echo "Natural language picture search is already installed."
        return 0
    fi
    echo "Installing natural language picture search."
    if install_immich && immich_ready; then
        echo "Natural language picture search is running."
        offer_picture_model
    else
        remember_immich "The natural language picture search did not install."
    fi
    return 0
}

install_missing_other() {
    if other_score_ready; then
        echo "The \"Other\" picture detector is already installed."
        return 0
    fi
    echo "Installing the \"Other\" picture detector."
    echo "Install it to keep pictures from being labeled \"Other\". A picture the camera called \"Other\" is sorted into Human, Vehicle, or Animal when it can tell."
    if install_other_score && other_score_ready; then
        echo "The \"Other\" picture detector is installed."
    else
        remember_other "The \"Other\" picture detector did not install."
    fi
    return 0
}

# KVISION_YOLO_LIVE is for the installer test. A normal run looks for the program and both model files.
yolo_file_sha() {
    local path=$1 want=$2 got
    [ -f "$path" ] || return 1
    got=$(sha256sum -- "$path" | awk 'NR == 1 { print $1 }')
    [ -n "$got" ] && [ "$got" = "$want" ]
}

yolo_live_model_dir() {
    if [ -n "${KVISION_YOLO_MODEL_DIR:-}" ]; then
        printf '%s\n' "$KVISION_YOLO_MODEL_DIR"
        return 0
    fi
    printf '%s\n' "$YOLO_LIVE_MODEL"
}

yolo_live_models_match() {
    yolo_file_sha "$YOLO_LIVE_HOME/models/yolo26n.ncnn.param" "$YOLO_LIVE_PARAM_SHA" \
        && yolo_file_sha "$YOLO_LIVE_HOME/models/yolo26n.ncnn.bin" "$YOLO_LIVE_BIN_SHA"
}

yolo_live_ready() {
    case "${KVISION_YOLO_LIVE:-}" in
        ready) return 0 ;;
        missing) return 1 ;;
    esac
    [ -x "$YOLO_LIVE_VENV/bin/python" ] || return 1
    yolo_live_models_match
}

# KVISION_YOLO_GPU is for the installer test. A normal run asks Vulkan.
# Intel, integrated graphics, and software renderers are not a discrete card.
yolo_discrete_present() {
    local script
    case "${KVISION_YOLO_GPU:-}" in
        none) return 1 ;;
        amd|nvidia|discrete) return 0 ;;
    esac
    script=$ROOT/tools/yolo_discrete.py
    [ -f "$script" ] || return 1
    python3 "$script" >/dev/null
}

yolo_live_manual() {
    cat <<EOF
Install Python 3 and the python3-venv package from your distribution. Debian also asks for the matching python3.X-venv package, and installing python3-venv pulls that in. If the installer cannot ask for your password, run: sudo apt install python3-venv
Then press Install again. The installer removes a half-made folder. If one is still there, delete it with rm -rf ~/.local/share/kvision/yolo-live. Then run:

    python3 -m venv ~/.local/share/kvision/yolo-live/venv
    ~/.local/share/kvision/yolo-live/venv/bin/python -m pip install --upgrade pip
    ~/.local/share/kvision/yolo-live/venv/bin/python -m pip install --upgrade 'ncnn==1.0.20261020' 'pillow==13.0.0' 'numpy==2.5.5'

Copy tools/yolo-live-model/yolo26n.ncnn.param and tools/yolo-live-model/yolo26n.ncnn.bin into ~/.local/share/kvision/yolo-live/models/. Do not install a CUDA build or ROCm. The card holds the model only while the boxes are on. Closing KVision lets it go.
EOF
}

remember_yolo_live() {
    YOLO_LIVE_NOTE="$1

$(yolo_live_manual)"
    printf '\n%s\n' "$YOLO_LIVE_NOTE"
}

confirm_yolo_live() {
    case "${KVISION_YOLO_ANSWER:-}" in
        yes|y|Y) return 0 ;;
        no|n|N) return 1 ;;
    esac
    if [ ! -t 0 ]; then
        return 1
    fi
    local answer
    printf 'Install YOLO26n live boxes now? [y/N] '
    if ! read -r answer; then
        return 1
    fi
    case "$answer" in
        y|Y|yes|YES) return 0 ;;
        *) return 1 ;;
    esac
}

copy_yolo_live_models() {
    local srcdir name src dest tmp want
    srcdir=$(yolo_live_model_dir)
    mkdir -p "$YOLO_LIVE_HOME/models" || return 1
    for name in yolo26n.ncnn.param yolo26n.ncnn.bin; do
        src=$srcdir/$name
        dest=$YOLO_LIVE_HOME/models/$name
        case "$name" in
            yolo26n.ncnn.param) want=$YOLO_LIVE_PARAM_SHA ;;
            *) want=$YOLO_LIVE_BIN_SHA ;;
        esac
        if [ "${KVISION_YOLO_LIVE_FORCE:-}" != 1 ] && yolo_file_sha "$dest" "$want"; then
            continue
        fi
        if ! yolo_file_sha "$src" "$want"; then
            echo "The YOLO26n live model in this folder did not match."
            return 1
        fi
        tmp=$(mktemp "$YOLO_LIVE_HOME/models/.yolo.XXXXXX") || return 1
        if ! cp -- "$src" "$tmp"; then
            rm -f -- "$tmp"
            echo "The YOLO26n live model did not copy."
            return 1
        fi
        if ! yolo_file_sha "$tmp" "$want"; then
            rm -f -- "$tmp"
            echo "The YOLO26n live model did not copy."
            return 1
        fi
        mv -f -- "$tmp" "$dest"
    done
    return 0
}

# The Vulkan runner for live boxes. A CUDA or ROCm package is refused.
# A failure does not stop the camera install.
install_yolo_live() {
    local py
    if ! command -v python3 >/dev/null 2>&1; then
        echo "Python 3 is needed for YOLO26n live boxes."
        return 1
    fi
    if ! python3 -c 'import sys; raise SystemExit(0 if sys.version_info[0] >= 3 else 1)' >/dev/null 2>&1; then
        echo "Python 3 is needed for YOLO26n live boxes."
        return 1
    fi
    if ! ensure_python_venv "$YOLO_LIVE_VENV"; then
        return 1
    fi
    py=$YOLO_LIVE_VENV/bin/python
    "$py" -m pip install --upgrade pip || return 1
    "$py" -m pip install --upgrade 'ncnn==1.0.20261020' 'pillow==13.0.0' 'numpy==2.5.5' || return 1
    if "$py" -m pip show sparrow-engine-gpu >/dev/null 2>&1 \
        || "$py" -m pip show onnxruntime-gpu >/dev/null 2>&1 \
        || "$py" -m pip show onnxruntime-rocm >/dev/null 2>&1; then
        echo "YOLO26n live boxes picked a CUDA or ROCm build. That build is not used."
        return 1
    fi
    if ! "$py" -m pip show ncnn >/dev/null 2>&1; then
        echo "YOLO26n live boxes did not install."
        return 1
    fi
    copy_yolo_live_models || return 1
    printf '%s\n' yolo26n > "$YOLO_LIVE_HOME/ready"
    return 0
}

yolo_package_version() {
    "$1" -m pip show "$2" 2>/dev/null | sed -n 's/^Version: //p' | head -n 1 || true
}

# Reinstalls live boxes when the program is already here. A missing install stays missing.
# Update asks pip for the pinned packages and leaves model files whose checksums match.
# KVISION_YOLO_LIVE_FORCE=1 copies the model again.
update_yolo_live() {
    local py before_ncnn after_ncnn before_pillow after_pillow before_numpy after_numpy
    local before_models=0 after_models=0
    if ! python_venv_has_pip "$YOLO_LIVE_VENV"; then
        if [ -d "$YOLO_LIVE_VENV" ]; then
            remove_half_made_venv "$YOLO_LIVE_VENV" || true
        fi
        echo "YOLO26n live boxes are not installed. Nothing was downloaded."
        return 0
    fi
    if [ "${KVISION_YOLO_LIVE_FORCE:-}" = 1 ]; then
        echo "Reinstalling YOLO26n live boxes."
        if install_yolo_live && yolo_live_ready; then
            echo "YOLO26n live boxes are updated."
        else
            echo "YOLO26n live boxes did not update."
        fi
        return 0
    fi
    echo "Updating YOLO26n live boxes."
    py=$YOLO_LIVE_VENV/bin/python
    if yolo_live_models_match; then
        before_models=1
    fi
    before_ncnn=$(yolo_package_version "$py" ncnn)
    before_pillow=$(yolo_package_version "$py" pillow)
    before_numpy=$(yolo_package_version "$py" numpy)
    if install_yolo_live && yolo_live_ready; then
        after_ncnn=$(yolo_package_version "$py" ncnn)
        after_pillow=$(yolo_package_version "$py" pillow)
        after_numpy=$(yolo_package_version "$py" numpy)
        if yolo_live_models_match; then
            after_models=1
        fi
        if [ "$before_models" -eq 1 ] && [ "$after_models" -eq 1 ] \
            && [ "$before_ncnn" = "1.0.20261020" ] && [ "$after_ncnn" = "$before_ncnn" ] \
            && [ "$before_pillow" = "13.0.0" ] && [ "$after_pillow" = "$before_pillow" ] \
            && [ "$before_numpy" = "2.5.5" ] && [ "$after_numpy" = "$before_numpy" ]; then
            echo "YOLO26n live boxes are already current."
        else
            echo "YOLO26n live boxes are updated."
        fi
    else
        echo "YOLO26n live boxes did not update."
    fi
    return 0
}

# Installs live boxes from Settings. The other picture tools are left as they are.
install_missing_yolo_live() {
    if yolo_live_ready; then
        echo "YOLO26n live boxes are already installed."
        return 0
    fi
    echo "Installing YOLO26n live boxes."
    echo "The card holds the model only while the boxes are on. Closing KVision lets it go."
    if install_yolo_live && yolo_live_ready; then
        echo "YOLO26n live boxes are installed."
    else
        remember_yolo_live "YOLO26n live boxes did not install."
    fi
    return 0
}

# Asked on a fresh install and on --update, only when a discrete card is present
# and the model is missing. A no leaves the right-click row off.
offer_yolo_live() {
    if yolo_live_ready; then
        return 0
    fi
    if ! yolo_discrete_present; then
        return 0
    fi
    printf '\n\033[1;33mYOLO26n live boxes\033[0m\n'
    printf 'A discrete AMD or NVIDIA graphics card is present. Live boxes draw what YOLO26n sees on up to four cameras.\n'
    printf 'The card holds the model only while the boxes are on. Closing KVision lets it go. Turning every camera off lets it go after a few seconds.\n'
    printf 'No CUDA build and no ROCm are installed.\n'
    if confirm_yolo_live; then
        say "Installing YOLO26n live boxes"
        if ! install_yolo_live || ! yolo_live_ready; then
            remember_yolo_live "YOLO26n live boxes did not install."
        else
            echo "YOLO26n live boxes are installed."
        fi
    else
        printf 'The right-click YOLO26n Boxes row stays off. Install them later from Settings, Detection, Picture tools.\n'
    fi
    return 0
}

kvision_config_dir() {
    printf '%s/KVision' "${XDG_CONFIG_HOME:-$HOME/.config}"
}

picture_model_name_ok() {
    printf '%s\n' "$1" | grep -Eq '^[A-Za-z0-9][A-Za-z0-9_-]{0,127}$'
}

read_saved_picture_model() {
    local file line
    file=$(kvision_config_dir)/picture-model
    [ -f "$file" ] || return 1
    IFS= read -r line < "$file" || return 1
    line=${line%$'\r'}
    line=${line#"${line%%[![:space:]]*}"}
    line=${line%"${line##*[![:space:]]}"}
    picture_model_name_ok "$line" || return 1
    printf '%s\n' "$line"
}

read_index_picture_model() {
    local path
    path=$(kvision_config_dir)/logs/picture-index.dat
    [ -f "$path" ] || return 1
    python3 - "$path" <<'PY'
import re
import struct
import sys
name_ok = re.compile(r"^[A-Za-z0-9][A-Za-z0-9_-]{0,127}$")
with open(sys.argv[1], "rb") as handle:
    data = handle.read(512)
if len(data) < 12:
    sys.exit(1)
magic, version, nbytes = struct.unpack_from(">IiI", data, 0)
if magic != 0x4B565049 or version != 2:
    sys.exit(1)
if nbytes < 2 or nbytes % 2 or 12 + nbytes > len(data):
    sys.exit(1)
name = data[12:12 + nbytes].decode("utf-16-be")
if not name_ok.match(name):
    sys.exit(1)
sys.stdout.write(name)
PY
}

picture_model_allowlist() {
    if [ -n "${KVISION_MODEL_ALLOW:-}" ]; then
        cat "$KVISION_MODEL_ALLOW"
        return 0
    fi
    local py=$IMMICH_VENV/bin/python
    [ -x "$py" ] || return 1
    "$py" -c 'from immich_ml.models.constants import _OPENCLIP_MODELS
import sys
sys.stdout.write("\n".join(sorted(_OPENCLIP_MODELS)))
sys.stdout.write("\n")'
}

fetch_picture_chart() {
    local dest=$1
    if [ -n "${KVISION_MODEL_CHART:-}" ]; then
        cp -- "$KVISION_MODEL_CHART" "$dest"
        return 0
    fi
    fetch_url_named "$PICTURE_MODEL_PAGE" "$dest"
}

# Prints the menu. Writes "flag<TAB>number<TAB>name" to the third argument.
# The recommended row is the fastest model within 1.5 recall points of the best.
load_picture_model_menu() {
    python3 - "$1" "$2" "$3" <<'PY'
import re
import sys
from html.parser import HTMLParser

NAME = re.compile(r"^[A-Za-z0-9][A-Za-z0-9_-]{0,127}$")


class EnglishTable(HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.mode = None
        self.summary = ""
        self.in_english = False
        self.done = False
        self.cell = ""
        self.row = []
        self.rows = []

    def handle_starttag(self, tag, attrs):
        if self.done:
            return
        if tag == "summary":
            self.mode = "summary"
            self.summary = ""
        elif self.in_english and tag == "tr":
            self.row = []
        elif self.in_english and tag == "td":
            self.mode = "cell"
            self.cell = ""

    def handle_endtag(self, tag):
        if self.done:
            return
        if tag == "summary" and self.mode == "summary":
            self.in_english = self.summary.strip() == "English"
            self.mode = None
        elif tag == "td" and self.mode == "cell":
            self.row.append(" ".join(self.cell.split()))
            self.mode = None
        elif tag == "tr" and self.in_english and len(self.row) >= 5:
            self.rows.append(self.row[:5])
            self.row = []
        elif tag == "table" and self.in_english and self.rows:
            self.done = True
            self.in_english = False

    def handle_data(self, data):
        if self.mode == "summary":
            self.summary += data
        elif self.mode == "cell":
            self.cell += data


def main():
    chart, allow_path, out_path = sys.argv[1], sys.argv[2], sys.argv[3]
    allowed = set()
    with open(allow_path, encoding="utf-8") as handle:
        for line in handle:
            name = line.strip()
            if NAME.match(name):
                allowed.add(name)
    with open(chart, encoding="utf-8", errors="replace") as handle:
        text = handle.read()
    parser = EnglishTable()
    parser.feed(text)
    parsed = []
    for cells in parser.rows:
        name, memory_s, time_s, recall_s, pareto = cells[:5]
        if name not in allowed or "\u2705" not in pareto:
            continue
        try:
            memory = float(memory_s)
            elapsed = float(time_s)
            recall = float(recall_s)
        except ValueError:
            continue
        parsed.append((name, memory, elapsed, recall))
    if not parsed:
        return 1
    best = max(item[3] for item in parsed)
    band = [item for item in parsed if item[3] >= best - 1.5]
    band.sort(key=lambda item: (item[2], item[1]))
    winner = band[0][0]
    print("Picture search model")
    print("English test. Recall is how often the right picture ranks near the top.")
    print("Time is one picture after the model is loaded, measured on a 7800X3D.")
    print("Memory is the peak for that test. This computer will differ.")
    print()
    print(f"  {'#':>2}  {'Model':<38} {'Recall':>7} {'Time':>8} {'Memory':>9}")
    with open(out_path, "w", encoding="utf-8") as handle:
        for index, (name, memory, elapsed, recall) in enumerate(parsed, start=1):
            mark = "  recommended" if name == winner else ""
            print(f"  {index:2d}  {name:<38} {recall:.1f}% {elapsed:>6.1f} ms {round(memory):>5.0f} MiB{mark}")
            handle.write(f"{1 if name == winner else 0}\t{index}\t{name}\n")
    return 0


sys.exit(main())
PY
}

write_picture_model() {
    local dir file tmp
    dir=$(kvision_config_dir)
    mkdir -p "$dir"
    file=$dir/picture-model
    tmp=$file.tmp
    printf '%s\n' "$1" > "$tmp"
    mv -f "$tmp" "$file"
}

model_is_allowed() {
    local name=$1 allow=$2 allow_ok=$3
    if [ "$allow_ok" -eq 0 ]; then
        return 0
    fi
    grep -Fxq -- "$name" "$allow"
}

note_picture_index() {
    local chosen=$1 indexed=""
    if indexed=$(read_index_picture_model 2>/dev/null); then
        true
    fi
    if [ "$indexed" = "$chosen" ]; then
        PICTURE_INDEX_NOTE="Saved pictures are already indexed with this model.
Open Settings, choose Detection, and under Picture tools press Index saved pictures to describe pictures saved since then."
    else
        PICTURE_INDEX_NOTE="AI search needs the saved pictures indexed before it can be used.
Open Settings, choose Detection, and under Picture tools press Index saved pictures."
    fi
}

download_picture_model() {
    local name=$1
    if [ "${KVISION_MODEL_DOWNLOAD:-}" = "skip" ]; then
        return 0
    fi
    local py=$IMMICH_VENV/bin/python
    if [ ! -x "$py" ]; then
        return 0
    fi
    if "$py" - "$name" <<'PY'
import sys
from immich_ml.models.clip.textual import OpenClipTextualEncoder
from immich_ml.models.clip.visual import OpenClipVisualEncoder
name = sys.argv[1]
OpenClipVisualEncoder(name).download()
OpenClipTextualEncoder(name).download()
PY
    then
        echo "The picture model weights are installed."
        return 0
    fi
    PICTURE_MODEL_NOTE="The picture model weights were not downloaded."
    echo "$PICTURE_MODEL_NOTE"
    return 0
}

keep_picture_model() {
    local name=$1
    note_picture_index "$name"
    download_picture_model "$name"
}

# Asks only when no usable choice is saved and the picture index does not
# already name one. A saved name is kept, including on --update.
offer_picture_model() {
    immich_ready || return 0
    local allow chart menu allow_ok=0 saved="" indexed=""
    allow=$(mktemp)
    chart=$(mktemp)
    menu=$(mktemp)
    if picture_model_allowlist > "$allow"; then
        allow_ok=1
    fi
    if saved=$(read_saved_picture_model) && model_is_allowed "$saved" "$allow" "$allow_ok"; then
        keep_picture_model "$saved"
        rm -f "$allow" "$chart" "$menu"
        return 0
    fi
    if indexed=$(read_index_picture_model 2>/dev/null) && model_is_allowed "$indexed" "$allow" "$allow_ok"; then
        write_picture_model "$indexed"
        echo "Picture search model is already $indexed."
        keep_picture_model "$indexed"
        rm -f "$allow" "$chart" "$menu"
        return 0
    fi
    local menu_ok=0
    if [ "$allow_ok" -eq 1 ] && fetch_picture_chart "$chart" && [ -s "$chart" ]; then
        if load_picture_model_menu "$chart" "$allow" "$menu"; then
            menu_ok=1
        fi
    fi
    local chosen="" recommended_n="" recommended_name=""
    if [ "$menu_ok" -eq 1 ]; then
        recommended_n=$(awk -F '\t' '$1 == 1 { print $2; exit }' "$menu")
        recommended_name=$(awk -F '\t' '$1 == 1 { print $3; exit }' "$menu")
        printf '\nPress Enter for %s.\n' "$recommended_n"
        local pick=""
        if [ -n "${KVISION_MODEL_CHOICE:-}" ]; then
            pick=$KVISION_MODEL_CHOICE
        elif [ -t 0 ]; then
            printf 'Choice: '
            IFS= read -r pick || pick=""
        fi
        chosen=$recommended_name
        local final_n=$recommended_n
        case "$pick" in
            '' ) ;;
            *[!0-9]*)
                echo "That choice is not in the list. Using $recommended_n."
                ;;
            *)
                pick=$((10#$pick))
                local found
                found=$(awk -F '\t' -v n="$pick" '$2 == n { print $3; exit }' "$menu")
                if [ -n "$found" ]; then
                    chosen=$found
                    final_n=$pick
                else
                    echo "That choice is not in the list. Using $recommended_n."
                fi
                ;;
        esac
        echo "Using $final_n."
    else
        chosen=$PICTURE_MODEL_FALLBACK
        if [ "$allow_ok" -eq 1 ] && ! grep -Fxq -- "$chosen" "$allow"; then
            echo "The picture package cannot load $PICTURE_MODEL_FALLBACK."
            rm -f "$allow" "$chart" "$menu"
            return 0
        fi
        if [ "$allow_ok" -eq 1 ]; then
            echo "The published model test could not be read. Using $chosen."
        else
            echo "Using $chosen."
        fi
    fi
    write_picture_model "$chosen"
    keep_picture_model "$chosen"
    rm -f "$allow" "$chart" "$menu"
}

# Runs after KVision itself is installed. A missing tool is offered, then
# installed on a yes. A no leaves them for Settings. A failed install prints
# the manual steps. A picture model is chosen once natural language picture
# search is installed.
offer_picture_tools() {
    local need_up=0 need_im=0 need_other=0 why=""
    if ! upscayl_ready; then
        need_up=1
        if upscayl_bin_path >/dev/null; then
            why="The Upscayl photo model was not found."
        else
            why="Upscayl was not found."
        fi
    fi
    if ! immich_ready; then
        need_im=1
    fi
    if ! other_score_ready; then
        need_other=1
    fi
    if [ "$need_up" -eq 0 ] && [ "$need_im" -eq 0 ] && [ "$need_other" -eq 0 ]; then
        offer_picture_model
        offer_yolo_live
        return 0
    fi
    printf '\n\033[1;33mPicture tools\033[0m\n'
    printf 'KVision is installed. '
    if [ "$need_up" -eq 1 ] && [ "$need_im" -eq 1 ]; then
        printf 'Upscayl and the natural language picture search are not installed, so Enhance stays off and AI search stays off.\n'
    elif [ "$need_up" -eq 1 ]; then
        printf 'Upscayl is not installed, so Enhance on a detection picture stays off.\n'
    elif [ "$need_im" -eq 1 ]; then
        printf 'The natural language picture search is not installed, so AI search stays off.\n'
    elif [ "$need_other" -eq 1 ]; then
        printf 'The "Other" picture detector is not installed.\n'
    else
        printf '\n'
    fi
    if [ "$need_up" -eq 1 ]; then
        printf '%s\nDetection picture enhancement will not be available.\n' "$why"
    fi
    if [ "$need_im" -eq 1 ]; then
        printf 'The natural language picture search is not running.\n'
    fi
    if [ "$need_other" -eq 1 ]; then
        if [ "$need_up" -eq 1 ] || [ "$need_im" -eq 1 ]; then
            printf 'The "Other" picture detector is not installed.\n'
        fi
        printf 'Install it to keep pictures from being labeled "Other". A picture the camera called "Other" is sorted into Human, Vehicle, or Animal when it can tell.\n'
    fi
    printf 'Cameras are unaffected.\n'
    if confirm_picture_install; then
        if [ "$need_up" -eq 1 ]; then
            say "Installing Upscayl"
            if ! install_upscayl || ! upscayl_ready; then
                remember_upscayl "Upscayl did not install. $why"
            else
                echo "Upscayl is installed."
            fi
        fi
        if [ "$need_im" -eq 1 ]; then
            say "Installing the natural language picture search"
            if ! install_immich || ! immich_ready; then
                remember_immich "The natural language picture search did not install."
            else
                echo "The natural language picture search is running."
            fi
        fi
        if [ "$need_other" -eq 1 ]; then
            say "Installing the \"Other\" picture detector"
            if ! install_other_score || ! other_score_ready; then
                remember_other "The \"Other\" picture detector did not install."
            else
                echo "The \"Other\" picture detector is installed."
            fi
        fi
    else
        printf 'Install them later from Settings, Detection, Picture tools.\n'
    fi
    if immich_ready; then
        offer_picture_model
    fi
    offer_yolo_live
}

finish() {
    local version yver
    version=$("$ROOT/build/kvision" --version 2>/dev/null | head -n1 || true)
    say "Done${version:+: $version}"
    echo "Open KVision from your applications menu (search for \"KVision\"), or run:"
    echo "    $ROOT/kvision"
    echo
    echo "Tip: when you add a Hikvision recorder, set RTSP Transport to TCP if video stutters or fails."
    echo "Keep this folder where it is; the menu entry points to it."
    if [ "$NO_YOUTUBE" -eq 1 ]; then
        echo "yt-dlp was not downloaded (--no-youtube)."
    elif [ -x "$YTDLP_BIN" ] && [ ! -L "$YTDLP_BIN" ]; then
        yver=$("$YTDLP_BIN" --version 2>/dev/null | head -n 1 || true)
        echo "YouTube uses $YTDLP_BIN${yver:+ ($yver)}."
    fi
    if [ -n "$YOUTUBE_PLAYER_NOTE" ]; then
        echo "$YOUTUBE_PLAYER_NOTE"
    fi
    if [ -n "$NVIDIA_VAAPI_NOTE" ]; then
        echo
        echo "$NVIDIA_VAAPI_NOTE"
    fi
    if [ -n "$UPSCAYL_NOTE" ]; then
        echo
        echo "$UPSCAYL_NOTE"
    fi
    if [ -n "$IMMICH_NOTE" ]; then
        echo
        echo "$IMMICH_NOTE"
    fi
    if [ -n "$OTHER_NOTE" ]; then
        echo
        echo "$OTHER_NOTE"
    fi
    if [ -n "$PICTURE_MODEL_NOTE" ]; then
        echo
        printf '%s\n' "$PICTURE_MODEL_NOTE"
    fi
    if [ -n "$PICTURE_INDEX_NOTE" ]; then
        echo
        printf '%s\n' "$PICTURE_INDEX_NOTE"
    fi
    if [ -n "$YOLO_LIVE_NOTE" ]; then
        echo
        echo "$YOLO_LIVE_NOTE"
    fi
}

do_update() {
    check_system
    [ -d "$ROOT/.git" ] || fail "This folder is not a git clone, so it cannot update itself. Download the newest release from https://github.com/optio50/KVision/releases instead."
    if ! git -C "$ROOT" diff --quiet || ! git -C "$ROOT" diff --cached --quiet; then
        fail "You have local changes in this folder. Commit or discard them, then run --update again."
    fi
    # A release install is a detached tag. Pull only works on a branch, so return
    # to the master branch this clone already has, then fast-forward as usual.
    # Someone already on master, or on another branch, is left there.
    # Settings sets KVISION_UPDATE_MASTER, and that run switches to master.
    local started branch
    started=$(installer_hash "$ROOT/install.sh")
    branch=$(git -C "$ROOT" symbolic-ref -q --short HEAD || true)
    if [ -z "$branch" ]; then
        say "This folder is on a release tag. Switching back to master"
        git -C "$ROOT" checkout master || fail "Could not switch to master. From this folder run: git checkout master"
        maybe_restart_installer "$started"
    elif [ "${KVISION_UPDATE_MASTER:-}" = 1 ] && [ "$branch" != "master" ]; then
        say "Switching to master"
        git -C "$ROOT" checkout master || fail "Could not switch to master. From this folder run: git checkout master"
        maybe_restart_installer "$started"
    fi
    say "Fetching the latest version"
    git -C "$ROOT" pull --ff-only || fail "Could not update. Check your internet connection."
    maybe_restart_installer "$started"
    install_dependencies
    warn_nvidia_decode
    build
    ensure_ytdlp update
    add_menu_entry
    restart_background_logger
    offer_picture_tools
    finish
}

# True when $1 is one picture-tool directory this uninstaller is allowed to delete.
# A symlink that points somewhere else is refused. Settings and saved pictures are not in this list.
picture_tool_dest_ok() {
    local dest=$1 real home cache creal
    [ -n "${HOME:-}" ] || return 1
    home=$(readlink -f "$HOME" 2>/dev/null || true)
    [ -n "$home" ] && [ "$home" != "/" ] || return 1
    case "$dest" in
        "$HOME"/.local/share/kvision/upscayl|\
        "$HOME"/.local/share/kvision/immich-ml|\
        "$HOME"/.local/share/kvision/other-score|\
        "$HOME"/.local/share/kvision/yolo-live|\
        "${XDG_CACHE_HOME:-$HOME/.cache}/immich_ml")
            ;;
        *)
            return 1
            ;;
    esac
    if [ ! -e "$dest" ] && [ ! -L "$dest" ]; then
        return 0
    fi
    real=$(readlink -f "$dest" 2>/dev/null || true)
    [ -n "$real" ] && [ "$real" != "/" ] && [ "$real" != "$home" ] || return 1
    case "$real" in
        "$home"/.local/share/kvision/upscayl|"$home"/.local/share/kvision/upscayl/*|\
        "$home"/.local/share/kvision/immich-ml|"$home"/.local/share/kvision/immich-ml/*|\
        "$home"/.local/share/kvision/other-score|"$home"/.local/share/kvision/other-score/*|\
        "$home"/.local/share/kvision/yolo-live|"$home"/.local/share/kvision/yolo-live/*)
            return 0
            ;;
    esac
    cache=${XDG_CACHE_HOME:-$HOME/.cache}
    creal=$(readlink -f "$cache" 2>/dev/null || true)
    [ -n "$creal" ] && [ "$creal" != "/" ] || return 1
    case "$real" in
        "$creal"/immich_ml|"$creal"/immich_ml/*) return 0 ;;
    esac
    return 1
}

# Asks for administrator permission for the files in "$@".
# A terminal run uses sudo's own prompt. Settings sets KVISION_REMOVE_GUI and,
# after its dialog, KVISION_SUDO_STDIN. The password is sudo's input, not an argument.
# This does not open a dialog program.
picture_sudo() {
    local pass rc=0
    if ! command -v sudo >/dev/null 2>&1; then
        echo "sudo is not available, so this picture tool was left in place."
        return 1
    fi
    if [ "${KVISION_SUDO_STDIN:-}" = 1 ]; then
        IFS= read -r pass || true
        if [ -z "${pass:-}" ]; then
            echo "The password was not entered. This picture tool was left in place."
            return 1
        fi
        printf '%s\n' "$pass" | sudo -S -p '' -- "$@" || rc=$?
        pass=
        return "$rc"
    fi
    if [ "${KVISION_REMOVE_GUI:-}" = 1 ]; then
        echo "PICTURE_TOOLS_NEED_PASSWORD"
        echo "Administrator permission is needed to remove the remaining files."
        return 1
    fi
    if [ -t 0 ]; then
        printf '%s\n' "Some files can only be removed with administrator permission. Enter your password at the prompt. KVision, your settings, and your saved pictures stay."
        sudo -- "$@" || return $?
        return 0
    fi
    echo "Some files need administrator permission. Run this again in a terminal and enter the password there."
    return 1
}

# Removes the directories named in "$@". Sets REMOVE_FOUND and REMOVE_LEFT.
remove_listed_dirs() {
    local dest prior=${REMOVE_FOUND:-0} prior_left=${REMOVE_LEFT:-0}
    local -a stuck safe
    REMOVE_FOUND=0
    REMOVE_LEFT=0
    stuck=()
    for dest in "$@"; do
        if [ -e "$dest" ] || [ -L "$dest" ]; then
            REMOVE_FOUND=1
        fi
        if ! picture_tool_dest_ok "$dest"; then
            echo "Refusing to remove $dest."
            if [ -e "$dest" ] || [ -L "$dest" ]; then
                REMOVE_LEFT=1
            fi
            continue
        fi
        if [ ! -e "$dest" ] && [ ! -L "$dest" ]; then
            continue
        fi
        rm -rf -- "$dest" 2>/dev/null || true
        if [ -e "$dest" ] || [ -L "$dest" ]; then
            stuck+=("$dest")
        fi
    done
    if [ "$prior" -eq 1 ]; then
        REMOVE_FOUND=1
    fi
    if [ "$prior_left" -eq 1 ]; then
        REMOVE_LEFT=1
    fi
    if [ "${#stuck[@]}" -eq 0 ]; then
        return 0
    fi
    safe=()
    for dest in "${stuck[@]}"; do
        if picture_tool_dest_ok "$dest"; then
            safe+=("$dest")
        fi
    done
    if [ "${#safe[@]}" -gt 0 ]; then
        picture_sudo rm -rf -- "${safe[@]}" || true
    fi
    for dest in "${stuck[@]}"; do
        if [ -e "$dest" ] || [ -L "$dest" ]; then
            REMOVE_LEFT=1
        fi
    done
}

kill_picture_processes() {
    local pid exe
    for pid in $(pgrep -f 'immich_ml.main:app' 2>/dev/null || true); do
        exe=$(readlink -f "/proc/$pid/exe" 2>/dev/null || true)
        case "$exe" in
            "$IMMICH_VENV"/bin/python|"$IMMICH_VENV"/bin/python3)
                kill "$pid" 2>/dev/null || true
                ;;
        esac
    done
}

remove_upscayl_tool() {
    REMOVE_FOUND=0
    REMOVE_LEFT=0
    remove_listed_dirs "$UPSCAYL_HOME"
    if [ "$REMOVE_FOUND" -eq 0 ]; then
        echo "Upscayl is not installed."
        return 0
    fi
    if [ "$REMOVE_LEFT" -eq 1 ]; then
        echo "Upscayl could not be removed."
        return 1
    fi
    echo "Upscayl was removed. KVision, your settings, and your saved pictures were left alone."
}

remove_picture_search_tool() {
    local stopped=0
    REMOVE_FOUND=0
    REMOVE_LEFT=0
    if [ -f "$PICTURE_UNIT" ] && grep -q 'immich_ml.main:app' "$PICTURE_UNIT"; then
        stopped=1
        if command -v systemctl >/dev/null 2>&1; then
            systemctl --user disable --now kvision-picture.service >/dev/null 2>&1 || true
        fi
        rm -f -- "$PICTURE_UNIT" 2>/dev/null || true
        if [ -f "$PICTURE_UNIT" ]; then
            echo "Natural language picture search is still registered."
            REMOVE_LEFT=1
        else
            echo "Natural language picture search was stopped."
        fi
    fi
    kill_picture_processes
    remove_listed_dirs "$IMMICH_HOME" "${XDG_CACHE_HOME:-$HOME/.cache}/immich_ml"
    if [ "$stopped" -eq 1 ]; then
        REMOVE_FOUND=1
    fi
    if [ "$REMOVE_FOUND" -eq 0 ]; then
        echo "Natural language picture search is not installed."
        return 0
    fi
    if [ "$REMOVE_LEFT" -eq 1 ] || { [ "$stopped" -eq 1 ] && [ -f "$PICTURE_UNIT" ]; }; then
        echo "Natural language picture search could not be removed."
        return 1
    fi
    echo "Natural language picture search was removed. KVision, your settings, and your saved pictures were left alone."
}

remove_other_tool() {
    REMOVE_FOUND=0
    REMOVE_LEFT=0
    remove_listed_dirs "$OTHER_HOME"
    if [ "$REMOVE_FOUND" -eq 0 ]; then
        echo "The \"Other\" picture detector is not installed."
        return 0
    fi
    if [ "$REMOVE_LEFT" -eq 1 ]; then
        echo "The \"Other\" picture detector could not be removed."
        return 1
    fi
    echo "The \"Other\" picture detector was removed. KVision, your settings, and your saved pictures were left alone."
}

remove_yolo_live_tool() {
    REMOVE_FOUND=0
    REMOVE_LEFT=0
    remove_listed_dirs "$YOLO_LIVE_HOME"
    if [ "$REMOVE_FOUND" -eq 0 ]; then
        echo "YOLO26n live boxes are not installed."
        return 0
    fi
    if [ "$REMOVE_LEFT" -eq 1 ]; then
        echo "YOLO26n live boxes could not be removed."
        return 1
    fi
    echo "YOLO26n live boxes were removed. KVision, your settings, and your saved pictures were left alone."
}

do_uninstall() {
    say "Removing the menu entry and build files"
    rm -f "$DESKTOP_FILE" "$ICON_FILE"
    remove_owned_ytdlp
    rm -rf "$ROOT/build" "$LOG"
    command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$(dirname "$DESKTOP_FILE")" 2>/dev/null || true
    stop_picture_service
    echo "Removed. This folder and your settings (~/.config/KVision) were left alone."
    echo "Picture tools stay as they are. Settings, Detection, Picture tools removes one tool at a time. From a terminal: ./install.sh --remove-upscayl, ./install.sh --remove-picture, ./install.sh --remove-other, or ./install.sh --remove-yolo-live."
    echo "To remove KVision completely, delete this folder too."
}

action=
for arg in "$@"; do
    case "$arg" in
        --no-youtube) NO_YOUTUBE=1 ;;
        --update|--uninstall|--remove-upscayl|--remove-picture|--remove-other|--yolo-live|--remove-yolo-live|-h|--help)
            [ -z "$action" ] || { usage; exit 2; }
            action=$arg
            ;;
        *) usage; exit 2 ;;
    esac
done

# A test sets this and stops before packages or the build. A normal run leaves it unset.
if [ "${KVISION_CHECK:-}" = "picture-model" ]; then
    offer_picture_model
    if [ -n "${PICTURE_INDEX_NOTE:-}" ]; then
        printf '\n%s\n' "$PICTURE_INDEX_NOTE"
    fi
    exit 0
fi
if [ "${KVISION_CHECK:-}" = "upscayl" ]; then
    offer_picture_tools
    exit 0
fi
if [ "${KVISION_CHECK:-}" = "update-upscayl" ]; then
    update_upscayl
    exit 0
fi
if [ "${KVISION_CHECK:-}" = "update-picture" ]; then
    update_picture_service
    exit 0
fi
if [ "${KVISION_CHECK:-}" = "update-other" ]; then
    update_other_score
    exit 0
fi
if [ "${KVISION_CHECK:-}" = "install-upscayl" ]; then
    install_missing_upscayl
    exit 0
fi
if [ "${KVISION_CHECK:-}" = "install-picture" ]; then
    install_missing_picture
    exit 0
fi
if [ "${KVISION_CHECK:-}" = "install-other" ]; then
    install_missing_other
    exit 0
fi
if [ "${KVISION_CHECK:-}" = "remove-upscayl" ]; then
    remove_upscayl_tool || exit $?
    exit 0
fi
if [ "${KVISION_CHECK:-}" = "remove-picture" ]; then
    remove_picture_search_tool || exit $?
    exit 0
fi
if [ "${KVISION_CHECK:-}" = "remove-other" ]; then
    remove_other_tool || exit $?
    exit 0
fi
if [ "${KVISION_CHECK:-}" = "yolo-live" ]; then
    offer_yolo_live
    exit 0
fi
if [ "${KVISION_CHECK:-}" = "update-yolo" ]; then
    update_yolo_live
    exit 0
fi
if [ "${KVISION_CHECK:-}" = "install-yolo" ]; then
    install_missing_yolo_live
    exit 0
fi
if [ "${KVISION_CHECK:-}" = "remove-yolo-live" ]; then
    remove_yolo_live_tool || exit $?
    exit 0
fi

case "$action" in
    "")          check_system; install_dependencies; warn_nvidia_decode; build; ensure_ytdlp install; add_menu_entry; offer_picture_tools; finish ;;
    --update)    do_update ;;
    --uninstall) do_uninstall ;;
    --remove-upscayl) check_system; remove_upscayl_tool ;;
    --remove-picture) check_system; remove_picture_search_tool ;;
    --remove-other)   check_system; remove_other_tool ;;
    --yolo-live)      check_system; install_missing_yolo_live ;;
    --remove-yolo-live) check_system; remove_yolo_live_tool ;;
    -h|--help)   usage ;;
esac
