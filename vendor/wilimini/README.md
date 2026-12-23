# WiliMini PSP decoder vendoring

This directory contains the PSP decoder from WiliMini, copied from upstream commit
`23f4d4ff423544a40bc2ada772ecf9823d8d944e` (2026 source snapshot).

Upstream: https://github.com/wilimini/WiliMini
Upstream decoder documentation: https://github.com/wilimini/WiliMini/blob/main/decoder/README.md
License: GPL-3.0-or-later as stated by the upstream repository's LICENSE file.
The upstream ME MIST bridge also carries its own MIT notice in
`decoder/me/LICENSE.MIST.txt`.

## Why it is vendored

RVideo's current RuTube playback path uses Tilefinch's PSP media backend.
The WiliMini decoder is a separate FFmpeg-based player with its own audio
clock, bounded YUV frame queue, presenter callback, source read interface,
and optional Media Engine reconstruction pipeline. This is the candidate
replacement for the failing Tilefinch playback path.

## Port status

**Source snapshot only; not yet wired into the RVideo executable.**

The WiliMini player is not a drop-in library. It expects WiliMini's PSP
platform logging/results support, FFmpeg built with its PSP-specific patches,
Media Engine bridge setup, and a presenter implementation. RVideo currently
has a different app lifecycle, network source, and UI presenter.

The next integration steps are:
1. Build the vendored decoder as a separate PSP static library against a
   pinned PSP FFmpeg build and its required patches.
2. Add a RVideo adapter implementing `PspVideoSource.read_at/cancel` over
   the RuTube HLS/DASH downloader. HLS media must be exposed as a seekable
   virtual byte stream or remuxed into a supported input; simply handing
   the existing FIFO HLS sample queue to `source_read` is not sufficient.
3. Implement the `PspVideoPresenter` adapter using RVideo's GE renderer and
   OSD, and connect stop/power lifecycle.
4. Make the WiliMini backend selectable behind a build option until real PSP
   playback is validated. Do not remove the old backend before that test.
5. Add a PSP-3004 test build and verify startup, audio, video, seek, cancel,
   and repeated playback on hardware.

No claim is made that this snapshot compiles as part of RVideo or that RuTube
playback is fixed by this vendoring commit.
