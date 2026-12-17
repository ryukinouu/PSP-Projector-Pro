# PSP-Projector Pro

Part of PSP-Projector Pro. Copyright (C) 2026 Mahir Hassan. All rights reserved.
Not covered by the licence of the files outside this folder.

This folder is what the Pro version adds to PSP-Projector: the *Upscaled* and *Pixel art*
pictures, *Frame generation*, and the check of Raven Suite Pro's entitlement.

| Folder | What it is |
|---|---|
| `pc/src` | The Windows app's part: the Direct3D 11 picture (`gfx`, `shaders.h`), the screen's ticks (`ticker`), the entitlement (`pro`), `--render-test`, and `pro_window.h`, which `pc/src/app.cpp` includes for everything the window does with them. |
| `pc/src/core` | Portable and unit-tested: the entitlement's check (`entitlement`, `ed25519`) and frame generation's timing (`pacing`). |
| `pc/res` | AMD's FSR 1 shader headers (MIT licence: `ffx-license.txt`) and `pro.rc`, which keeps them in the program. |
| `desktop/src` | The Linux and macOS app's part: `gfx.rs` (the whole picture, in the place of `desktop/src/gfx.rs`), `pro.rs` (in the place of `desktop/src/pro.rs`), `render_test.rs` and the shaders in WGSL. |
| `desktop/native` | The Pro part of the core as plain C, for the Rust program. |
| `tests` | `test_pro.cpp`: the entitlement and the timing, run by `tests/run-tests.sh`. |

## Building

With this folder in the tree, the usual commands build and test the Pro version:

```sh
# Windows app and the tests, in Docker (see the README's Building)
... psp-projector-pc sh /src/tests/run-tests.sh     # the base tests, then the Pro tests
... psp-projector-pc sh /src/build-pc.sh            # dist/PSP-Projector.exe, the Pro version
... -e RAVEN_BASE=1 ... sh /src/build-pc.sh         # the base version, from this tree
... -e PRO_UNLOCKED=1 ... sh /src/build-pc.sh       # the Pro features without an entitlement (never a release)

# Linux and macOS app
cd desktop
cargo test --features pro
cargo build --release --features pro
cargo build --features pro-unlocked                 # as PRO_UNLOCKED=1
RAVEN_BASE=1 cargo test                             # the base version, from this tree
```

A plain `cargo build` here stops with a line that says which of the two to ask for.
`PSP-Projector.exe --render-test FOLDER` (`--warp` for Windows' software renderer) and
`PSP-Projector --render-test FOLDER` (`--software`) draw the same made-up game pictures
without a window and write `report.txt`; the two programs' pictures can be compared file by
file.

The program names, the window, the settings and the release files are the same as the base
version's: Raven Suite puts one in the other's place. The Pro version shows its version as
"1.1.0 Pro".

## Releases

`.github/workflows/pro-release.yml` builds, tests, signs and publishes a tag `vX.Y.Z` as
`project-vX.Y.Z` in `ryukinouu/raven-suite-pro-releases`. It needs the secret
`RELEASES_TOKEN` and the `signing` environment, as the base workflow does.
