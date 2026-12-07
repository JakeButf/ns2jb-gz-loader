# v0.5.2

Fix **Last check failed (0x00001759)** after pressing **A**. v0.5.1 wrote
the official patch hash into the private package descriptor, but its staging
code still rejected nonzero descriptor fields. Staging now verifies the
matching patch hash and accepts official release changes to the generated
`main` size. The private package verifier follows the same format.

v0.5.1 users can press **Y** to check, then **Y** again to install this
launcher. Reopen it and press **A**. If the updater cannot access the SD card,
install the v0.5.2 ZIP manually by replacing the `kaihen/` and `switch/`
folders on the SD root.

The fix was built with the Switch 2 toolchain. The actual staging source
armed private host packages for both game versions: `rc=0` with 49,860,748
bytes copied for 1.0.0 and 50,020,620 bytes for 1.1.1. Console runtime
confirmation is still pending.
