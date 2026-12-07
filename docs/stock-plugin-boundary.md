# Stock plugin integration

Target: a separate NSO in `/kaihen/plugins`, loaded by unmodified kaiHEN, that
checks the user's private Sloperina package and arms the next normal OoT launch.

The old fork parked Loader's wait and exchanged a CodeFS domain object. That
required `HenGameConfig`, worker and event handles, an FS process handle, an RO
reader session, and Loader gate metadata transferred privately from bootstrap
to HEN. Stock plugins do not receive those values, so that code cannot simply
be linked into a plugin.

Current stock kaiHEN offers a simpler path: LayeredFS reads a title's
`sdmc:/kaihen/contents/<folder-id>/exefs.nsp` when the game launches. Its
ExeFS view uses the game's signed `main.npdm` and serves the package's code
members. OoT's Switch 2 folder is `0400486024dec000`. A plugin can verify the
existing private Sloperina PFS0 archive, copy it to that location atomically,
and leave it armed without a button chord or launch deadline. The next normal
OoT launch uses it. The launcher makes the package from the user's own
installed game; the package never ships in the public repo.

The launcher checks the installed game through HEN's public `GetLoaderRoot`
command. It identifies OoT 1.0.0 or 1.1.1 from the original `main` header and
NPDM, decodes the ZBIC `main`, applies that build's pinned IPS to its mapped
image, encodes the patched NSO, adds the other pinned game
members and the public Sloperina module, then writes `current.bin` and the
SHA-named private package on the SD card. It verifies the resulting package
before asking the plugin to stage it. The update prompt fetches public plugin,
launcher, and module builds; it rebuilds the private package locally.

The [stock LayeredFS documentation](https://github.com/ouncebrew/kaihen/blob/main/layeredfs/README.md)
specifies the path, launch-time behavior, PFS0 support, and signed NPDM rule.
The [stock plugin API](https://github.com/ouncebrew/kaihen/blob/main/libkaihen/include/kaihen/plugin.h)
specifies startup and launcher IPC. This path is present in the kaiHEN fork
recommended by [Civ-Autoloader](https://github.com/SeanHeuc/Civ-Autoloader/blob/main/README.md).

The plugin and launcher now build as independent binaries. The plugin's
`Prepare` command verifies the current descriptor, six PFS0 members, package
hash, and SD readback before publishing the LayeredFS package. It refuses to
replace an existing `exefs.nsp` unless its hash matches the marker previously
written by this plugin. `Cancel` verifies the same marker before removal.
The plugin publishes its service before mounting the SD card, so a temporary
mount failure does not make the plugin disappear. Only `sloperina-loader.nso`
belongs in `/kaihen/plugins`; the game module stays in `/kaihen/sloperina-gz/`.
The deterministic `main` transform reproduces the pinned local OoT 1.0.0 and
1.1.1 outputs. The complete 1.0.0 PFS0 package matches the reference byte for
byte, and both versions pass the private package verifier. Console launch
behavior remains to be checked on the target setup.
