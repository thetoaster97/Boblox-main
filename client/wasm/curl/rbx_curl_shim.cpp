#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <cstdint>

EM_ASYNC_JS(int, rbx_js_http, (const char* method, const char* url, const char* hdrJson,
                               const uint8_t* body, int bodyLen, int follow, int timeoutMs), {
    const bridge = (Module.RBX_BRIDGE_HTTP || "http://127.0.0.1:8787") + "/http";
    const ctl = new AbortController();
    const tm = setTimeout(() => ctl.abort(), timeoutMs);
    try {
        const init = {
            method: "POST",
            signal: ctl.signal,
            headers: {
                "X-Rbx-Method": UTF8ToString(method),
                "X-Rbx-Url": UTF8ToString(url),
                "X-Rbx-Headers": UTF8ToString(hdrJson),
                "X-Rbx-Follow": follow ? "1" : "0",
                "Content-Type": "application/octet-stream"
            }
        };
        if (bodyLen > 0) init.body = HEAPU8.slice(body, body + bodyLen);
        const r = await fetch(bridge, init);
        const buf = new Uint8Array(await r.arrayBuffer());
        Module.__rbxHttp = {
            status: parseInt(r.headers.get("X-Rbx-Status") || "0", 10),
            location: r.headers.get("X-Rbx-Location") || "",
            headers: r.headers.get("X-Rbx-Resp-Headers") || "{}",
            body: buf
        };
        return Module.__rbxHttp.status;
    } catch (e) {
        Module.__rbxHttp = { status: -1, location: "", headers: "{}", body: new Uint8Array(0) };
        return -1;
    } finally {
        clearTimeout(tm);
    }
});
EM_JS(int, rbx_js_http_body_len, (), { return Module.__rbxHttp.body.length; });
EM_JS(void, rbx_js_http_copy_body, (uint8_t* dst), { HEAPU8.set(Module.__rbxHttp.body, dst); });
EM_JS(const char*, rbx_js_http_location, (), {
    return stringToNewUTF8(Module.__rbxHttp.location);
});
EM_JS(const char*, rbx_js_http_headers, (), {
    return stringToNewUTF8(Module.__rbxHttp.headers);
});

#endif
