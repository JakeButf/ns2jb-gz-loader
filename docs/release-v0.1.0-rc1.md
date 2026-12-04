# Sloperina GZ stock kaiHEN v0.1.0-rc1

First public console test build of the stock kaiHEN plugin and launcher.
No HEN, bootstrap, or Civ7 exploit modification is included.

## Files

- `sloperina-stock-kaihen-v0.1.0-rc1.zip`: copy its `kaihen/` and `switch/`
  folders to the SD root.
- `sloperina-module-v0.0.10.nso`: Sloperina module for building a private
  package from your own OoT 1.0.0 game. Do not copy it directly to the SD root.

SHA-256:

- ZIP: `74494caf9aa2c6ad1a55519f1a8ee23f2c84a0f9d3d5a76683030e5c8acb114a`
- Module: `790c8a3babbc46f95f6cd0af577be44c8376900ae32d88aa2b39fbc26b3550e3`

Your private `current.bin` and matching SHA-named `.nsp` package must be in
`/kaihen/sloperina-test/`. The release contains no game code or package.
Restart kaiHEN, open the launcher from OoT homebrew, press `A`, close OoT, and
then launch OoT normally. The full instructions are in the README.

The plugin and launcher compile, and the package verifier passes against the
existing private test package. Plugin startup and game launch have not yet
been verified on a console. The GitHub update manifest is not active in this
prerelease, so the launcher's `Y` check currently reports it unavailable.
