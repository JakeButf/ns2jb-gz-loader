# Stock plugin boundary

Target: a separate NSO in `/kaihen/plugins`, loaded by unmodified kaiHEN, that
prepares Sloperina and arms the next normal OoT launch without a button chord.

The existing HEN fork performs the handoff by parking Loader's wait, reading
the pending CodeFS request, and exchanging the domain object for a verified
private package. Its `GameArm` receives `HenGameConfig`, two batches of copied
handles, a Loader root, and a bootstrap process handle before starting. The
bootstrap builds those values from its exploit input and transfers them in
`kaihen/bootstrap/source/main.cpp` (`_launchArmGame`). The HEN implementation
consumes them in `kaihen/hen/source/game_arm.cpp` (`configure`, `adoptHandles0`,
`adoptHandles1`, `adoptLoaderRoot`, `start`).

The stock plugin runtime gives an NSO its own SM proxy session and FS root,
plus an optional control session for launcher IPC. It does not give the plugin
Loader gate metadata, the waiter's worker/event handles, the FS process handle,
or the private RO reader session. The relevant contract is
`kaihen/libkaihen/include/kaihen/plugin.h` and `libkaihen/PLUGINS.md`.

The public HEN homebrew protocol can clone the Loader root (`GetLoaderRoot`),
but that is only one of the inputs the handoff needs. It has no command to
transfer the gate configuration or to ask HEN to arm a plugin-supplied CodeFS
package for a normal launch. `kaihen/libkaihen/include/kaihen/protocol.h`
contains the public command list. RO's private process-memory commands are
restricted to the FS process and do not inject Sloperina into OoT.

This establishes a concrete limit of the *current stock interfaces*, not a
proof that an independent plugin is impossible. A plugin would need a new,
independently validated method to observe and replace OoT's CodeFS request or
to load the module safely before game initialization, while coexisting with
HEN's existing game arm. No such method is implemented or hardware qualified
in this repository. Packaging the old HEN fork as a plugin would leave those
missing handles unresolved.
