# Sloperina GZ launcher for stock kaiHEN

The launcher builds a private Sloperina ExeFS package from your installed
Ocarina of Time 1.0.0 or 1.1.1, then stages it through stock kaiHEN LayeredFS.
It detects the OoT version automatically. No kaiHEN plugin or HEN modification
is required.

## Install

1. Install OoT **1.0.0 or 1.1.1** on the console.
2. Download `sloperina-stock-kaihen-v0.5.2.zip` from the
   [v0.5.2 release](https://github.com/JakeButf/ns2jb-gz-loader/releases/tag/v0.5.2).
   Extract its `kaihen/` and `switch/` folders to the SD card root.
3. Check these paths on the SD card:

   | Path | Contents |
   | --- | --- |
   | `/switch/sloperina-gz.nro` | Launcher |
   | `/kaihen/sloperina-gz/subsdk1` | Official Sloperina console module |
   | `/kaihen/sloperina-gz/oot-1.0.0.ips` | Matching official 1.0.0 patch |
   | `/kaihen/sloperina-gz/oot-1.1.1.ips` | Matching official 1.1.1 patch |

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

Press **Y** to check the [official release update feed](updates/official/stable.txt)
on GitHub. Press **Y** again to install the checked update. The launcher
verifies SHA-256 hashes for the official console module, both matching patches,
and the launcher. Reopen the launcher and press **A** to rebuild and arm the
private package. Updates are unavailable while armed; press **B** first.

The [daily sync workflow](.github/workflows/sync-sloperina.yml) tracks the
latest [official Sloperina release](https://github.com/PracticeROM/sloperina/releases).
It imports the release's `files/console/exefs/subsdk1` and both console IPS
patches into the update feed. The v0.5.2 ZIP starts with official Sloperina
v0.0.18. `UPDATE-MANIFEST.txt` and `SLOPERINA-SOURCE.txt` in the ZIP record
the exact release and file hashes.

If v0.5.1 shows **Last check failed (0x00001759)** after **A**, press **Y**
to check for this update and **Y** again to install it. Reopen the launcher,
then press **A**. If an older launcher says **Could not mount the SD card**
after **Y**, install the v0.5.2 ZIP manually because that updater cannot write
its replacement. The [legacy bootstrap feed](updates/stable.txt) remains
available for v0.4.0 users whose updater can access SD. v0.3.0 and earlier
need the ZIP.

## How it works

The launcher reads the installed game's CodeFS through kaiHEN's Loader
session. It identifies 1.0.0 or 1.1.1, decodes the ZBIC `main`, applies the
matching official console IPS patch, and writes a verified PFS0 archive
containing the official `subsdk1` module. It verifies the archive again while
copying it to `exefs.nsp`. Stock kaiHEN LayeredFS reads that file on the next OoT launch.
The package contains game code, so the launcher builds it only on the user's
console and the repository never publishes it.

To build from source, build `launcher/` with the Switch 2 devkit, libounce,
and the bundled `kaihen/libkaihen` headers. Generate the update channel with
`tools/prepare_update.py`. See [the stock kaiHEN integration](docs/stock-plugin-boundary.md).
The Sloperina module and patches come from [PracticeROM/sloperina](https://github.com/PracticeROM/sloperina)
and are GPL-3.0 licensed ([license](SLOPERINA-LICENSE)); the loader source is
GPL-2.0-only ([LICENSE](LICENSE)).
The bundled Zstandard decoder uses its [BSD license](launcher/vendor/ZSTD-LICENSE)
and the ZBIC table decoder its [MIT license](launcher/vendor/ZBIC-LICENSE).
