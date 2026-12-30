#!/bin/bash
# Build-time downloads only: a relocatable CPython for Windows x64 and the hash-locked decoder.
# The finished app never uses uv or the network. Works on Windows (MSYS2), Linux and macOS hosts.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
launcher=$(cd "$here/.." && pwd)
resources=${1:?resources directory}
tools=${2:?build tools directory}
mkdir -p "$tools" "$resources/licenses"

verify() {  # file sha256
    if command -v sha256sum >/dev/null; then echo "$2  $1" | sha256sum -c - >/dev/null
    else echo "$2  $1" | shasum -a 256 -c - >/dev/null; fi
}
fetch() {  # url file sha256
    if [ ! -f "$2" ] || ! verify "$2" "$3"; then
        curl --proto '=https' --tlsv1.2 -fL --retry 2 "$1" -o "$2.part"
        verify "$2.part" "$3" || { echo "Checksum mismatch for $1" >&2; rm -f "$2.part"; exit 1; }
        mv "$2.part" "$2"
    fi
}

# uv 0.14.0 for the build host, as in ../bundle-setup.sh. It installs the decoder for Windows
# whatever the host is (--python-platform). Its managed CPython 3.15.3 is
# python-build-standalone 20261215, the same archive unpacked below.
case "$(uname -s)-$(uname -m)" in
    MINGW*-x86_64|MSYS*-x86_64|CYGWIN*-x86_64) triple=x86_64-pc-windows-msvc; checksum=4599e5fcab7f4eb1c1524c2ead0a95f825971b5d32015cdc22477193b4b7e27f; kind=zip ;;
    Linux-x86_64) triple=x86_64-unknown-linux-gnu; checksum=5ef099434875a9c9178db4c6d058b829f9b0619aaf9258ee38dec848acc216b9; kind=tar.gz ;;
    Linux-aarch64) triple=aarch64-unknown-linux-gnu; checksum=8c02faed8eca1fba99194a9ee56c4795ff78d894bb28559cc2898257d7a88fef; kind=tar.gz ;;
    Darwin-arm64) triple=aarch64-apple-darwin; checksum=9f29a3f22aff771cb5695eb5e3f77e359177e6d09ea0278b0aa3928ec6b63fb1; kind=tar.gz ;;
    Darwin-x86_64) triple=x86_64-apple-darwin; checksum=07fdb9ee2c47f75a690aa112499a47795d16f4d4c6003e1fb039d129a7f75f45; kind=tar.gz ;;
    *) echo "Unsupported build host: $(uname -s) $(uname -m)" >&2; exit 1 ;;
esac
uv="$tools/uv-0.14.0-$triple/uv"
if [ ! -x "$uv" ] && [ ! -x "$uv.exe" ]; then
    archive="$tools/uv-$triple.$kind"
    fetch "https://github.com/astral-sh/uv/releases/download/0.14.0/uv-$triple.$kind" "$archive" "$checksum"
    mkdir -p "$tools/uv-0.14.0-$triple"
    if [ "$kind" = zip ]; then
        "${PYTHON:-python3}" -c 'import sys, zipfile; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])' \
            "$archive" "$tools/uv-0.14.0-$triple"
    else
        tar -xzf "$archive" -C "$tools/uv-0.14.0-$triple" --strip-components 1 "uv-$triple/uv"
    fi
fi
[ -x "$uv.exe" ] && uv="$uv.exe"

# CPython 3.15.3 for Windows x64, python-build-standalone 20261215: the same release
# ../bundle-setup.sh unpacks for macOS and Linux.
python_archive="$tools/cpython-3.15.3+20261215-x86_64-pc-windows-msvc-install_only_stripped.tar.gz"
fetch "https://github.com/astral-sh/python-build-standalone/releases/download/20261215/cpython-3.15.3%2B20261215-x86_64-pc-windows-msvc-install_only_stripped.tar.gz" \
    "$python_archive" 54093039080d089b12c3f769ce81cbe7f5b1508de1b228acd9f336d5d41d01ae
# Generated bundle directories: never keep files from an older build.
rm -rf "$resources/python" "$resources/python-packages"
tar -xzf "$python_archive" -C "$resources"
test -f "$resources/python/python.exe"

export UV_CACHE_DIR="$tools/uv-cache"
export UV_NO_CONFIG=1
# On Windows, the bundled interpreter, so uv never inspects one from PATH: a Windows uv rejects
# MSYS2's python.exe ("Unknown operating system: mingw_x86_64_ucrt_gnu"). Other hosts cannot run
# the Windows interpreter, so uv keeps its own lookup there.
target_python=()
case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) target_python=(--python "$resources/python/python.exe") ;; esac
# ${a[@]+"${a[@]}"}: an empty array expands to nothing under set -u in bash < 4.4 too (macOS's 3.2).
"$uv" --no-config pip install ${target_python[@]+"${target_python[@]}"} --python-platform x86_64-pc-windows-msvc --python-version 3.15     --target "$resources/python-packages" --only-binary :all: --require-hashes --no-python-downloads \
    -r "$launcher/requirements.txt"
test -f "$resources/python-packages/bsdiff4/core.cp315-win_amd64.pyd"
cp "$resources/python/LICENSE.txt" "$resources/licenses/Python.txt"
