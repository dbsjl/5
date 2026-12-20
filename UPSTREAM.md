# PSP engine dependency

The pinned `vendor/komi-tube` submodule is the native PSP client/media foundation. It contains the PSP networking/TLS transport, native user interface, MP4 demux and Media Engine playback implementation. RVideo must preserve its upstream license and notices; do not copy source without attribution.

Pinned upstream: `kouminiku-9900/komi-tube` at commit `47bf5677a5254dfc37d8716233e7b1861c51698d` (MIT for komi-tube; see upstream `LICENSE` and `vendor/tilefinch/THIRD_PARTY_NOTICES.md`).

Clone with submodules:

```sh
git clone --recurse-submodules https://github.com/dbsjl/5.git
```

The submodule is an upstream baseline, not a finished VK client. The VK provider in `native/vk/` is being developed separately and still needs JSON parsing, UI/token setup, provider integration, and PSP validation.
