# Sloperina GZ stock kaiHEN v0.1.0

First release of the stock kaiHEN plugin and launcher.
No HEN, bootstrap, or Civ7 exploit modification is included.

## Files

- `sloperina-stock-kaihen-v0.1.0.zip`: copy its `kaihen/` and `switch/`
  folders to the SD root.
- `sloperina-module-v0.0.10.nso`: Sloperina module for building a private
  package from your own OoT 1.0.0 game. Do not copy it directly to the SD root.

SHA-256:

- ZIP: `4a173ccb46ca95183669b1c2a338b78456b0503f62017367d8d601af1e1e81f5`
- Module: `790c8a3babbc46f95f6cd0af577be44c8376900ae32d88aa2b39fbc26b3550e3`

Your private `current.bin` and matching SHA-named `.nsp` package must be in
`/kaihen/sloperina-gz/`. The release contains no game code or package.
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
