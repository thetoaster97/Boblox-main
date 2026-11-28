# Browser (wasm) build

Requires the Emscripten SDK (`emsdk activate latest`, then `emsdk_env`), the
`third_party/` submodules, and whatever OpenSSL/nlohmann-json setup you used
for the previous wasm build.

    emcmake cmake -S . -B build-wasm -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
    cmake --build build-wasm -j --target roblox

Copy `roblox.js` and `roblox.wasm` from `build-wasm/client/` into
`boblox-local/dist/` (keep `index.html`, which already has the shims).

What changed in this source tree:

* `client/wasm/curl/curl/curl.h` replaces libcurl in the wasm build. Every HTTP
  request (meshes, textures, GUI images, audio, HttpService) goes to
  `http://127.0.0.1:8787/http` on the bridge, which does the real HTTPS call with
  your cookie, follows redirects and caches responses in `boblox-local/cache/`.
  The root `CMakeLists.txt` aliases `CURL::libcurl` to it when `EMSCRIPTEN`.
* `view_sdl.cpp`: yields to the browser once per frame (requestAnimationFrame),
  MSAA off in wasm, Esc no longer quits the viewer.
* Link flags: 8 MB stack, 4 MB Asyncify stack, 256 MB initial memory (this
  replaces the binary patches applied to the prebuilt wasm).

Run the bridge with `BRIDGE_DEBUG=1` to log each proxied request; the page HUD
shows packet rates, event-loop stalls and bridge queue/error counters.
