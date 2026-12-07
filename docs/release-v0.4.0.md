# Sloperina GZ v0.4.0

The launcher now stages the verified private OoT package on SD itself. It no
longer opens the `sloperina-loader` plugin service, which was unavailable on
some kaiHEN installations (`0x00001759`). Stock kaiHEN LayeredFS still serves
the package on the next normal OoT launch.

Install the ZIP's `kaihen/` and `switch/` folders at the SD root. Remove the
obsolete `/kaihen/plugins/sloperina-loader.nso` if present. Open the launcher,
press **A** to build and arm, close OoT with HOME, then launch OoT normally.
The launcher detects OoT 1.0.0 or 1.1.1 automatically. **B** cancels an armed
package; **Y** checks for launcher and Sloperina module updates.

The package transform and staging code build against the ounce Switch 2 devkit.
The public ZIP contains no game CodeFS or private package. Console launch
behavior still needs verification on affected setups.

`sloperina-stock-kaihen-v0.4.0.zip` SHA-256:
`96405a4c936bb42b9a1aa811b155e27fdf2e56b29a637a571ab092b2bf99d819`
