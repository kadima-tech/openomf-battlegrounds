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

# uv 0.13.13 for the build host, as in ../bundle-setup.sh. It installs the decoder for Windows
# whatever the host is (--python-platform). It does not fetch this interpreter: its managed
# CPython 3.15.2 is python-build-standalone 20261201.
case "$(uname -s)-$(uname -m)" in
    MINGW*-x86_64|MSYS*-x86_64|CYGWIN*-x86_64) triple=x86_64-pc-windows-msvc; checksum=b656d0fee47bfac6d2656743c74131b248aaadcfa7359fa0b0c05b07d8ed576a; kind=zip ;;
    Linux-x86_64) triple=x86_64-unknown-linux-gnu; checksum=f5721ccf97321af0b405ca7d615a830a332848e3dfb293bcd93e95c829ab37a9; kind=tar.gz ;;
    Linux-aarch64) triple=aarch64-unknown-linux-gnu; checksum=0fde2c32458c8679c6abfd391a99a3c313527d777859ac2331aa9882bff0aa9e; kind=tar.gz ;;
    Darwin-arm64) triple=aarch64-apple-darwin; checksum=9e859ab62a9ad9a37ad8f33bb6982fd1529f1d6cd166355b77eb30fec703a5e5; kind=tar.gz ;;
    Darwin-x86_64) triple=x86_64-apple-darwin; checksum=3d03adbdd9f943190a6cc21042396d084f5389a2f2fdeea947616ed8f39d90f5; kind=tar.gz ;;
    *) echo "Unsupported build host: $(uname -s) $(uname -m)" >&2; exit 1 ;;
esac
uv="$tools/uv-0.13.13-$triple/uv"
if [ ! -x "$uv" ] && [ ! -x "$uv.exe" ]; then
    archive="$tools/uv-$triple.$kind"
    fetch "https://github.com/astral-sh/uv/releases/download/0.13.13/uv-$triple.$kind" "$archive" "$checksum"
    mkdir -p "$tools/uv-0.13.13-$triple"
    if [ "$kind" = zip ]; then
        "${PYTHON:-python3}" -c 'import sys, zipfile; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])' \
            "$archive" "$tools/uv-0.13.13-$triple"
    else
        tar -xzf "$archive" -C "$tools/uv-0.13.13-$triple" --strip-components 1 "uv-$triple/uv"
    fi
fi
[ -x "$uv.exe" ] && uv="$uv.exe"

# CPython 3.15.3 for Windows x64, python-build-standalone 20261208: the same release
# ../bundle-setup.sh unpacks for macOS and Linux. uv 0.13.13 still fetches 20261201,
# so this rebuild (CPython 3.15.3, libffi 3.8.3, xz 5.8.5) is unpacked directly.
python_archive="$tools/cpython-3.15.3+20261208-x86_64-pc-windows-msvc-install_only_stripped.tar.gz"
fetch "https://github.com/astral-sh/python-build-standalone/releases/download/20261208/cpython-3.15.3%2B20261208-x86_64-pc-windows-msvc-install_only_stripped.tar.gz" \
    "$python_archive" 5f86919ccc4cfaf3483af0232d074fe2504682f46e08f28a27f34c98523eef2d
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
