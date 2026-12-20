# VK provider (native PSP)

This directory contains the first provider implementation for VK Video.

- `vk_api.c` builds a bounded `video.search` request URL and percent-encodes UTF-8 search text and the user token.
- `vk_json.c` parses the VK response into up to 20 video records and selects the highest advertised progressive MP4 variant (240/360/480/720p).
- `vk_search.c` is a synchronous transport prototype.
- `vk_job.c` provides a cooperative scheduler-based begin/pump/end job for interactive UI integration.
- `vk_token.c` reads a user token from a local file without logging it.
- `test_vk_api.c` and `test_vk_json.c` are portable host regression tests.

## Important status

The provider modules are not yet wired into the PSP app UI or media-session lifecycle. The cooperative job exists but is not yet integrated into the screen flow. The parser conservatively selects only 240p/360p MP4 variants. There is no token-entry UI, no integrated result list/player route, no built EBOOT.PBP, and no PSP-3004 hardware validation.

See [INTEGRATION.md](INTEGRATION.md) for the exact remaining work and limitations. Do not treat this directory as a finished app.
