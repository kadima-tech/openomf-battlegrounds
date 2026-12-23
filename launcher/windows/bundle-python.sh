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

# uv 0.13.16 for the build host, as in ../bundle-setup.sh. It installs the decoder for Windows
# whatever the host is (--python-platform). Its managed CPython 3.15.3 is
# python-build-standalone 20261215, the same archive unpacked below.
case "$(uname -s)-$(uname -m)" in
    MINGW*-x86_64|MSYS*-x86_64|CYGWIN*-x86_64) triple=x86_64-pc-windows-msvc; checksum=340717c4fb84fe07e4ffe8fa44c2108626992f7a0c8607dfe780ff7cb915c351; kind=zip ;;
    Linux-x86_64) triple=x86_64-unknown-linux-gnu; checksum=26978cb79bfc8ce241cbe9d991003bd83a261c4e585d54c8a02901ee4783f806; kind=tar.gz ;;
    Linux-aarch64) triple=aarch64-unknown-linux-gnu; checksum=749fd234af76f25cbcce0d2d2e9be86e3c0d66fbfe41d8154f29f29b9face1fe; kind=tar.gz ;;
    Darwin-arm64) triple=aarch64-apple-darwin; checksum=6705a3fdf9d789910aeb02bcd0b5aa865c62e7a524c5ef997599f263d98ec94c; kind=tar.gz ;;
    Darwin-x86_64) triple=x86_64-apple-darwin; checksum=e76e05d64074f93886ea529d35cbadea6e416761c901912ccf2e921529b51ef2; kind=tar.gz ;;
    *) echo "Unsupported build host: $(uname -s) $(uname -m)" >&2; exit 1 ;;
esac
uv="$tools/uv-0.13.16-$triple/uv"
if [ ! -x "$uv" ] && [ ! -x "$uv.exe" ]; then
    archive="$tools/uv-$triple.$kind"
    fetch "https://github.com/astral-sh/uv/releases/download/0.13.16/uv-$triple.$kind" "$archive" "$checksum"
    mkdir -p "$tools/uv-0.13.16-$triple"
    if [ "$kind" = zip ]; then
        "${PYTHON:-python3}" -c 'import sys, zipfile; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])' \
            "$archive" "$tools/uv-0.13.16-$triple"
    else
        tar -xzf "$archive" -C "$tools/uv-0.13.16-$triple" --strip-components 1 "uv-$triple/uv"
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
