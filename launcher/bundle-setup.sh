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

# uv 0.13.12 installs the hash-locked decoder. It does not select the interpreter:
# its managed CPython 3.15.2 is python-build-standalone 20261201. The archive
# below is 20261208 (CPython 3.15.3). That rebuild is newer than the cutoff; it
# carries libffi 3.8.3 (GHSA-26w4-x7cp-hqrf and the other GHSAs named in the
# libffi 3.8.3 notes) and xz 5.8.5 (GHSA-vhhh-g38j-pr8q).
uv="$build/tools/uv-0.13.12-$os-$arch"
if [ ! -x "$uv" ]; then
    case "$os/$arch" in
        Darwin/arm64) triple=aarch64-apple-darwin; checksum=d905e1a64548255c3ed1235fc933e5f7d0d5b7351d2b458c715d47577fe1412c ;;
        Darwin/x86_64) triple=x86_64-apple-darwin; checksum=ed4e96c5b2c69dc1d3f0866ad5e3b659eeb6bd3e0f2dcf60b7c7d8fa39e77e72 ;;
        Linux/x86_64) triple=x86_64-unknown-linux-gnu; checksum=0bc2e0afabc7791518b20545e54bc5dec8c401b4063ce4b5060133a73210f8ee ;;
        Linux/aarch64) triple=aarch64-unknown-linux-gnu; checksum=33566e9a9736a658745e843cae59e9d749c46b370ec1a96394a1bbae4cfc64bc ;;
        *) echo "Unsupported platform: $os $arch" >&2; exit 1 ;;
    esac
    archive="$build/tools/uv-$os-$arch.tar.gz"
    curl --proto '=https' --tlsv1.2 -fL --retry 2 "https://github.com/astral-sh/uv/releases/download/0.13.12/uv-$triple.tar.gz" -o "$archive"
    check_sha256 "$archive" "$checksum"
    tar -xzf "$archive" -C "$build/tools" "uv-$triple/uv"
    cp "$build/tools/uv-$triple/uv" "$uv"
fi

case "$os/$arch" in
    Darwin/arm64) py_triple=aarch64-apple-darwin; py_checksum=3ea2087f4c0a453f4978acebe3376e210fff5d43bda11d33e9d5fa32e24da7a0 ;;
    Darwin/x86_64) py_triple=x86_64-apple-darwin; py_checksum=1aa9aff2eb71a11020169d61c14718560aad65560f4f2f0c723d5364c089bef9 ;;
    Linux/x86_64) py_triple=x86_64-unknown-linux-gnu; py_checksum=c2c2993b2596ecab4aeee241a61d3aa52b0420782604b3dfac499c0aa8942323 ;;
    Linux/aarch64) py_triple=aarch64-unknown-linux-gnu; py_checksum=55653115ec673794ad91536ff7f2b1dbf12dc9094fb9fe980b9528b8d434a96c ;;
    *) echo "Unsupported platform: $os $arch" >&2; exit 1 ;;
esac
py_name="cpython-3.15.3+20261208-${py_triple}-install_only_stripped.tar.gz"
py_archive="$build/tools/$py_name"
if [ ! -f "$py_archive" ] || ! check_sha256 "$py_archive" "$py_checksum"; then
    curl --proto '=https' --tlsv1.2 -fL --retry 2 \
        "https://github.com/astral-sh/python-build-standalone/releases/download/20261208/cpython-3.15.3%2B20261208-${py_triple}-install_only_stripped.tar.gz" \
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
