# Maintenance

## Maintenance Log

- **2026-12-30:** weekly dependency bump. Cutoff 2026-12-23T08:51:00Z.
  - uv 0.13.16 → 0.14.0 (2026-12-17T22:59:47Z, major). Build-time only. Content-addressed cache, system TLS roots on macOS and Windows, and `uv pip` honouring `UV_NO_BUILD` / `--only-binary`. The bundle scripts already pass `--only-binary :all:` and `--require-hashes`. Managed CPython 3.15.3 is still python-build-standalone `20261215`.
  - Lucide lucide-static 1.93.0 → 1.96.0 (GitHub release 2026-12-23T06:05:44Z, npm 2026-12-23T06:16:20Z). Icons in use keep their codepoints and SVG paths. `bitcoin` was redrawn; the editor does not use it.
  - `msys2/setup-msys2` v2.34.0 → v2.35.0 (2026-12-16T20:17:30Z). Base distribution 20261216.
  - Lobby image `golang:1.27.5-alpine` pinned by digest `sha256:8a75a689dd0c842764e6df05ff6d8a06fd2c2824f3668352f747bef28e6b39fa` (tag last updated 2026-12-17T19:23:13Z). Go stays 1.27.5.
  - Held: SDL 3.4.22 (the client, launcher and editor are SDL2, including Dear ImGui's `imgui_impl_sdl2`; SDL3 changes window, event and audio APIs, so the move is still larger than this pass. SDL2 stays release-2.32.10). Ubuntu 22.04 download runners (glibc 2.35). macOS deployment target 13.0. unshield 1.7.0 (2026-12-27T21:14:29Z; official fix for GHSA-vcw2-wv74-jx7g / CVE-2026-110716 and GHSA-6hwf-p4g8-fqch / CVE-2026-134560, but it requires CMake 3.27 while documented source builds and Ubuntu 22.04's `cmake` package are 3.21/3.22). Lucide 1.97.0 (2026-12-30T06:05:26Z). Unreleased commits of Monocypher (Argon2 wipe fix, 2026-12-21; this tree does not use Argon2), ENet (`5aa1b688acc9`, 2026-12-22) and cgltf. GothicKit dmusic commits from 2026-12-28 and 2026-12-29.
- **2026-12-23:** weekly dependency bump. Cutoff 2026-12-16T08:50:00Z.
  - uv 0.13.13 → 0.13.16 (2026-12-16T03:51:36Z). Its managed CPython 3.15.3 is python-build-standalone `20261215`, the same archive the bundle scripts unpack.
  - python-build-standalone `20261208` → `20261215` (2026-12-15T21:46:23Z). Still CPython 3.15.3. pip 26.3.1; `_ssl` and `_hashlib` share one OpenSSL on Linux and macOS. OpenSSL stays 3.5.10. The Linux interpreter needs GLIBC_2.17.
  - Lucide lucide-static 1.89.0 → 1.93.0 (GitHub release 2026-12-16T06:04:55Z, npm 2026-12-16T06:16:00Z). Icons in use keep their codepoints. `mountain` was redrawn in 1.90.0.
  - stb `6b5799bae8a1` → `21866938dc82` (2026-12-11T10:34:24Z). `stb_image` is unchanged; later commits touch README and issue templates.
  - GothicKit dmusic `f25ee22d3232` → `4e3c9968451b` (2026-12-12T06:28:03Z). Loader mutex is `mtx_plain | mtx_recursive`. The upstream Synth drum-bank fix does not apply: local `Synth.c` already keys drums off `DmDls_DRUM_KIT`.
  - Held: SDL 3.4.22 (the client is SDL2; SDL2 stays release-2.32.10). Ubuntu 22.04 download runners (glibc 2.35). uv 0.13.17 (2026-12-16T21:39:26Z) and uv 0.14.0 (2026-12-17T22:59:47Z, major). Lucide 1.94.0 and later (2026-12-17). `msys2/setup-msys2` v2.35.0 (2026-12-16T20:17:30Z). Unreleased commits of Monocypher (Argon2 wipe fix, 2026-12-21; this tree does not use Argon2), ENet and cgltf.
- **2026-12-16:** weekly dependency bump. Cutoff 2026-12-09T08:52:00Z.
  - uv 0.13.12 → 0.13.13 (2026-12-04T15:28:05Z). Its managed CPython is still 3.15.2 / python-build-standalone `20261201`, so the bundle scripts keep unpacking `20261208` (CPython 3.15.3) themselves.
  - CI Python 3.15.2 → 3.15.3. The actions/python-versions manifest commit is `b401df7cfb` (2026-12-09T04:34:53Z); the 3.15.3 release was published 2026-12-09T00:44:26Z. The bundled interpreter was already 3.15.3.
  - Lucide lucide-static 1.86.0 → 1.89.0 (GitHub release 2026-12-08T06:04:57Z, npm 2026-12-08T06:13:24Z). Icons in use keep their codepoints. `navigation` was redrawn; `gamepad-2`, `eye-off` and `package-open` only change path rounding.
  - Held: SDL 3.4.22 (2026-12-01; the client, launcher and editor are SDL2, including Dear ImGui's `imgui_impl_sdl2`, so the move is larger than this pass. SDL2 stays release-2.32.10). Ubuntu 22.04 download runners (glibc 2.35). uv 0.13.14 and later (2026-12-10). python-build-standalone `20261210` and later (2026-12-10; pip 26.3.1 is a bugfix, not a security advisory). Lucide 1.90.0 and later (2026-12-11). GothicKit dmusic `4e3c9968451b` (2026-12-12). stb commits after `6b5799bae8a1` (2026-12-11). Unreleased commits of Monocypher, ENet and cgltf.
- **2026-12-09:** weekly dependency bump. Cutoff 2026-12-02T08:59:00Z.
  - uv 0.13.10 → 0.13.12 (2026-12-01T22:25:48Z). Its managed CPython is still the `20261201` rebuild, so the bundle scripts keep unpacking the interpreter archive themselves.
  - python-build-standalone `20261201` → `20261208` (CPython 3.15.2 → 3.15.3). The release is newer than the cutoff. It is the rebuild that carries libffi 3.8.3 (GHSA-26w4-x7cp-hqrf and the other GHSAs named in the libffi 3.8.3 notes) and xz 5.8.5 (GHSA-vhhh-g38j-pr8q). OpenSSL stays 3.5.10. The Linux interpreter needs GLIBC_2.17; the macOS interpreter's minimum is 11.0. Player builds stay on Ubuntu 22.04 and macOS 13.0.
  - Dear ImGui `v1.93.0-docking` → `v1.93.1-docking` (2026-11-26). Removed names were already unused. Arrow metrics stay at the previous filled shape. The editor sets its own colors.
  - Lucide lucide-static 1.80.0 → 1.86.0 (2026-12-02T06:06:22Z). Icons in use keep their codepoints.
  - openindeo `cd14ed5b` → `886c13a7` (merged 2026-12-02T08:53:34Z). The library sources are unchanged; the commit adds a security policy and points that repo's CI at `xcode-27`.
  - GothicKit dmusic recorded pin `feccc9fa84bd` → `f25ee22d3232` (2026-11-27). That merge commit's tree matches `feccc9fa84bd`, so the vendored sources are unchanged. Local synth changes stay.
  - Go 1.27.4 → 1.27.5 (`server/go.mod` and `golang:1.27.5-alpine`). Released 2026-12-08, after the cutoff. It is the official fix for CVE-2026-97044, CVE-2026-97048, CVE-2026-97049 and CVE-2026-97050 (net/http, mime and encoding/json). The lobby uses net/http.
  - Held: SDL 3.4.22 (the client is SDL2; SDL2 stays release-2.32.10), Ubuntu 22.04 download runners (glibc 2.35), uv 0.13.13 (2026-12-04), Lucide 1.87.0 and later, CI Python 3.15.2 (the actions/python-versions 3.15.3 manifest is 2026-12-09), and unreleased commits of Monocypher, ENet and cgltf.
- **2026-12-02:** weekly dependency bump.
  - uv 0.13.9 → 0.13.10 (GHSA-vjvj-3m3f-fgmm). bsdiff4 1.4.3 → 1.4.4. Applying an existing BSDIFF40 patch is unchanged; 1.4.4 only makes a long `diff()` interruptible.
  - python-build-standalone `20261124` → `20261201` (still CPython 3.15.2). The release is newer than the 7-day cutoff. It is the rebuild that carries OpenSSL 3.5.10 (security release: CVE-2026-35190 and the other CVEs named in the OpenSSL 3.5.10 notes) and libffi 3.8.2 (GHSA-v9rw-6cxm-q6rf and the other GHSAs named in the libffi 3.8.2 notes). uv 0.13.10 still fetches `20261124`, so the bundle scripts unpack `20261201` directly. The same rebuild also updates pkgconf 3.0.3 → 3.0.11.
  - stb_image `98bc6401` → `6b5799bae8a1` (stb_image 2.34; the code change since the previous pin is the BMP dimension check). Lucide lucide-static 1.75.0 → 1.80.0 (the icons in use keep their codepoints).
  - GothicKit dmusic `b73b270b` → `feccc9fa84bd` (loader output pointer is published only after initialization succeeds). Local synth changes stay.
  - `msys2/setup-msys2` v2.33.0 → v2.34.0 (base distribution 20261120).
  - Held: SDL 3.4.20 (the client is SDL2; SDL2 stays release-2.32.10), Ubuntu 22.04 download runners (glibc 2.35), Dear ImGui v1.93.1 (published 2026-11-26), uv 0.13.11 and 0.13.12 (2026-12-01), openindeo `87af7025` (2026-11-25T08:59:52Z), and unreleased commits of Monocypher, ENet and cgltf. Go stays 1.27.4.
- **2026-11-25:** weekly dependency bump.
  - uv 0.13.7 → 0.13.9. bsdiff4 1.4.2 → 1.4.3. Applying an existing BSDIFF40 patch is unchanged.
  - python-build-standalone `20261110` → `20261124` (still CPython 3.15.2). The release is newer than the 7-day cutoff; it is the rebuild that carries Expat 2.11.0 (CVE-2026-134703), zstd 1.6.0 (CVE-2026-124851) and libffi 3.8.1 (GHSA-fq46-69xf-x5gf, GHSA-5pc3-hr6f-q3mm, GHSA-h52h-3759-xqm4, GHSA-vg77-j273-647r, GHSA-23hx-9rxv-9qfp). uv 0.13.9 does not fetch it, so the bundle scripts unpack it directly.
  - stb_image `52a3128f` → `98bc6401`. Lucide lucide-static 1.72.0 → 1.75.0 (the icons in use keep their codepoints). openindeo `5452df0c` → `cd14ed5b` (its workflow file only).
  - `actions/setup-go` v7.0.0 → v7.1.0. Go stays 1.27.4.
  - Held: SDL 3.4.20 (the client is SDL2), Ubuntu 22.04 download runners (glibc 2.35), and other releases published after 2026-11-18.
- **2026-11-18:** weekly dependency bump onto current main (Go was already 1.26.11).
  - Go lobby toolchain 1.26.11 → 1.27.4 (`server/go.mod` and `golang:1.27.4-alpine`). Standard library only.
  - Bundled CPython 3.12.12 / python-build-standalone `20251028` → 3.15.2 / `20261110`, unpacked directly because uv 0.13.7 still fetches the `20261026` rebuild. uv 0.9.7 → 0.13.7. bsdiff4 1.2.6 → 1.4.2.
  - unshield 1.5.1 → 1.6.2 (needs CMake 3.21), Dear ImGui `v1.92.5-docking` → `v1.93.0-docking`, Monocypher 4.0.2 → 4.0.3, stb_image to commit `52a3128f`, Lucide 0.469.0 → lucide-static 1.72.0.
  - macOS CI runners `macos-15` → `macos-26`. App deployment target stays 13.0. Linux player builds stay on `ubuntu-22.04` (glibc 2.35). The zlib notice now matches the existing 1.4 pin.
- **2026-11-12:** new dependencies for internet play.
  - Monocypher 4.0.2 (with its optional Ed25519), pinned by commit and SHA-256 via FetchContent in `engine/CMakeLists.txt`; its licence is bundled by the macOS, Windows and Linux app builds and listed in the third-party notices. Windows links `bcrypt` for `BCryptGenRandom`.
  - The lobby server `server/` needs a Go toolchain (`go.mod`: 1.22; standard library only, so no module pins). Its CI (`.github/workflows/server.yml`) pins `actions/setup-go` v7.0.0 by commit and the Dockerfile's build image `golang:1.22-alpine`.
  - The Linux app build now also copies ENet's licence, which it had left out.
- **2026-11-11:** the Linux CI jobs timed out during `apt-get` while Ubuntu's mirrors were failing: 43 minutes against the usual 30 seconds, and DNS failures for ports.ubuntu.com on arm64. Added apt retries and timeouts, and a 15-minute limit on the install step.
- **2026-11-11:** CI broke on Windows (MinGW) and Fedora: `engine/editor/app/assets.cpp` used `std::clamp` without `<algorithm>`. Apple's libc++ includes it indirectly, GCC's libstdc++ does not.
- **2026-11-11:** made the asset tests' temporary folders unique.
  - `editor-har` and `editor-tournament` run the same `editor-assets-tests` binary.
  - Under `ctest -j`, both could create the same temp folder in the same second (an unseeded `rand()` plus the time), and one deleted it under the other.
  - The name now includes the test mode and a `random_device` value.
- **2026-11-11:** new third-party pins for the glTF pipeline: cgltf v1.15 and stb_image at a fixed commit, both via FetchContent in `engine/CMakeLists.txt`. They are listed in the third-party notices.
- **2026-11-10:** removed a duplicate `target_link_libraries(enet ...)`. It broke the Windows CI configure because the plain and keyword signatures were mixed on one target.

## Recurring Patterns

- **Pinned dependency bumps.** Third-party code is pinned by commit and SHA-256 (FetchContent in `engine/CMakeLists.txt`) or by action commit (workflows), and each one is also named in `THIRD_PARTY_NOTICES.md` and copied into the app bundles' `licenses/` by `launcher/build-app.sh`, `launcher/build-linux.sh` and `launcher/windows/build-windows.sh`.
  - Fix: when adding or bumping one, change the pin, the notices row and all three bundle scripts together; for the Go lobby, `server/go.mod`'s Go version and the Dockerfile's `golang` image together.
  - Seen: ENet (2026-11-10), cgltf / stb (2026-11-11), Monocypher and the Go toolchain (2026-11-12).
- **GCC-only build breaks from missing standard headers.** Code built only on macOS can use `std::` functions whose header libc++ pulls in indirectly. The GCC builds (Windows MinGW, Linux, Fedora) then fail in CI.
  - Fix: add the header.
  - Prevention: before merging, check new files for `std::` algorithms without `<algorithm>` (see the 2026-11-11 entry).
