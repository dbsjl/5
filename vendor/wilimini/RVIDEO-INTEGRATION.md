# RVideo integration notes

This directory is a source snapshot of the WiliMini PSP decoder at
`23f4d4ff423544a40bc2ada772ecf9823d8d944e`. It is not yet a linked backend.

## Verified build boundary

RVideo's current build enters through `scripts/build_rvideo.sh`, configures
the pinned Tilefinch PSP project, and injects `native/native.cmake` through
`rvideo.cmake`. The native target currently links Tilefinch's media
libraries and the PSP transport libraries; it does not define WiliMini's
`pspvideo` static target or link WiliMini's PSP FFmpeg archives.

WiliMini's decoder is not a standalone drop-in archive. Its upstream CMake
build compiles `decoder/src/player.c` plus VFPU and ME pipeline objects,
includes the platform headers, and links a PSP-specific FFmpeg build. The
H.264 ME pipeline relies on upstream FFmpeg patches, especially
`0004-psp-me-frame-pipeline.patch`, which adds decoder hooks. Linking the
current Tilefinch software decoder in place of that FFmpeg build would not
satisfy the ABI or behavior expected by this player.

The decoder source also includes `psp_profile.h`; this header is not present
in the pinned upstream tree as a tracked source file. It is supplied by the
upstream build/dependency environment and must be traced before compiling.
The small `decoder/Makefile` in the upstream snapshot includes
`decoder.mk`, which is not part of the tracked upstream tree; it is not a
usable build entry point by itself. Use the upstream root CMake configuration
as the authoritative build description.

## Integration sequence

1. Reproduce WiliMini's FFmpeg build and exact PSP patch set as a separately
   namespaced dependency. Do not reuse Tilefinch FFmpeg objects or headers.
2. Build `pspvideo` and its ME bridge against that exact FFmpeg installation.
3. Add an RVideo presenter adapter for `PspVideoPresenter` using the existing
   PSP GE display path, with ownership and frame lifetime matching the API.
4. Implement a bounded, cancellable RuTube source adapter. A live HLS playlist
   cannot be exposed as a pretend random-access file: the adapter must provide
   stable byte offsets over a remuxed/virtual seekable stream, or use an
   explicit non-seekable/live mode with seeking disabled.
5. Wire cancellation, exit, and power lifecycle before enabling the backend.
   Keep Tilefinch playback selectable until hardware validation is complete.

## Current state

The decoder and its minimal logging/device platform support are vendored.
No RVideo source file calls `psp_video_play()`; no RuTube source or GE
presenter adapter exists yet. No PSP binary has been built from this port.

## Build milestone added on the port branch

`rvideo-decoder.cmake` now defines an isolated PSP FFmpeg ExternalProject
using the pinned n6.1.2 revision and the exact WiliMini patch series. The
configuration includes the MPEG-TS demuxer in addition to MOV/FLV so a future
RuTube HLS adapter can feed concatenated TS segments. It also compiles the
WiliMini decoder in SC-only mode as a first build milestone; this avoids
claiming the ME backend is ready before the bridge loader is integrated.

`native/native.cmake` makes the decoder build a dependency of both RVideo
ELF/PRX targets on this branch. This is compile validation only: the archive
is not linked into the RVideo executable and the existing Tilefinch playback
path remains active. The GitHub Actions PSP build is now enabled for this
branch so compile errors can be caught without using the PSP.

The WiliMini GE YUV presenter implementation (`client/ge_yuv_renderer.cpp`
and its header) is now vendored as a reference for the RVideo presenter
adapter. It still needs to be wrapped in RVideo's display-surface lifecycle:
claim/release the 8888 video scanout, start/finish the GE list, and ensure
the frame planes remain valid until GE completion. It is not yet called by
the RVideo executable.

The first PSP CI pass completed the pinned FFmpeg patch/build/install stage.
The first decoder compile then exposed two missing upstream build definitions:
the generated `build_diagnostics.h` and `PSP_BUILD_ID` compile definition.
Both are now supplied by the RVideo CMake target, and a fresh CI pass is
running against that correction.
