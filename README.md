# Sloperina GZ launcher for stock kaiHEN

The launcher builds a private Sloperina ExeFS package from your installed
Ocarina of Time 1.0.0 or 1.1.1, then stages it through stock kaiHEN LayeredFS.
It detects the OoT version automatically. No kaiHEN plugin or HEN modification
is required.

## Install

1. Install OoT **1.0.0 or 1.1.1** on the console.
2. Download `sloperina-stock-kaihen-v0.4.0.zip` from the
   [v0.4.0 release](https://github.com/JakeButf/ns2jb-gz-loader/releases/tag/v0.4.0).
   Extract its `kaihen/` and `switch/` folders to the SD card root.
3. Check these paths on the SD card:

   | Path | Contents |
   | --- | --- |
   | `/switch/sloperina-gz.nro` | Launcher |
   | `/kaihen/sloperina-gz/subsdk1` | Sloperina game module |
   | `/kaihen/sloperina-gz/oot-1.0.0.ips` | OoT 1.0.0 patch |
   | `/kaihen/sloperina-gz/oot-1.1.1.ips` | OoT 1.1.1 patch |

4. If you installed v0.3.0 or earlier, remove the obsolete
   `/kaihen/plugins/sloperina-loader.nso`. The launcher no longer opens it.
5. Open the Sloperina GZ launcher from the homebrew menu and press **A**.
   It checks the installed OoT build, creates the private package on the SD
   card, verifies it, and arms the next normal OoT launch. The first build may
   take a while.
6. Close OoT with HOME and open it normally. No button needs to be held and
   there is no time limit. Press **B** in the launcher to cancel an armed
   package.

The launcher creates `current.bin` and the SHA-named `.nsp` itself from your
installed game. They are **not** downloads and are never included in the ZIP.
The active package is `/kaihen/contents/0400486024dec000/exefs.nsp`.

If **A** says the installed OoT build is unsupported, check the game's update
version. If another mod already owns the active `exefs.nsp`, the launcher
refuses to replace it. Remove that mod before arming Sloperina.

## Updates

Press **Y** to check the [versioned update manifest](updates/stable.txt) on
GitHub. Press **Y** again to install a checked update. The launcher verifies
SHA-256 hashes for the new launcher and Sloperina module, then updates the
private package locally. Reopen the launcher and press **A** to arm it.
Updates are unavailable while a package is armed; press **B** first.

The v0.3.0 launcher cannot use this update path when its plugin is missing.
Install the v0.4.0 ZIP once to switch to the self-staging launcher.

## How it works

The launcher reads the installed game's CodeFS through kaiHEN's Loader
session. It identifies 1.0.0 or 1.1.1, decodes the ZBIC `main`, applies the
matching pinned IPS patch, and writes a verified PFS0 archive containing
the Sloperina module. It verifies the archive again while copying it to
`exefs.nsp`. Stock kaiHEN LayeredFS reads that file on the next OoT launch.
The package contains game code, so the launcher builds it only on the user's
console and the repository never publishes it.

To build from source, build `launcher/` with the Switch 2 devkit, libounce,
and the bundled `kaihen/libkaihen` headers. Generate the update channel with
`tools/prepare_update.py`. See [the stock kaiHEN integration](docs/stock-plugin-boundary.md).
The bundled Zstandard decoder uses its [BSD license](launcher/vendor/ZSTD-LICENSE)
and the ZBIC table decoder its [MIT license](launcher/vendor/ZBIC-LICENSE).
This loader is GPL-2.0-only ([LICENSE](LICENSE)).
