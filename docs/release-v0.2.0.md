# Sloperina GZ stock kaiHEN v0.2.0

This release makes a fresh installation self-contained. The launcher builds
and verifies the private OoT 1.0.0 package from the installed game when you
press **A**. The ZIP includes the loader plugin, Sloperina game module, OoT
patch, and launcher. Only `sloperina-loader.nso` goes in `/kaihen/plugins/`.

Copy the ZIP's `kaihen/` and `switch/` folders to the SD root, restart kaiHEN,
open the launcher from the OoT homebrew menu, and press **A**. Close OoT with
HOME and launch it normally. See the [README](../README.md) for exact paths and
update instructions.

The plugin now publishes its service before mounting SD, and the launcher
shows game check failures separately from plugin startup failures. The
package builder's `main` output and complete PFS0 archive match the pinned
local OoT 1.0.0 fixture byte for byte. Console launch remains to be checked
on the target kaiHEN setup.

`sloperina-stock-kaihen-v0.2.0.zip` SHA-256:
`1fe60dbe84628a7420cc497aeb13041205b4bcb05892373b7e6e99c8481af1d8`
