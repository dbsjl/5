# VK provider for RVideo

The provider calls VK `video.search` directly over PSP Wi-Fi through the pinned Tilefinch transport.

- `vk_api.c`: UTF-8 URL builder; restricts search to VK-hosted videos.
- `vk_json.c`: bounded parser for up to 20 results and progressive MP4 240p/360p URLs.
- `vk_job.c`: cooperative search job for the interactive UI.
- `vk_token.c`: reads the local `vk_token.txt` file.
- `vk_search.c`: synchronous transport prototype retained for provider-level use.
- `test_vk_api.c`, `test_vk_json.c`: portable host tests.

The Russian PSP interface and playback handoff live in `../app/main.c`. The app uses the direct media-source route for MP4 and will report when a result has no suitable progressive file.

**Not yet verified:** PSPDEV build, real VK account/token response, VK CDN byte-range behavior, and playback on PSP-3004. This code is not yet a tested installable EBOOT.
