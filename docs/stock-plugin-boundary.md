# Stock kaiHEN integration

The v0.5.1 launcher stages the verified private PFS0 archive itself. It uses
kaiHEN's public Loader session to read the installed OoT CodeFS and ordinary
SD file access to write `sdmc:/kaihen/contents/0400486024dec000/exefs.nsp`.
Stock [kaiHEN LayeredFS](https://github.com/ouncebrew/kaihen/blob/main/layeredfs/README.md)
reads that file when OoT next launches. No plugin service or kaiHEN changes
are needed.

The package is assembled from the user's installed OoT 1.0.0 or 1.1.1 and
the official Sloperina console module and matching IPS. The launcher pins the
CodeFS build and game member hashes, decodes the ZBIC `main`, applies the IPS
to the mapped image, and verifies the private archive before publishing it.
The update feed verifies downloaded module and patch hashes. The package
contains game code and is never included in the repository or release.

The previous plugin implementation remains in `plugin/` for history. It is
not part of v0.5.1 installation or updates. Existing v0.3.0 installations
can remove `/kaihen/plugins/sloperina-loader.nso` after installing v0.5.1.
