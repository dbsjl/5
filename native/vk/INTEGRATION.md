# RVideo integration status

## Implemented in this branch

- `vk_api.c`: bounded VK `video.search` URL builder, with percent encoding for UTF-8 query and token.
- `vk_json.c`: bounded JSON tokenizer/parser for `response.items`, title, owner/video IDs, duration and progressive MP4 variants (`mp4_240` through `mp4_720`).
- `vk_search.c`: synchronous direct HTTPS request prototype using Tilefinch `fetch_url`.
- `vk_job.c`: cooperative scheduler-based search job (`begin` / `pump` / `end`) intended for the PSP UI. It does not route through a PC or a web server.
- `vk_token.c`: reads a token from a local file; token files are ignored by Git.
- Host-side regression tests and a GitHub Actions workflow for URL and JSON parsing.

## Compiling the provider with the pinned engine

The optional root `rvideo.cmake` overlay adds the VK provider source files to the native `komi-app` ELF/PRX targets when the engine is configured with `-DKOMI_EXTRA_CMAKE=/absolute/path/to/rvideo.cmake`. This checks that the provider is part of the PSP build graph; it does not connect it to the app's buttons/screens or playback route.

## Still not implemented

This is not yet a working PSP application. The current provider files are not wired into the upstream native app's screen flow. Specifically missing:

1. PSP UI for entering or securely configuring the VK token.
2. Cooperative/pumpable search job. The current `rv_vk_search` uses the synchronous fetch helper and is a transport prototype; calling it directly from the UI would block input while the request runs.
3. Mapping VK result rows into the native app's result list and keeping each media URL with its result.
4. Opening a compatible VK MP4 through the existing PSP media-session page-source path, plus buffering, pause, seek and error UI.
5. A PSPDEV/PSPSDK build and PSP-3004 hardware test.

## VK API behavior

The provider calls `video.search` with the user's token. A token is not included in the repository. The parser conservatively chooses the highest advertised progressive MP4 variant up to 360p, which is a safer starting point for PSP hardware. A result without a 240p/360p MP4 remains a search result with an empty media URL. The player must show an explicit unsupported/unavailable message instead of trying an empty or guessed URL.

## Local token file (development convention)

The token loader accepts a plain-text file path supplied by the app. A local file such as `vk_token.txt` may contain only the token on the first line. It is ignored by Git. Do not share it, add it to issues, or commit it. The PSP app still needs a token-entry/settings screen before this can be considered user-friendly.

## Build and verification

The portable provider tests compile on a normal C compiler. They do not prove PSP compatibility. Full build requires the pinned PSPDEV toolchain and a real PSP-3004 test. Do not distribute an EBOOT until those steps pass.
