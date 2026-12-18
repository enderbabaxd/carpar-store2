# CARPAR STORE 2.0 ULTRA — PS4 Homebrew Store Base

CARPAR STORE is an SDL2-based PS4 homebrew storefront foundation built for OpenOrbis. The current source tree is an early functional base, not yet the full feature set described in the CARPAR STORE 2.0 ULTRA specification.

## Current implementation

- SDL2 storefront UI with category tabs and a controller-driven search keyboard.
- JSON catalogue loading and basic category/title/description filtering.
- Cover-image download and local cache.
- One active PKG download, transfer progress, cancellation on application shutdown, and HTTP Range resume when the server supports it.
- Local `.pkg` discovery in the app download directory and configured USB paths.
- PS4-only install call path through `SceAppInstUtil`.
- Basic PS4 system notifications and visual settings for transfer buffer/TCP NoDelay.

Not yet implemented: a persistent multi-job download queue, pause/resume controls in the UI, SHA-256 catalogue verification, favourites/history/settings persistence, remote catalogue refresh, pagination, a complete library manager, and the full Download Center. The current example catalogue contains placeholder entries with empty download and cover URLs. No commercial game PKG links are included.

## OpenOrbis dependencies

The SDK headers and libraries must be for the PS4 target. Host Ubuntu development libraries are not interchangeable with PS4 libraries.

Required SDK/port-library headers and libraries include:

- OpenOrbis C/C++ runtime and `link.x` / `crt1.o`
- SDL2, SDL2_image, SDL2_ttf
- libcurl and zlib
- OpenOrbis libraries referenced by the PS4 platform layer (`SceSysUtil`, `SceAppInstUtil`, network/system libraries)

The base OpenOrbis SDL2 sample documents the canonical cross-compile layout. This project's Makefile follows its key compiler setup: the OpenOrbis root is passed as `-isysroot`, and SDK include directories are passed with `-isystem`.

## Build a PS4 PKG (Linux / WSL2)

1. Install PacBrew and its OpenOrbis toolchain/portlibs packages. The repository's GitHub Actions workflow uses the PacBrew package set so SDL2_ttf, libcurl, FreeType, and their PS4-target dependencies are available.
2. Load the toolchain environment (the default PacBrew installation path is shown):

   ```bash
   source /opt/pacbrew/ps4/openorbis/ps4vars.sh
   ```

   For a manually installed SDK, set `OO_PS4_TOOLCHAIN` to the directory containing `link.x`, `include/`, `lib/`, and `bin/`, and make sure all required PS4-target port libraries are installed in that same SDK.

3. Build and package:

   ```bash
   chmod +x build_pkg.sh
   ./build_pkg.sh
   ```

The expected package name is `IV0000-CRPR00001_00-CARPARSTORE00001.pkg`.

## GitHub Actions

The workflow installs `ps4-openorbis` and `ps4-openorbis-portlibs` through PacBrew, validates the sysroot layout and required PS4-target port libraries, then runs `build_pkg.sh`. It fails early with the missing library name instead of attempting to link against incompatible host libraries.

## Installation behavior

PKG installation is deliberately not simulated in the desktop preview. The PS4 install path requires a real PS4 environment and valid platform permissions. A PC build reports that installation is unsupported instead of showing a false success message.

## Identity and license

- Application name: CARPAR STORE 2.0 ULTRA
- TITLE_ID: `CRPR00001`
- CONTENT_ID: `IV0000-CRPR00001_00-CARPARSTORE00001`
- Source license: MIT (`LICENSE`)
