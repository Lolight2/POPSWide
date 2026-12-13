# Building POPSWide

Use [PSPDEV](https://github.com/pspdev/pspdev) with PSPSDK and GNU Make. Put the toolchain's bin directory on your PATH, then run this from the repository root.

```sh
make -j2
```

The output is `popswide.prx`. Install it with [the default INI](release/popswide.ini) as described in the [README](README.md). A database is optional.

The test release was reproduced with psp-gcc 15.2.0. Its PRX SHA-256 is `4f85100e5a0f345e0677abf7ea72cfa158b6d80f7973b7f0129ded8bff80ae3d`.

## Changing the presentation code

The build includes a generated header for the standalone presentation function. After changing `src/present_core.c` or `include/present_core.h`, run `python3 tools/build_present_blob.py` with Docker available, then rebuild. This helper uses the pspdev/pspdev image. The normal build uses the included header.

## Host checks

On Linux with GCC and Python 3.10 or later, run `sh tests/host-check.sh`. This checks the patch engine, display, preferences, presentation and database tools. It also compiles the plugin against PSP stubs. These checks do not run games or verify hardware compatibility.

Build personal databases separately using [the importer guide](release/DATABASE.md). Keep generated patches, game files, firmware, logs and saves out of contributions.
