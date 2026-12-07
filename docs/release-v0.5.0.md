# v0.5.0

The launcher now uses the official Sloperina console artifact from
[PracticeROM/sloperina v0.0.18](https://github.com/PracticeROM/sloperina/releases/tag/v0.0.18):
its `subsdk1` module and the matching IPS files for OoT 1.0.0 and 1.1.1.
The ZIP includes the upstream source record, update manifest, and GPL-3.0
license alongside the loader files.

Press **Y** in the launcher to check the automatically synced official release
feed, then **Y** again to install a checked release. It downloads the module,
both patches, and launcher with SHA-256 verification. Reopen the launcher and
press **A** to rebuild the private game package.

Existing v0.4.0 launchers with a previously built private package can update
the launcher through their existing **Y** prompt. Reopen the launcher and use
**Y** again to get the official Sloperina files. Install the ZIP manually if
the older updater cannot find a private package. v0.3.0 and earlier need the
ZIP.

The official source, both game builds' transformed output hashes, and the
release ZIP were verified locally. Console runtime behavior still needs
hardware confirmation.
