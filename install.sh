#!/usr/bin/env bash
# KVision installer for Debian, Ubuntu and Linux Mint.
#
#   ./install.sh              install dependencies, build, add yt-dlp for YouTube, add a menu entry
#   ./install.sh --update     pull the latest version, start this script again if it changed, rebuild, update KVision's yt-dlp, refresh the menu entry, restart the background logger
#   ./install.sh --uninstall  remove the menu entry, KVision's yt-dlp, and the build (keeps this folder and your settings)
#   ./install.sh --no-youtube skip the yt-dlp download (can be combined with --update)
#
# Only the dependency step uses sudo. KVision itself is installed for the current user.
# A yt-dlp you already have is left alone. The download is the official standalone
# binary in ~/.local/share/kvision/. If that download fails, KVision still installs.
# The mpv library is only for YouTube in Watch TV. If it cannot be installed,
# KVision still installs and says so. Cameras are unaffected.
# An NVIDIA card is only reported. The proprietary driver and nvidia-vaapi-driver
# are not installed. Intel and AMD need nothing from this check.
# Upscayl is not installed by this script. If upscayl-bin or the Standard photo
# model is missing, the installer says detection picture enhancement will not
# be available and how to add them. Cameras are unaffected.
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
# Printed again at the end when Upscayl or the Standard photo model is missing.
UPSCAYL_NOTE=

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
    sudo apt-get update
    sudo apt-get install -y "${missing[@]}" || fail "Package installation failed. Check your internet connection and that the 'universe' repository is enabled (sudo add-apt-repository universe), then run ./install.sh again."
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
        if ! sudo apt-get install -y "${missing[@]}"; then
            YOUTUBE_PLAYER_NOTE="YouTube in Watch TV was left out. The mpv library did not install. KVision is installed. Cameras are unaffected."
            echo "$YOUTUBE_PLAYER_NOTE"
            return 0
        fi
    fi
    if ! command -v pkg-config >/dev/null 2>&1 || ! pkg-config --exists mpv; then
        YOUTUBE_PLAYER_NOTE="YouTube in Watch TV was left out. The mpv library was not found. KVision is installed. Cameras are unaffected."
        echo "$YOUTUBE_PLAYER_NOTE"
    fi
}

build() {
    say "Building KVision. This takes a few minutes the first time; please wait"
    {
        cmake -S "$ROOT" -B "$ROOT/build" -DCMAKE_BUILD_TYPE=Release
        cmake --build "$ROOT/build" -j"$(nproc)"
    } >"$LOG" 2>&1 || {
        tail -n 25 "$LOG" >&2
        fail "The build failed. The full log is in $LOG"
    }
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

fetch_url() {
    local url=$1 dest=$2
    if command -v curl >/dev/null 2>&1; then
        curl -fL --retry 3 --retry-delay 2 --connect-timeout 20 -o "$dest" "$url"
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
# for the Standard model beside that program. A miss is a note. This script
# does not download Upscayl.
warn_upscayl() {
    local bin="" candidate parent dir
    if candidate=$(command -v upscayl-bin 2>/dev/null); then
        if [ -f "$candidate" ] && [ -x "$candidate" ]; then
            bin=$candidate
        fi
    fi
    if [ -z "$bin" ]; then
        for candidate in "$ROOT/build/upscayl-bin" "$HOME/.local/share/kvision/upscayl/upscayl-bin"; do
            if [ -f "$candidate" ] && [ -x "$candidate" ]; then
                bin=$candidate
                break
            fi
        done
    fi
    if [ -n "$bin" ]; then
        parent=$(dirname -- "$bin")
        for dir in "$parent/models" "$parent" "$HOME/.local/share/kvision/upscayl/models" "$ROOT/build/models"; do
            if [ -f "$dir/upscayl-standard-4x.param" ] && [ -f "$dir/upscayl-standard-4x.bin" ]; then
                return 0
            fi
        done
    fi
    local why
    if [ -z "$bin" ]; then
        why="Upscayl was not found."
    else
        why="The Upscayl photo model was not found."
    fi
    UPSCAYL_NOTE="Detection picture enhancement will not be available. $why

Download the Linux command-line build from https://github.com/upscayl/upscayl-ncnn/releases and unpack upscayl-bin. Then run:

    mkdir -p ~/.local/share/kvision/upscayl/models
    cp upscayl-bin ~/.local/share/kvision/upscayl/
    chmod +x ~/.local/share/kvision/upscayl/upscayl-bin

Download upscayl-standard-4x.param and upscayl-standard-4x.bin from https://github.com/upscayl/upscayl/tree/main/resources/models and put both files in ~/.local/share/kvision/upscayl/models. High fidelity is high-fidelity-4x, and Fast is upscayl-lite-4x. Those two are optional and go in the same folder. KVision does not install Upscayl. Cameras are unaffected. The manual's Installation section says the same thing."
    printf '\n\033[1;33mDetection picture enhancement\033[0m\n%s\n' "$UPSCAYL_NOTE"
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
    local started
    started=$(installer_hash "$ROOT/install.sh")
    if ! git -C "$ROOT" symbolic-ref -q HEAD >/dev/null; then
        say "This folder is on a release tag. Switching back to master"
        git -C "$ROOT" checkout master || fail "Could not switch to master. From this folder run: git checkout master"
        maybe_restart_installer "$started"
    fi
    say "Fetching the latest version"
    git -C "$ROOT" pull --ff-only || fail "Could not update. Check your internet connection."
    maybe_restart_installer "$started"
    install_dependencies
    warn_nvidia_decode
    warn_upscayl
    build
    ensure_ytdlp update
    add_menu_entry
    restart_background_logger
    finish
}

do_uninstall() {
    say "Removing the menu entry and build files"
    rm -f "$DESKTOP_FILE" "$ICON_FILE"
    remove_owned_ytdlp
    rm -rf "$ROOT/build" "$LOG"
    command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$(dirname "$DESKTOP_FILE")" 2>/dev/null || true
    echo "Removed. This folder and your settings (~/.config/KVision) were left alone."
    echo "To remove KVision completely, delete this folder too."
}

action=
for arg in "$@"; do
    case "$arg" in
        --no-youtube) NO_YOUTUBE=1 ;;
        --update|--uninstall|-h|--help)
            [ -z "$action" ] || { usage; exit 2; }
            action=$arg
            ;;
        *) usage; exit 2 ;;
    esac
done

# A test sets this and stops before packages or the build. A normal run leaves it unset.
if [ "${KVISION_CHECK:-}" = "upscayl" ]; then
    warn_upscayl
    exit 0
fi

case "$action" in
    "")          check_system; install_dependencies; warn_nvidia_decode; warn_upscayl; build; ensure_ytdlp install; add_menu_entry; finish ;;
    --update)    do_update ;;
    --uninstall) do_uninstall ;;
    -h|--help)   usage ;;
esac
