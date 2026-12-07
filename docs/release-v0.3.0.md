# Sloperina GZ stock kaiHEN v0.3.0

The launcher now detects installed OoT **1.0.0 or 1.1.1** automatically. It
chooses the matching patch, builds the private package from that game, and
arms the next normal launch. The plugin verifies both build profiles.

Copy the ZIP's `kaihen/` and `switch/` folders to the SD root and restart
kaiHEN. Only `sloperina-loader.nso` belongs in `/kaihen/plugins/`. Open the
launcher from the OoT homebrew menu, press **A**, close OoT with HOME, and
launch it normally. See the [README](../README.md) for exact paths.

The 1.0.0 output remains byte identical to the reference package. The 1.1.1
`main` and complete PFS0 package pass pinned local fixture checks. A console
launch on OoT 1.1.1 has not been verified yet.

`sloperina-stock-kaihen-v0.3.0.zip` SHA-256:
`3db2c00e8e52a272dd6c6d7cb54b944b0388e4fe8a558679dc3ba576b13a7135`
