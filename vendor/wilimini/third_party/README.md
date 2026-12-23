# WiliMini Media Engine dependencies

The original WiliMini repository records these git submodules at the following
commits. This port vendors only the files used by the decoder/bridge build.

- `psp-media-engine-mist`: `5c5743fcfbd237e43b40e783d314a1f8edbe1b60`
  - upstream: https://github.com/mcidclan/psp-media-engine-mist
  - license and MIST usage notes are retained in the vendored directory.
- `psp-media-engine-custom-core`: `0668e9770146d66f914c38647758ed8d32f70838`
  - upstream: https://github.com/mcidclan/psp-media-engine-custom-core
  - upstream license is retained in the vendored directory.

This is not a complete replacement for the upstream submodules. It is the
minimal source subset currently needed to build the WiliMini decoder and
bridge targets. The RVideo build milestone currently uses the SC-only decoder
and does not link or load either ME bridge.
