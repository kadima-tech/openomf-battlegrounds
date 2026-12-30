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

# uv 0.14.0 installs the hash-locked decoder. Its managed CPython 3.15.3 is
# python-build-standalone 20261215, the same archive unpacked below.
uv="$build/tools/uv-0.14.0-$os-$arch"
if [ ! -x "$uv" ]; then
    case "$os/$arch" in
        Darwin/arm64) triple=aarch64-apple-darwin; checksum=9f29a3f22aff771cb5695eb5e3f77e359177e6d09ea0278b0aa3928ec6b63fb1 ;;
        Darwin/x86_64) triple=x86_64-apple-darwin; checksum=07fdb9ee2c47f75a690aa112499a47795d16f4d4c6003e1fb039d129a7f75f45 ;;
        Linux/x86_64) triple=x86_64-unknown-linux-gnu; checksum=5ef099434875a9c9178db4c6d058b829f9b0619aaf9258ee38dec848acc216b9 ;;
        Linux/aarch64) triple=aarch64-unknown-linux-gnu; checksum=8c02faed8eca1fba99194a9ee56c4795ff78d894bb28559cc2898257d7a88fef ;;
        *) echo "Unsupported platform: $os $arch" >&2; exit 1 ;;
    esac
    archive="$build/tools/uv-$os-$arch.tar.gz"
    curl --proto '=https' --tlsv1.2 -fL --retry 2 "https://github.com/astral-sh/uv/releases/download/0.14.0/uv-$triple.tar.gz" -o "$archive"
    check_sha256 "$archive" "$checksum"
    tar -xzf "$archive" -C "$build/tools" "uv-$triple/uv"
    cp "$build/tools/uv-$triple/uv" "$uv"
fi

case "$os/$arch" in
    Darwin/arm64) py_triple=aarch64-apple-darwin; py_checksum=84b278fa787bc1df60ca98b94e717170ac663718e63e0babaa5777d152578646 ;;
    Darwin/x86_64) py_triple=x86_64-apple-darwin; py_checksum=db6b7cd50c3ef04829f2d188d1ca78c4c3a5779f3dc9818229d83d08686ad198 ;;
    Linux/x86_64) py_triple=x86_64-unknown-linux-gnu; py_checksum=8b24d2ebd7326059c68fabc9101526523421fc54b3a56e89e77b113111677da5 ;;
    Linux/aarch64) py_triple=aarch64-unknown-linux-gnu; py_checksum=f3cc37a6c2bc9e6e7b1dbae6c4b831a9c40721e06030b8421d0dc1669057e46d ;;
    *) echo "Unsupported platform: $os $arch" >&2; exit 1 ;;
esac
py_name="cpython-3.15.3+20261215-${py_triple}-install_only_stripped.tar.gz"
py_archive="$build/tools/$py_name"
if [ ! -f "$py_archive" ] || ! check_sha256 "$py_archive" "$py_checksum"; then
    curl --proto '=https' --tlsv1.2 -fL --retry 2 \
        "https://github.com/astral-sh/python-build-standalone/releases/download/20261215/cpython-3.15.3%2B20261215-${py_triple}-install_only_stripped.tar.gz" \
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
