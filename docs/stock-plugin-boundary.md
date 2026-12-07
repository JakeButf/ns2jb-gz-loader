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
OoT launch uses it. The package is made from the user's own game and never
ships in the public repo.

The launcher can check the installed game through HEN's public
`GetLoaderRoot` command before asking the plugin to stage the package. It can
also check this repository for updated plugin, launcher, and Sloperina module
builds. An update still has to rebuild the private package locally with the
new module before publishing a new `exefs.nsp`.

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
The launcher checks the installed game's original main header and NPDM through
the public Loader root before it asks the plugin to prepare. The private
package verifier has passed against the existing OoT 1.0.0 release.

Console validation is still needed to confirm plugin startup, Loader inspection,
LayeredFS handoff, and in-game initialization on the intended stock kaiHEN
build. The public update channel serves the current release, but this
repository does not yet provide a public way to create the required private
package for a new install.
