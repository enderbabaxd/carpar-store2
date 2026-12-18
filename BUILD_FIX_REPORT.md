# CARPAR STORE 2.0 ULTRA — Build fix report

## What was corrected

1. **OpenOrbis sysroot configuration:** the compile command previously used ordinary `-I` include paths and did not set `-isysroot`. The Makefile now uses the OpenOrbis sysroot and `-isystem` include paths in the same general arrangement as the upstream OpenOrbis SDL2 sample. This addresses the reported C library declaration failures (`nanosleep`, `locale_t`, locale masks, and `isascii`) at their build-configuration source rather than adding ad-hoc declarations.
2. **Link configuration:** the linker now receives the CRT and object files before the dependent libraries, and uses the standard OpenOrbis C/C++ runtime libraries in addition to the application's PS4/SDL/network libraries.
3. **CI dependencies:** the workflow now installs the OpenOrbis toolchain and PS4 port libraries through PacBrew. This matters because libraries such as SDL2_ttf and libcurl must be compiled for the PS4 target; Ubuntu host libraries are not valid substitutes.
4. **Download safety:** downloads are written to `.part` files and only renamed to their final name after a successful HTTP transfer. HTTP URLs are restricted to HTTP(S), TLS certificate verification stays enabled, and a server that ignores a Range request causes a clean full-download retry instead of appending a second full copy to a partial file.
5. **Thread shutdown:** cover-download workers are owned and joined by the application instead of detached, so `curl_global_cleanup()` does not race with detached network work.
6. **Resume cancellation safety:** if a server ignores Range and returns HTTP 200, an interrupted append attempt is discarded instead of leaving a corrupt `.part` file for the next launch.
7. **No fake PC install success:** the desktop path now reports PKG installation as unsupported instead of returning success for a simulated install.
8. **UI accuracy and metadata:** the download action is labelled “İNDİR” (rather than implying an automatic install), and the SFO title identifies the app as CARPAR STORE 2.0 ULTRA.

## Checks run in this workspace

- C++ host syntax checks passed for `catalog.cpp`, `network.cpp`, and `ps4_platform.cpp`.
- Network transfer test passed for a server that supports HTTP Range (`206 Partial Content`); a pre-existing `.part` file resumed to the exact expected output.
- Network transfer test passed for a server that ignores Range (`200 OK`); the downloader restarted cleanly and produced the exact expected output.
- Non-HTTP(S) URL rejection test passed.
- `build_pkg.sh` Bash syntax check passed.
- GitHub Actions workflow YAML parse passed.
- Makefile dry-run showed the intended OpenOrbis target/sysroot/include flags and link command.
- `main.cpp` was not host-compiled in this workspace because SDL2/SDL2_image/SDL2_ttf development headers are not installed here; the actual PS4 toolchain build is still required to validate that translation unit.

## Not verified / remaining work

- This workspace does not contain the OpenOrbis toolchain or PS4 port-library sysroot, so a real PS4 cross-compile, `PkgTool.Core` package build, and console boot test could not be run here.
- The large CARPAR STORE 2.0 ULTRA feature brief is not yet fully implemented. In particular, the current source still needs a persistent multi-task download queue, UI pause/resume/cancel controls, SHA-256 verification, persistent settings/favourites/history, remote catalogue refresh and pagination, richer library screens, and full PS4 hardware validation.
- The catalogue entries are examples only and do not include real package URLs or commercial game files.

A successful host syntax/test check is not the same as a successful PS4 PKG build. The GitHub Actions run remains the final cross-compilation and package-generation check.
