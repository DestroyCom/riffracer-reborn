#!/usr/bin/env bash
# End-to-end test of the music mod under Wine:
# fake Jellyfin + server, the mod DLL, and a Windows test program that uses
# the same functions as the game.
#
# Requirements: i686-w64-mingw32-g++, cmake, wine (32-bit support), node + npm install at the repo root.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
mod="$(dirname "$here")"
root="$(cd "$mod/../.." && pwd)"
work="$(mktemp -d)"
port=5199
trap 'kill "${server_pid:-}" 2>/dev/null || true; rm -rf "$work"' EXIT

cmake -S "$mod" -B "$mod/build" -DCMAKE_TOOLCHAIN_FILE="$mod/cmake/mingw-i686.cmake" -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "$mod/build" >/dev/null
i686-w64-mingw32-g++ -std=c++17 -O1 -static -o "$work/harness.exe" "$here/harness.cpp"

cp "$mod/build/xinput1_3.dll" "$work/"
cat >"$work/riffracer-reborn.ini" <<EOF
[jellyfin]
url=http://127.0.0.1:$((port + 1))
user=Player
password=s3cret "quoted"
[server]
url=http://127.0.0.1:$port
token=test-token
[drive]
letter=R
EOF

(cd "$root" && exec npx tsx "$here/fake-server.mts" "$port") >"$work/server.log" 2>&1 &
server_pid=$!
for _ in $(seq 1 50); do grep -q ready "$work/server.log" 2>/dev/null && break; sleep 0.2; done

export WINEPREFIX="${WINEPREFIX:-$HOME/.wine-riffracer-test}" WINEDEBUG=-all
export WINEDLLOVERRIDES="xinput1_3=n,b"
unset http_proxy https_proxy HTTP_PROXY HTTPS_PROXY all_proxy ALL_PROXY
status=0
(cd "$work" && wine harness.exe) || status=$?

echo "--- mod log ---"
cat "$work/riffracer-reborn.log" 2>/dev/null || true
echo "--- downloads and logins (expected: t1..t4 once each, 1 login) ---"
curl -s "http://127.0.0.1:$((port + 1))/downloads"; echo
exit "$status"
