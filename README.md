# Sloperina GZ loader for stock kaiHEN

This repository contains a kaiHEN **plugin** and a homebrew launcher. It does
not replace or modify kaiHEN HEN, bootstrap, or the Civ7 exploit. The earlier
HEN fork is preserved on the `legacy-kaihen-fork` branch for rollback.

**Status:** [v0.1.0-rc1](https://github.com/JakeButf/ns2jb-gz-loader/releases/tag/v0.1.0-rc1)
is a console test release. The plugin and launcher compile with the Switch 2
toolchain, and the package verifier passes against the existing private OoT
1.0.0 package. The stock plugin path has not yet been confirmed on a console.

## How it works

The launcher checks the installed OoT 1.0.0 build through kaiHEN's public
Loader session. The plugin checks the user's private Sloperina PFS0 package,
including SHA-256 hashes of every member, copies it to
`/kaihen/contents/0400486024dec000/exefs.nsp`, and records its hash. Stock
kaiHEN LayeredFS applies that package on the next normal OoT launch. There is
no button to hold and no launch deadline. `B` in the launcher removes the
staged package after verifying it still matches the recorded hash.

The `.nsp` package contains game code and must be built from the user's own
OoT installation. It is never published in this repository. This loader uses
LayeredFS to supply a prepared package; it does not try to apply IPS directly
to a compressed `main` file.

## Install the test release

Download `sloperina-stock-kaihen-v0.1.0-rc1.zip` from the release and copy its
`kaihen/` and `switch/` folders to the SD root. It installs
`/kaihen/plugins/sloperina-loader.nso` and `/switch/sloperina-test.nro`.
Use a kaiHEN build with plugin and LayeredFS support. The Civ7 exploit is only
the entry point; this release does not include or alter it.

Put the `current.bin` descriptor and matching SHA-named `.nsp` package built
from **your own OoT 1.0.0 game** in `/kaihen/sloperina-test/`. Run
`python3 tools/verify_private_package.py <package-directory>` before copying
the private package. The release does not contain game files, a private
package, or a tool to extract your game. Restart kaiHEN to load the plugin.

Open the launcher from the OoT homebrew menu and press `A` to check and arm.
Close OoT from HOME and open it normally. The plugin remains armed until `B`
cancels it. A successful package handoff does not by itself prove Sloperina
initialized in game.

To build from source instead, build `plugin/` and `launcher/` with the Switch 2
devkit and libounce. Their output files have the same SD paths as the ZIP.

## Updates

The launcher has a `Y` prompt that checks this repository for a versioned
manifest. On confirmation, it downloads and SHA checks the plugin, Sloperina
module, and launcher. It rebuilds the private package **on the console** by
replacing only its module, then stages the new package and binaries. Restart
the console to load the updated plugin; reopen the launcher and press `A` to
arm the new package. Updates are disabled while a package is armed.

The `Y` update prompt is implemented, but **the update channel is not active**
in this test release. It will report that the manifest is unavailable. After
console validation, the release maintainer can generate `updates/stable.txt`
and its three public artifacts with `tools/prepare_update.py`; game code must
not enter `updates/`.

See [the stock plugin integration notes](docs/stock-plugin-boundary.md).
The [stock LayeredFS documentation](https://github.com/ouncebrew/kaihen/blob/main/layeredfs/README.md)
defines the package path and launch behavior. The bundled `kaihen/libkaihen`
runtime is ISC licensed; this loader's source is GPL-2.0-only (see `LICENSE`).
