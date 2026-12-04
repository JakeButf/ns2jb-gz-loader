# Sloperina Switch 2 loader

**Status: architecture prototype, not a distributable loader.** No update
channel or installable release is published from this branch.

The intended design is a Sloperina plugin loaded by **stock kaiHEN**, with no
changes to kaiHEN HEN or bootstrap. The code currently in `kaihen/` is an
earlier HEN fork. Its launcher calls private HEN commands, so it does **not**
meet that design. It is kept here as a reference and rollback point; do not
install its staged binaries.

## Why the fork cannot simply become a plugin

Stock plugin startup supplies a plugin with its own SM session and FS root.
The CodeFS handoff in this prototype also needs Loader gate configuration,
worker and event handles, an FS process handle, an RO memory reader session,
and a Loader root. Stock bootstrap passes those to HEN through its private
`HenGameConfig` and handle transfer, not to plugins. The plugin API does not
offer an equivalent handoff. See [the boundary analysis](docs/stock-plugin-boundary.md).

The no-button arming behavior and update prompt compiled, and host tests pass,
but neither was tested on a Switch 2. The update manifest and binaries were
removed from the default branch after this architecture mismatch was found.

Game files, keys, console addresses, and prepared CodeFS packages are not in
this repository. The historical `kaihen/` fork is GPL-2.0-only; see its
`LICENSE` and source headers.
