# Sloperina GZ loader for stock kaiHEN

This repository contains a kaiHEN **plugin** and a homebrew launcher. It does
not replace or modify kaiHEN HEN, bootstrap, or the Civ7 exploit. The earlier
HEN fork is preserved on the `legacy-kaihen-fork` branch for rollback.

**Status:** the plugin and launcher compile with the Switch 2 toolchain, and
the package verifier passes against the existing private OoT 1.0.0 package.
The stock path has not yet been tested on a console, so there is no public
installable release or active update manifest.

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

## Build and stage for console testing

Build `plugin/` and `launcher/` with the Switch 2 devkit and libounce. Copy
`plugin/build/sloperina-loader.nso` to
`/kaihen/plugins/sloperina-loader.nso` and
`launcher/build/sloperina-gz.nro` to `/switch/sloperina-test.nro` on an SD card
booting stock kaiHEN with plugin and LayeredFS support. Copy the locally
prepared `current.bin` and its SHA-named `.nsp` to `/kaihen/sloperina-test/`.
Run `tools/verify_private_package.py <directory>` on the private package
directory before copying it. Restart kaiHEN to load the plugin.

Open the launcher from the OoT homebrew menu and press `A` to check and arm.
Close OoT from HOME and open it normally. The plugin remains armed until `B`
cancels it. A successful package
handoff does not by itself prove Sloperina initialized in game.

## Updates

The launcher has a `Y` prompt that checks this repository for a versioned
manifest. On confirmation, it downloads and SHA checks the plugin, Sloperina
module, and launcher. It rebuilds the private package **on the console** by
replacing only its module, then stages the new package and binaries. Restart
the console to load the updated plugin; reopen the launcher and press `A` to
arm the new package. Updates are disabled while a package is armed.

The update channel remains unpublished until console validation. The release
maintainer can generate `updates/stable.txt` and its three public artifacts
with `tools/prepare_update.py`; game code must not enter `updates/`.

See [the stock plugin integration notes](docs/stock-plugin-boundary.md).
The [stock LayeredFS documentation](https://github.com/ouncebrew/kaihen/blob/main/layeredfs/README.md)
defines the package path and launch behavior. The bundled `kaihen/libkaihen`
runtime is ISC licensed; this loader's source is GPL-2.0-only (see `LICENSE`).
