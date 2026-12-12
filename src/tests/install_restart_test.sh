#!/usr/bin/env bash
# An update whose installer changed must start that new installer. The new copy
# is the one that installs packages, so a requirement the old copy never listed
# is still installed. Apt, cmake, and the service manager are stand-ins.
set -euo pipefail

root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
base=$(mktemp -d)
trap 'rm -rf "$base"' EXIT

mkdir -p "$base/bin" "$base/home" "$base/origin/src" "$base/origin/images"
printf 'x\n' > "$base/origin/images/256.png"
printf 'cmake_minimum_required(VERSION 3.16)\nproject(kvision-test)\n' > "$base/origin/CMakeLists.txt"
: > "$base/origin/src/.keep"

cat > "$base/bin/dpkg-query" <<'EOF'
#!/bin/sh
echo not-installed
EOF
cat > "$base/bin/apt-get" <<'EOF'
#!/bin/sh
if [ "$1" = install ]; then
    printf '%s\n' "$*" >> "$APT_LOG"
fi
EOF
cat > "$base/bin/sudo" <<'EOF'
#!/bin/sh
"$@"
EOF
cat > "$base/bin/cmake" <<'EOF'
#!/bin/sh
if [ "$1" = --build ]; then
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

cp "$root/install.sh" "$base/origin/install.sh"
chmod +x "$base/origin/install.sh"
# The copy that is already running does not list the new package.
sed -i 's/libmpv-dev//g' "$base/origin/install.sh"
grep -q libmpv-dev "$base/origin/install.sh" && exit 1

git -C "$base/origin" init -b master
git -C "$base/origin" config user.name Test
git -C "$base/origin" config user.email test@example.com
git -C "$base/origin" add install.sh CMakeLists.txt src images
git -C "$base/origin" commit -m 'Old installer'
git clone -q "$base/origin" "$base/work"

# The downloaded installer names libmpv-dev.
cp "$root/install.sh" "$base/origin/install.sh"
chmod +x "$base/origin/install.sh"
git -C "$base/origin" add install.sh
git -C "$base/origin" commit -m 'Installer requires libmpv'

export HOME="$base/home"
unset XDG_DATA_HOME || true
export PATH="$base/bin:$PATH"
export APT_LOG="$base/apt.log"
export GIT_TERMINAL_PROMPT=0
: > "$APT_LOG"

"$base/work/install.sh" --no-youtube --update >"$base/out" 2>"$base/err"

installed=$(cat "$APT_LOG")
printf '%s\n' "$installed" | grep -q libmpv-dev
# The old copy must not install its own list and then stop. The new copy installs
# the camera packages, then the YouTube library on its own line.
[ "$(printf '%s\n' "$installed" | grep -c 'build-essential')" -eq 1 ]
[ "$(printf '%s\n' "$installed" | grep -c 'libmpv-dev')" -eq 1 ]
grep -q 'Starting the updated one' "$base/out"

# A later update that does not change the installer installs once and does not
# start itself again.
: > "$APT_LOG"
"$base/work/install.sh" --no-youtube --update >"$base/out" 2>"$base/err"
installed=$(cat "$APT_LOG")
printf '%s\n' "$installed" | grep -q libmpv-dev
[ "$(printf '%s\n' "$installed" | grep -c 'build-essential')" -eq 1 ]
[ "$(printf '%s\n' "$installed" | grep -c 'libmpv-dev')" -eq 1 ]
if grep -q 'Starting the updated one' "$base/out"; then
    echo "An unchanged installer started itself again" >&2
    exit 1
fi

# The YouTube library failing does not stop the install. The message is printed.
cat > "$base/bin/apt-get" <<'EOF'
#!/bin/sh
if [ "$1" = install ]; then
    printf '%s\n' "$*" >> "$APT_LOG"
    case " $* " in
        *" libmpv-dev "*) exit 1 ;;
    esac
fi
EOF
chmod +x "$base/bin/apt-get"
: > "$APT_LOG"
"$base/work/install.sh" --no-youtube --update >"$base/out" 2>"$base/err"
grep -q 'YouTube in Watch TV was left out' "$base/out"
grep -q 'Cameras are unaffected' "$base/out"
installed=$(cat "$APT_LOG")
[ "$(printf '%s\n' "$installed" | grep -c 'build-essential')" -eq 1 ]
