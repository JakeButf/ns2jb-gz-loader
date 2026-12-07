# Sloperina GZ loader for stock kaiHEN

This package contains a kaiHEN plugin, a homebrew launcher, the Sloperina GZ
game module, and patches for OoT 1.0.0 and 1.1.1. It runs with stock kaiHEN
plugin and LayeredFS support. It does not modify kaiHEN or depend on which
exploit starts it.

## Install

1. Install **Ocarina of Time 1.0.0 or 1.1.1** on the console. The launcher
   detects the installed version automatically; there is no version setting.
2. Download `sloperina-stock-kaihen-v0.3.0.zip` from the
   [v0.3.0 release](https://github.com/JakeButf/ns2jb-gz-loader/releases/tag/v0.3.0).
   Extract its `kaihen/` and `switch/` folders to the root of the SD card.
3. Check the resulting paths:

   | SD path | Purpose |
   | --- | --- |
   | `/kaihen/plugins/sloperina-loader.nso` | The **only** Sloperina file to put in `plugins` |
   | `/kaihen/sloperina-gz/subsdk1` | Sloperina game module |
   | `/kaihen/sloperina-gz/oot-1.0.0.ips` | Patch selected for OoT 1.0.0 |
   | `/kaihen/sloperina-gz/oot-1.1.1.ips` | Patch selected for OoT 1.1.1 |
   | `/switch/sloperina-gz.nro` | Launcher |

4. Remove any `sloperina-module-*.nso` or `subsdk1` that you previously copied
   into `/kaihen/plugins/`. Those are game modules, **not** kaiHEN plugins.
   Restart kaiHEN so it loads the new plugin.
5. Open the Sloperina GZ launcher from the OoT homebrew menu and press **A**.
   It detects the game version, reads your installed OoT files, applies the
   matching patch to the decoded `main`, creates the private package on the SD
   card, verifies it, and arms the next normal OoT launch. The first build may
   take a while.
6. Close OoT with HOME, then open OoT normally. No button needs to be held and
   there is no time limit. In the launcher, **B** cancels an armed package.

You do **not** download or manually create `current.bin` or a SHA-named `.nsp`.
The launcher makes both locally from your installed game. They stay in
`/kaihen/sloperina-gz/` and are not included in this repository or release.

If the launcher says `Loader plugin did not start`, check the first SD path
above, remove game modules from `plugins`, and restart kaiHEN. A failed OoT
check after pressing **A** is a separate issue; check that the installed game
is version 1.0.0 or 1.1.1.

## Updates

Press **Y** in the launcher to check the [versioned update manifest](updates/stable.txt)
on GitHub. When an update is available, confirm its installation in the
launcher. It checks the SHA-256 hashes of the new loader, game module, and
launcher, then updates the private package locally. Updates are disabled while
a package is armed. Restart kaiHEN after updating its plugin, reopen the
launcher, and press **A** to arm the new package.

If an older package is armed, press **B** to cancel it before switching OoT
versions. Users of v0.2.0 on OoT 1.1.1 need to install the v0.3.0 ZIP once;
the older launcher cannot build a 1.1.1 package for its updater.

## How it works

The launcher identifies the installed OoT 1.0.0 or 1.1.1 build through
kaiHEN's Loader session. It decodes the game's ZBIC `main`, applies that
build's pinned IPS patch to the mapped image, and writes a verified PFS0
package with the Sloperina module.
The plugin stages that package at
`/kaihen/contents/0400486024dec000/exefs.nsp` for stock kaiHEN LayeredFS to
serve on the next normal OoT launch. The package contains game code, so it is
built only from the user's own installed game and never published here.

To build from source, build `plugin/` and `launcher/` with the Switch 2 devkit,
libounce, and bundled `kaihen/libkaihen` runtime. Generate the update channel
with `tools/prepare_update.py`. See [stock plugin integration](docs/stock-plugin-boundary.md)
for the implementation boundary. The bundled Zstandard decoder uses its
[BSD license](launcher/vendor/ZSTD-LICENSE); the ZBIC table decoder uses its
[MIT license](launcher/vendor/ZBIC-LICENSE). This loader is GPL-2.0-only
([LICENSE](LICENSE)).
