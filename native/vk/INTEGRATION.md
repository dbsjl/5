# RVideo integration status

## Implemented in this branch

- `vk_api.c`: bounded VK `video.search` URL builder with UTF-8 percent encoding and the `filters=vk` restriction.
- `vk_json.c`: bounded JSON parser for up to 20 results, titles, IDs, duration and progressive MP4 variants (240p/360p).
- `vk_job.c`: cooperative begin/pump/end search job over Tilefinch's PSP background transport.
- `vk_token.c`: local token-file reader; token files are excluded from Git.
- `native/app/main.c`: Russian-language PSP UI, system-keyboard search, result list, and direct MP4 playback call.
- `native/native.cmake` and `rvideo.cmake`: native PSP target definitions using the pinned Tilefinch runtime.
- `scripts/build_rvideo.sh`: PSPDEV build entry point.
- Host-side regression tests and GitHub Actions workflow for the portable VK URL/JSON code.

## Playback route

When a result advertises a progressive MP4, the UI calls Tilefinch's page-media source route with a no-CORS media request and no cookies. The media engine probes byte-range support before decoding. A result without a 240p/360p MP4 is shown as unavailable. This route is implemented in source but has not yet been validated against VK CDN responses or on PSP hardware.

## Token file

Place a plain-text file named `vk_token.txt` beside `EBOOT.PBP`. It must contain only the user's VK access token on one line. The file is not committed or logged by RVideo. Do not share it in chat, issues, screenshots, or source code. The app currently has no token-entry screen.

## Build and verification

Run the upstream bootstrap in `vendor/komi-tube`, then from the repository root run:

```sh
sh scripts/build_rvideo.sh
```

The expected output directory is `vendor/komi-tube/build-preset-psp/rvideo/`. This build has not yet been run in the current environment. No EBOOT.PBP or PSP-3004 hardware test is being claimed.

## Remaining work

1. Build with the pinned PSPDEV/PSPSDK toolchain and fix any compile/link errors.
2. Test the VK API response shape and token permissions with a real user token kept locally.
3. Verify CDN byte-range responses, redirects, TLS and codec compatibility.
4. Test search, playback, pause, seek and exit on a PSP-3004 with CFW.
5. Add an in-app token setup screen and improve unsupported-video feedback.
