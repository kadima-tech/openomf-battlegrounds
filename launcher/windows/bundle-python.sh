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

# uv 0.13.10 for the build host, as in ../bundle-setup.sh. It installs the decoder for Windows
# whatever the host is (--python-platform). It does not fetch this interpreter: its managed
# CPython 3.15.2 is python-build-standalone 20261124.
case "$(uname -s)-$(uname -m)" in
    MINGW*-x86_64|MSYS*-x86_64|CYGWIN*-x86_64) triple=x86_64-pc-windows-msvc; checksum=297b3881fe1adfb922becc2c1613202abb41dc83ea5ff43d472aa087ca1f8683; kind=zip ;;
    Linux-x86_64) triple=x86_64-unknown-linux-gnu; checksum=bf65ac1a0af10f92c522d91ac096c7c0a39657647b155577e7836c2cbbb4526c; kind=tar.gz ;;
    Linux-aarch64) triple=aarch64-unknown-linux-gnu; checksum=14590f644805a6234ffe071154340669e38137f38e60aa9629690119704107d2; kind=tar.gz ;;
    Darwin-arm64) triple=aarch64-apple-darwin; checksum=e419bf07533bdbf48795fc793601c834dd79db57a8c49ce8e25cfe3a8639958d; kind=tar.gz ;;
    Darwin-x86_64) triple=x86_64-apple-darwin; checksum=153e03197588204c04fc4c81cc4bafbfa4280222a385e4ee36a87aeec0ae63b4; kind=tar.gz ;;
    *) echo "Unsupported build host: $(uname -s) $(uname -m)" >&2; exit 1 ;;
esac
uv="$tools/uv-0.13.10-$triple/uv"
if [ ! -x "$uv" ] && [ ! -x "$uv.exe" ]; then
    archive="$tools/uv-$triple.$kind"
    fetch "https://github.com/astral-sh/uv/releases/download/0.13.10/uv-$triple.$kind" "$archive" "$checksum"
    mkdir -p "$tools/uv-0.13.10-$triple"
    if [ "$kind" = zip ]; then
        "${PYTHON:-python3}" -c 'import sys, zipfile; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])' \
            "$archive" "$tools/uv-0.13.10-$triple"
    else
        tar -xzf "$archive" -C "$tools/uv-0.13.10-$triple" --strip-components 1 "uv-$triple/uv"
    fi
fi
[ -x "$uv.exe" ] && uv="$uv.exe"

# CPython 3.15.2 for Windows x64, python-build-standalone 20261201: the same release
# ../bundle-setup.sh unpacks for macOS and Linux. uv 0.13.10 still fetches 20261124,
# so this security rebuild (OpenSSL 3.5.10, libffi 3.8.2) is unpacked directly.
python_archive="$tools/cpython-3.15.2+20261201-x86_64-pc-windows-msvc-install_only_stripped.tar.gz"
fetch "https://github.com/astral-sh/python-build-standalone/releases/download/20261201/cpython-3.15.2%2B20261201-x86_64-pc-windows-msvc-install_only_stripped.tar.gz" \
    "$python_archive" 7090d58def76409618387254c06a0201a2a6edc87c6cda1e3b743d2449293b8b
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
