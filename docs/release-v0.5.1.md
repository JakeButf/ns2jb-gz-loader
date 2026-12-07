# v0.5.1

Fix the launcher's **Could not mount the SD card** error after pressing **Y**.
The launcher now mounts the SD filesystem through kaiHEN's public Loader
session, with the normal system mount as a fallback. The same fix applies
when pressing **A** to build a private package. A failure now includes both
mount result codes on screen.

This hotfix includes the same official Sloperina v0.0.18 console module and
matching OoT 1.0.0 / 1.1.1 patches as v0.5.0.

Anyone seeing the mount error must install the v0.5.1 ZIP manually, because
their current updater cannot write the replacement launcher to SD. Extract
the ZIP's `kaihen/` and `switch/` folders to the SD root, replacing the
older files. Existing private packages are rebuilt when **A** is pressed.

The launcher was rebuilt with the Switch 2 toolchain. Console runtime
confirmation is pending.
