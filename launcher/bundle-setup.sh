#!/bin/bash
# Build-time downloads only. The finished app never uses uv or the network.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
build="$here/build"
resources=${1:?app Resources directory}
arch=$(uname -m)
os=$(uname -s)
mkdir -p "$build/tools" "$resources/licenses"

check_sha256() {  # file expected
    if command -v sha256sum >/dev/null; then echo "$2  $1" | sha256sum -c - >/dev/null
    else echo "$2  $1" | shasum -a 256 -c - >/dev/null; fi
}

# uv 0.13.10 installs the hash-locked decoder. It does not select the interpreter:
# its managed CPython 3.15.2 is python-build-standalone 20261124. The archive
# below is 20261201 (still CPython 3.15.2). That rebuild is newer than the
# 7-day cutoff; it carries OpenSSL 3.5.10 (security release: CVE-2026-35190 and
# the other CVEs named in the OpenSSL 3.5.10 notes) and libffi 3.8.2
# (GHSA-v9rw-6cxm-q6rf and the other GHSAs named in the libffi 3.8.2 notes).
uv="$build/tools/uv-0.13.10-$os-$arch"
if [ ! -x "$uv" ]; then
    case "$os/$arch" in
        Darwin/arm64) triple=aarch64-apple-darwin; checksum=e419bf07533bdbf48795fc793601c834dd79db57a8c49ce8e25cfe3a8639958d ;;
        Darwin/x86_64) triple=x86_64-apple-darwin; checksum=153e03197588204c04fc4c81cc4bafbfa4280222a385e4ee36a87aeec0ae63b4 ;;
        Linux/x86_64) triple=x86_64-unknown-linux-gnu; checksum=bf65ac1a0af10f92c522d91ac096c7c0a39657647b155577e7836c2cbbb4526c ;;
        Linux/aarch64) triple=aarch64-unknown-linux-gnu; checksum=14590f644805a6234ffe071154340669e38137f38e60aa9629690119704107d2 ;;
        *) echo "Unsupported platform: $os $arch" >&2; exit 1 ;;
    esac
    archive="$build/tools/uv-$os-$arch.tar.gz"
    curl --proto '=https' --tlsv1.2 -fL --retry 2 "https://github.com/astral-sh/uv/releases/download/0.13.10/uv-$triple.tar.gz" -o "$archive"
    check_sha256 "$archive" "$checksum"
    tar -xzf "$archive" -C "$build/tools" "uv-$triple/uv"
    cp "$build/tools/uv-$triple/uv" "$uv"
fi

case "$os/$arch" in
    Darwin/arm64) py_triple=aarch64-apple-darwin; py_checksum=ac90c9e182067ede2a0d1d7009002a10863d3c3ae2ed1a6bf89335c5b055455c ;;
    Darwin/x86_64) py_triple=x86_64-apple-darwin; py_checksum=509706470d5e0a253d2e1b0c3fecca2d784c2179d39bca328a4b24795ad6de66 ;;
    Linux/x86_64) py_triple=x86_64-unknown-linux-gnu; py_checksum=45b4e4173efa8ffffa57af181517e4d62fed031c26e6dcff7962b356a0e34e21 ;;
    Linux/aarch64) py_triple=aarch64-unknown-linux-gnu; py_checksum=ed8f7de4fd83959d83d58b520ef1eba66362215f391b57dc0f06e531053af66d ;;
    *) echo "Unsupported platform: $os $arch" >&2; exit 1 ;;
esac
py_name="cpython-3.15.2+20261201-${py_triple}-install_only_stripped.tar.gz"
py_archive="$build/tools/$py_name"
if [ ! -f "$py_archive" ] || ! check_sha256 "$py_archive" "$py_checksum"; then
    curl --proto '=https' --tlsv1.2 -fL --retry 2 \
        "https://github.com/astral-sh/python-build-standalone/releases/download/20261201/cpython-3.15.2%2B20261201-${py_triple}-install_only_stripped.tar.gz" \
        -o "$py_archive.part"
    check_sha256 "$py_archive.part" "$py_checksum" || { echo "Checksum mismatch for $py_name" >&2; rm -f "$py_archive.part"; exit 1; }
    mv "$py_archive.part" "$py_archive"
fi

# These are generated bundle directories. Remove older architectures/packages
# so rebuilding an existing app cannot accidentally retain obsolete tools.
export UV_CACHE_DIR="$build/uv-cache"
export UV_NO_CONFIG=1
rm -rf "$resources/python" "$resources/python-packages"
tar -xzf "$py_archive" -C "$resources"
test -x "$resources/python/bin/python3"
"$uv" --no-config pip install --python "$resources/python/bin/python3" \
    --target "$resources/python-packages" --only-binary :all: --require-hashes \
    -r "$here/requirements.txt"
cp "$resources/python/lib/python3.15/LICENSE.txt" "$resources/licenses/Python.txt"
# Preserve all upstream runtime/package license files in the bundle, including
# the decoder's dist-info license. Nothing is installed on the build host.
"$resources/python/bin/python3" -I -B -c \
    'import sys; sys.path.insert(0, sys.argv[1]); import bsdiff4; assert bsdiff4.__version__ == "1.4.4"' \
    "$resources/python-packages"
