# Sloperina Switch 2 loader

This is a separate working copy of the Sloperina kaiHEN fork and launcher.
It is based on the locally tested hotfix sources. The original files remain
outside this repository for rollback.

## Launch

Run this fork of kaiHEN and open `sloperina-test.nro` from its homebrew menu.
Press A to check the installed OoT build and private CodeFS package. Once the
check succeeds, the loader stays armed without a button chord or a launch
deadline. Close OoT, then open it normally. An unrelated title or an R launch
leaves the selection armed for a later normal OoT launch. Reopen the launcher
to cancel it. An in-progress CodeFS exchange still has a safety timeout.

This fork must be installed through the exploit's kaiHEN deployment path. The
exploit itself only starts kaiHEN; this repository does not make an arbitrary
stock or modern loader able to replace compressed CodeFS files.

## Updates

From an idle launcher, press Y to check the repository's `updates/stable.txt`
over HTTPS. If a newer version is listed, press Y again to download the HEN
loader, Sloperina module, and launcher. Each binary is checked against the
manifest's SHA-256 before use. The module replaces only `subsdk1` in the
user's existing private CodeFS archive. The resulting archive is named by its
hash, checked on disk, and selected with `current.bin`. Loader and launcher
files keep `.previous` copies. Restart the console to load the new HEN.

The console needs the existing `kaihen/sloperina-test/current.bin` and matching
private package. Package contents, game files, and keys never appear in this
repository or the update channel. Updates are built with
`tools/prepare_update.py`; publish its four `updates/` files in one Git commit.
The current release channel is pinned to `JakeButf/sloperina-loader` on GitHub.

The network updater and new no-chord launch behavior compile and pass host
control tests, but have not yet been tested on a Switch 2. Treat this as a
release candidate until the full check, launch, update, and rollback flow is
verified on hardware.

The loader currently targets Ocarina of Time program `0400486024DEC000`,
game version 1.0.0, and one verified CodeFS package. It must be adapted and
tested before use with another game build, kaiHEN release, or exploit chain.

Game files, keys, console addresses, and prepared CodeFS packages are excluded.
The update channel carries only HEN, Sloperina, and launcher binaries.

The `kaihen/` fork is GPL-2.0-only. See its `LICENSE` and source headers.
