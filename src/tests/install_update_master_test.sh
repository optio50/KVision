#!/usr/bin/env bash
# Settings asks for an update onto master, with the build printed as it runs.
# A terminal update still leaves another branch alone and keeps the build quiet.
# A dirty folder is refused. A missing package from Settings asks instead of waiting.
set -euo pipefail

root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
base=$(mktemp -d)
trap 'rm -rf "$base"' EXIT

mkdir -p "$base/bin" "$base/home" "$base/pci"
: > "$base/apt.log"
: > "$base/sudo.log"
: > "$base/sudo.secret"

cat > "$base/bin/dpkg-query" <<'EOF'
#!/bin/sh
if [ "${DPKG_MODE:-installed}" = missing ]; then
    echo not-installed
else
    echo installed
fi
EOF
cat > "$base/bin/apt-get" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$APT_LOG"
EOF
cat > "$base/bin/sudo" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$SUDO_LOG"
if [ "$1" = "-n" ]; then
    exit 1
fi
if [ "$1" = "-S" ]; then
    IFS= read -r pw || true
    printf '%s\n' "$pw" >> "$SUDO_SECRET"
    while [ $# -gt 0 ]; do
        if [ "$1" = "--" ]; then
            shift
            break
        fi
        shift
    done
    "$@"
    exit $?
fi
"$@"
EOF
cat > "$base/bin/cmake" <<'EOF'
#!/bin/sh
echo cmake-configure
if [ "$1" = "--build" ]; then
    echo cmake-build
    mkdir -p "$2"
    printf '%s\n' '#!/bin/sh' 'echo test-version' > "$2/kvision"
    chmod +x "$2/kvision"
fi
EOF
cat > "$base/bin/nproc" <<'EOF'
#!/bin/sh
echo 1
EOF
cat > "$base/bin/systemctl" <<'EOF'
#!/bin/sh
exit 1
EOF
chmod +x "$base/bin/"*

prepare() {
    local name=$1
    local origin="$base/origin-$name"
    local work="$base/work-$name"
    mkdir -p "$origin/src" "$origin/images"
    printf 'x\n' > "$origin/images/256.png"
    printf 'cmake_minimum_required(VERSION 3.16)\nproject(kvision-test)\n' > "$origin/CMakeLists.txt"
    : > "$origin/src/.keep"
    printf 'start\n' > "$origin/NOTE"
    cp "$root/install.sh" "$origin/install.sh"
    chmod +x "$origin/install.sh"
    git -C "$origin" init -b master
    git -C "$origin" config user.name Test
    git -C "$origin" config user.email test@example.com
    git -C "$origin" add install.sh CMakeLists.txt src images NOTE
    git -C "$origin" commit -q -m 'Start'
    git clone -q "$origin" "$work"
    git -C "$work" config user.name Test
    git -C "$work" config user.email test@example.com
}

run_update() {
    local work=$1
    shift
    : > "$base/apt.log"
    : > "$base/sudo.log"
    : > "$base/sudo.secret"
    env HOME="$base/home" \
        PATH="$base/bin:/usr/bin:/bin" \
        XDG_DATA_HOME="$base/home/.local/share" \
        KVISION_PCI_DEVICES="$base/pci" \
        KVISION_PICTURE_SERVICE=missing \
        KVISION_OTHER_SCORE=missing \
        KVISION_INSTALL_EXTRAS=no \
        GIT_TERMINAL_PROMPT=0 \
        APT_LOG="$base/apt.log" \
        SUDO_LOG="$base/sudo.log" \
        SUDO_SECRET="$base/sudo.secret" \
        DPKG_MODE="${DPKG_MODE:-installed}" \
        "$@" \
        "$work/install.sh" --no-youtube --update
}

prepare switch
git -C "$base/work-switch" checkout -q -b side
printf 'from-master\n' >> "$base/origin-switch/NOTE"
git -C "$base/origin-switch" add NOTE
git -C "$base/origin-switch" commit -q -m 'Master files'
run_update "$base/work-switch" \
    KVISION_UPDATE_MASTER=1 KVISION_SHOW_BUILD=1 KVISION_UPDATE_GUI=1 \
    >"$base/out" 2>"$base/err"
[ "$(git -C "$base/work-switch" symbolic-ref --short HEAD)" = master ]
grep -q from-master "$base/work-switch/NOTE"
grep -q 'Switching to master' "$base/out"
grep -q cmake-build "$base/out"
grep -q 'Fetching the latest version' "$base/out"

prepare stay
git -C "$base/work-stay" checkout -q -b side
git -C "$base/work-stay" push -q -u origin side
git -C "$base/origin-stay" checkout -q side
printf 'from-side\n' >> "$base/origin-stay/NOTE"
git -C "$base/origin-stay" add NOTE
git -C "$base/origin-stay" commit -q -m 'Side files'
git -C "$base/origin-stay" checkout -q master
run_update "$base/work-stay" >"$base/out" 2>"$base/err"
[ "$(git -C "$base/work-stay" symbolic-ref --short HEAD)" = side ]
grep -q from-side "$base/work-stay/NOTE"
if grep -q 'Switching to master' "$base/out"; then
    echo "A terminal update switched to master."
    exit 1
fi
if grep -q cmake-build "$base/out" "$base/err"; then
    echo "A terminal update printed the build."
    exit 1
fi
grep -q cmake-build "$base/work-stay/install.log"

prepare dirty
git -C "$base/work-dirty" checkout -q -b side
printf 'dirty\n' >> "$base/work-dirty/CMakeLists.txt"
set +e
run_update "$base/work-dirty" KVISION_UPDATE_MASTER=1 KVISION_SHOW_BUILD=1 \
    >"$base/out" 2>"$base/err"
code=$?
set -e
[ "$code" -ne 0 ]
[ "$(git -C "$base/work-dirty" symbolic-ref --short HEAD)" = side ]
grep -q 'local changes' "$base/err"
if grep -q cmake-build "$base/out" "$base/err"; then
    echo "A dirty folder was built."
    exit 1
fi

prepare ask
export DPKG_MODE=missing
set +e
run_update "$base/work-ask" KVISION_UPDATE_GUI=1 KVISION_SHOW_BUILD=1 \
    >"$base/out" 2>"$base/err"
code=$?
set -e
[ "$code" -eq 2 ]
grep -q KVISION_NEEDS_PASSWORD "$base/out"
if [ -s "$base/apt.log" ]; then
    echo "Packages were installed before the password was asked for."
    exit 1
fi
if grep -q cmake-build "$base/out" "$base/err"; then
    echo "The build ran before the password was asked for."
    exit 1
fi

prepare pass
export DPKG_MODE=missing
set +e
printf '%s\n' 's3cret-test' | run_update "$base/work-pass" \
    KVISION_UPDATE_GUI=1 KVISION_SUDO_STDIN=1 KVISION_SHOW_BUILD=1 \
    >"$base/out" 2>"$base/err"
code=$?
set -e
if grep -q 's3cret-test' "$base/out" "$base/err" "$base/work-pass/install.log" "$base/sudo.log"; then
    echo "The password appeared in the installer output."
    exit 1
fi
[ "$code" -eq 0 ]
grep -q 's3cret-test' "$base/sudo.secret"
grep -q 'install -y' "$base/apt.log"
grep -q cmake-build "$base/out"

echo "install_update_master_test passed"
