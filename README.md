# Sloperina GZ loader for stock kaiHEN

## Current status

This release is **not a complete first-time installer**. The launcher does not
create `current.bin` or the SHA-named `.nsp`, and this repository does not yet
provide a public tool to build them from your own OoT files. You cannot finish
a fresh installation using only the release downloads. Console reports of
plugin startup failure on Civ7 setups are under investigation.

Only `sloperina-loader.nso` from the ZIP belongs in `/kaihen/plugins`.
`sloperina-module-v0.0.10.nso` is a game module for assembling the private
package. It is **not** a kaiHEN plugin. Remove it from `/kaihen/plugins` if you
copied it there, then restart kaiHEN.

This repository contains a kaiHEN **plugin** and a homebrew launcher. It does
not replace or modify kaiHEN HEN, bootstrap, or any exploit.

**First release:** [v0.1.0](https://github.com/JakeButf/ns2jb-gz-loader/releases/tag/v0.1.0).
The plugin and launcher compile with the Switch 2 toolchain, and the package
verifier passes against the existing private OoT 1.0.0 package. Console
validation of the stock plugin path is still pending.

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

## Install the first release

These steps require a private package that you have already assembled from
your own OoT 1.0.0 game. The release does not provide a way to create one.
OoT 1.1.1 is not supported by this loader.

Download `sloperina-stock-kaihen-v0.1.0.zip` from the release and copy its
`kaihen/` and `switch/` folders to the SD root. It installs
`/kaihen/plugins/sloperina-loader.nso` and `/switch/sloperina-gz.nro`.
If you installed an earlier copy of this release, cancel an armed package
before replacing the files, move your private `current.bin` and matching
SHA-named `.nsp` to `/kaihen/sloperina-gz/`, and remove the old launcher file.
The `Y` prompt treats both copies as v0.1.0, so use the ZIP for this correction.
Use a kaiHEN build with plugin and LayeredFS support. The exploit is only the
entry point; this release does not include or alter it.

Put the `current.bin` descriptor and matching SHA-named `.nsp` package built
from **your own OoT 1.0.0 game** in `/kaihen/sloperina-gz/`. Run
`python3 tools/verify_private_package.py <package-directory>` before copying
the private package. The release does not contain game files, a private
package, or a tool to extract your game. Restart kaiHEN to load the plugin.

If the launcher says `Plugin unavailable` immediately, this is before its game
or private-package check. Confirm that the ZIP's `sloperina-loader.nso` is the
only Sloperina file in `/kaihen/plugins`, restart kaiHEN, and inspect
`/kaihen/plugin-status.txt`. Report the Sloperina line from that file and your
kaiHEN build. The current launcher also uses this label for a failed game
check after pressing `A`; `0x00001759` at that point can mean the installed OoT
build failed the pinned 1.0.0 check.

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

The first release includes `updates/stable.txt` and its three public artifacts.
Pressing `Y` checks that manifest and reports that v0.1.0 is current. A later
version can be installed from the same prompt after confirmation. Release
maintainers generate the manifest and artifacts with `tools/prepare_update.py`;
game code must not enter `updates/`.

See [the stock plugin integration notes](docs/stock-plugin-boundary.md).
The [stock LayeredFS documentation](https://github.com/ouncebrew/kaihen/blob/main/layeredfs/README.md)
defines the package path and launch behavior. The bundled `kaihen/libkaihen`
runtime is ISC licensed; this loader's source is GPL-2.0-only (see `LICENSE`).
