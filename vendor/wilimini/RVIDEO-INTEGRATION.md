# RVideo integration notes

This directory is a source snapshot of the WiliMini PSP decoder at
`23f4d4ff423544a40bc2ada772ecf9823d8d944e`.

## Build integration

`native/native.cmake` now compiles the WiliMini GE YUV renderer and links
the isolated `rvideo_wilimini_decoder` archive into both RVideo ELF and PRX
targets. The decoder's public link interface intentionally does not add a
second `pspkernel` archive: the application SDK link already supplies the
kernel imports, and the duplicate archive previously caused `strtol` /
`strtoul` multiple-definition errors.

The decoder build is currently SC-only (`PSP_ME_PIPELINE=0`) and uses the
pinned patched FFmpeg build. The successful PR CI run for commit
`9aa1e34` compiled RVideo and uploaded the `rvideo-psp-build` artifact.
That proves the current compile/link boundary, not runtime playback or
hardware decode. The ME bridge still needs its own build/load integration.

## HLS manifest parser

`native/rutube/hls_manifest.c` is now part of the RVideo target. It parses
one HLS master or media playlist without allocating a playlist-sized buffer.
It resolves relative URLs through Tilefinch's URL resolver and reports
variants, initialization maps, media segments, durations, sequence numbers,
byte ranges, discontinuities, and end-of-list state through callbacks.
Line and URL storage are bounded. AES-128 and other encrypted playlists are
rejected explicitly rather than being passed to the decoder as clear media.
The CI workflow also compiles and runs a host-side parser test covering master
variant attributes, media sequence, map byte ranges, implicit segment byte
ranges, end-list state, and encrypted-playlist rejection.

This is a parser component only. It is not yet called by `play_video()`,
does not issue segment requests, and does not implement the virtual byte
stream required by WiliMini. Implicit byte ranges are accepted only when
they continue the same resource.

## Remaining integration work

1. Select a master-playlist variant and fetch its media playlist.
2. Build a bounded segment reader over the Tilefinch background transport.
   Preserve byte offsets across TS segments and fragmented-MP4 init/media
   fragments; implement stable VOD reads and explicit live/non-seekable mode.
3. Add request cancellation, read interruption for seek, bounded cache
   eviction, and RuTube request-header/cookie propagation.
4. Implement the `PspVideoSource` adapter and connect it to
   `psp_video_play()` in `play_video()`.
5. Connect the new `native/app/wilimini_presenter.cpp` bridge to
   `psp_video_play()`. It owns the GU list, waits for GE completion before
   returning decoded plane memory, publishes through the shared display
   service, and exposes an idempotent close function that restores RGB565.
   The bridge is compiled into RVideo but is not called by `play_video()` yet.
6. Connect player controls, status, audio, seek, and cancellation to the
   existing UI lifecycle.
7. Build and inspect the final EBOOT, then validate on PSP-3004.

## Current runtime boundary

The existing `play_video()` still calls
`psp_media_open_page_hls()`; Tilefinch remains the active playback engine.
No RVideo source file calls `psp_video_play()` yet. The WiliMini decoder
archive and renderer compile into the application, but neither has replaced
the active playback path. No claim of PSP hardware playback is made.
