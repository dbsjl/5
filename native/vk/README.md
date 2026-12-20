# VK provider (native PSP)

`vk_api.c` is the first portable part of the VK provider. It builds a bounded HTTPS `video.search` URL and percent-encodes both UTF-8 search text and the user token. It does not contain a token and must never log the resulting URL.

## Integration contract

1. Obtain a user OAuth token on the PSP (or enter one into a local configuration file). Never commit it, print it, or send it to a support chat.
2. Call `rv_vk_build_search_url(query, token, url, sizeof url)`.
3. Fetch the URL through Tilefinch's existing PSP HTTPS transport/session, not a separate PC/server.
4. Parse the VK JSON response into the app's result model.
5. For each selected result, inspect only media URLs supplied by VK and choose a compatible progressive MP4 when available. Do not assume every video has one.
6. Hand the chosen URL to the existing native PSP media session only after validating the URL and stream metadata.

## Important status

This is not yet a complete provider. JSON parsing, token-entry UI, response/error handling, VK media URL selection, and wiring into the native app are still required. The API request URL builder can be host-compiled independently; the PSP transport and playback path still require PSPSDK and device testing.
