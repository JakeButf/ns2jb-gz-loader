# Sloperina GZ stock kaiHEN v0.1.0

First release of the stock kaiHEN plugin and launcher.
No HEN, bootstrap, or Civ7 exploit modification is included.

**Installation is incomplete for new users.** The launcher does not create
`current.bin` or the SHA-named `.nsp`, and no public package builder is included.
The plugin and launcher cannot complete an install from these two downloads
alone. Console plugin startup is not yet validated on Civ7 setups.

## Files

- `sloperina-stock-kaihen-v0.1.0.zip`: copy its `kaihen/` and `switch/`
  folders to the SD root.
- `sloperina-module-v0.0.10.nso`: Sloperina module for building a private
  package from your own OoT 1.0.0 game. **Do not place it in `/kaihen/plugins`:**
  it is a game module, not a kaiHEN plugin, and can crash if loaded as one.

SHA-256:

- ZIP: `7fc8c6c058b316d5c3bd783b0656bccacd140360c9eda5ec96258d436e415078`
- Module: `790c8a3babbc46f95f6cd0af577be44c8376900ae32d88aa2b39fbc26b3550e3`

Your private `current.bin` and matching SHA-named `.nsp` package must be in
`/kaihen/sloperina-gz/`. The release contains no game code or package.
If the launcher says `Plugin unavailable` immediately, inspect
`/kaihen/plugin-status.txt` after boot and report its Sloperina line and the
kaiHEN build. Missing private package files are a separate, later check.
Earlier copies of v0.1.0 need a manual reinstall from the corrected ZIP:
cancel an armed package, move the private descriptor and matching package to
the directory above, replace the binaries, and remove the old launcher file.
The `Y` updater sees both copies as the same version.
Restart kaiHEN, open the launcher from OoT homebrew, press `A`, close OoT, and
then launch OoT normally. The full instructions are in the README.

The plugin and launcher compile, and the package verifier passes against the
existing private package. Plugin startup and game launch have not yet been
verified on a console. The GitHub update manifest publishes this version, so
the launcher's `Y` check reports that it is current. Later versions can use
the same channel.
