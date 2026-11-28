// Minimal libcurl replacement for the Emscripten build.
//
// Browsers cannot open raw sockets, so every request is POSTed to the local
// bridge (http://127.0.0.1:8787/http), which performs the real HTTPS request
// (adding the logged-in cookie, following redirects, caching assets on disk).
// Only the subset of libcurl that Boblox uses is implemented.  Calls block via
// Asyncify (EM_ASYNC_JS), exactly like curl_easy_perform blocks natively.
#pragma once
#ifndef __EMSCRIPTEN__
#error "client/wasm/curl/curl.h is only for the Emscripten build"
#endif
#include <emscripten.h>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <string>
#include <vector>

typedef int CURLcode;
#define CURLE_OK 0
#define CURLE_COULDNT_CONNECT 7
#define CURLE_OPERATION_TIMEDOUT 28
#define CURLE_WRITE_ERROR 23
#define CURL_GLOBAL_DEFAULT 3L

typedef enum {
    CURLOPT_URL = 10002,
    CURLOPT_WRITEDATA = 10001,
    CURLOPT_WRITEFUNCTION = 20011,
    CURLOPT_HEADERDATA = 10029,
    CURLOPT_HEADERFUNCTION = 20079,
    CURLOPT_HTTPHEADER = 10023,
    CURLOPT_USERAGENT = 10018,
    CURLOPT_POST = 47,
    CURLOPT_POSTFIELDS = 10015,
    CURLOPT_POSTFIELDSIZE = 60,
    CURLOPT_CUSTOMREQUEST = 10036,
    CURLOPT_FOLLOWLOCATION = 52,
    CURLOPT_TIMEOUT = 13,
    CURLOPT_CONNECTTIMEOUT = 78,
    CURLOPT_ACCEPT_ENCODING = 10102,
    CURLOPT_NOSIGNAL = 99,
} CURLoption;

typedef enum {
    CURLINFO_RESPONSE_CODE = 0x200002,
    CURLINFO_REDIRECT_URL = 0x100031,
} CURLINFO;

struct curl_slist {
    char* data;
    struct curl_slist* next;
};

inline struct curl_slist* curl_slist_append(struct curl_slist* list, const char* s) {
    auto* n = (struct curl_slist*)std::malloc(sizeof(struct curl_slist));
    n->data = strdup(s);
    n->next = nullptr;
    if (!list) return n;
    auto* t = list;
    while (t->next) t = t->next;
    t->next = n;
    return list;
}
inline void curl_slist_free_all(struct curl_slist* l) {
    while (l) { auto* n = l->next; std::free(l->data); std::free(l); l = n; }
}

typedef size_t (*curl_write_callback)(char*, size_t, size_t, void*);

struct CurlHandle {
    std::string url, method, ua, postfields, redirect, err;
    bool post = false, follow = false, have_pf = false;
    long timeout = 60, status = 0;
    long pfsize = -1;
    curl_slist* headers = nullptr;
    curl_write_callback wfn = nullptr;
    void* wdata = nullptr;
    curl_write_callback hfn = nullptr;
    void* hdata = nullptr;
};
typedef CurlHandle CURL;

inline CURLcode curl_global_init(long) { return CURLE_OK; }
inline void curl_global_cleanup() {}
inline CURL* curl_easy_init() { return new CurlHandle(); }
inline void curl_easy_cleanup(CURL* c) { delete c; }
inline const char* curl_easy_strerror(CURLcode rc) {
    return rc == CURLE_OK ? "No error" : "bridge HTTP request failed (is bridge.py running?)";
}

inline CURLcode curl_easy_setopt(CURL* c, CURLoption o, ...) {
    va_list ap;
    va_start(ap, o);
    intptr_t v = va_arg(ap, intptr_t);  // long, pointers and fn pointers are all 32-bit on wasm32
    va_end(ap);
    switch (o) {
    case CURLOPT_URL: c->url = (const char*)v; break;
    case CURLOPT_WRITEDATA: c->wdata = (void*)v; break;
    case CURLOPT_WRITEFUNCTION: c->wfn = (curl_write_callback)v; break;
    case CURLOPT_HEADERDATA: c->hdata = (void*)v; break;
    case CURLOPT_HEADERFUNCTION: c->hfn = (curl_write_callback)v; break;
    case CURLOPT_HTTPHEADER: c->headers = (curl_slist*)v; break;
    case CURLOPT_USERAGENT: if (v) c->ua = (const char*)v; break;
    case CURLOPT_POST: c->post = v != 0; break;
    case CURLOPT_POSTFIELDS:
        c->have_pf = true;
        if (v) c->postfields.assign((const char*)v, c->pfsize >= 0 ? (size_t)c->pfsize : strlen((const char*)v));
        break;
    case CURLOPT_POSTFIELDSIZE: c->pfsize = (long)v; if (c->have_pf && v >= 0 && (size_t)v < c->postfields.size()) c->postfields.resize((size_t)v); break;
    case CURLOPT_CUSTOMREQUEST: if (v) c->method = (const char*)v; break;
    case CURLOPT_FOLLOWLOCATION: c->follow = v != 0; break;
    case CURLOPT_TIMEOUT: c->timeout = (long)v; break;
    default: break;
    }
    return CURLE_OK;
}

// Returns HTTP status (>0) or -1 on network failure; stashes result in Module.__rbxHttp.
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

inline std::string rbx_json_escape(const std::string& s) {
    std::string o;
    for (unsigned char ch : s) {
        if (ch == '"' || ch == '\\') { o += '\\'; o += (char)ch; }
        else if (ch < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", ch); o += b; }
        else o += (char)ch;
    }
    return o;
}

inline CURLcode curl_easy_perform(CURL* c) {
    std::string method = !c->method.empty() ? c->method : (c->post || c->have_pf ? "POST" : "GET");
    std::string hj = "{";
    bool first = true;
    auto add = [&](const std::string& k, const std::string& v) {
        if (!first) hj += ",";
        first = false;
        hj += "\"" + rbx_json_escape(k) + "\":\"" + rbx_json_escape(v) + "\"";
    };
    if (!c->ua.empty()) add("User-Agent", c->ua);
    for (auto* h = c->headers; h; h = h->next) {
        std::string line = h->data;
        auto p = line.find(':');
        if (p == std::string::npos) continue;
        std::string v = line.substr(p + 1);
        while (!v.empty() && v[0] == ' ') v.erase(0, 1);
        const std::string k = line.substr(0, p);
        // The browser forbids setting these; the bridge adds cookies itself.
        add(k, v);
    }
    hj += "}";
    const int st = rbx_js_http(method.c_str(), c->url.c_str(), hj.c_str(),
                               (const uint8_t*)c->postfields.data(), (int)c->postfields.size(),
                               c->follow ? 1 : 0, (int)(c->timeout > 0 ? c->timeout * 1000 : 60000));
    if (st < 0) return CURLE_COULDNT_CONNECT;
    c->status = st;
    char* loc = (char*)rbx_js_http_location();
    c->redirect = loc ? loc : "";
    std::free(loc);
    if (c->hfn) {
        char* hdrs = (char*)rbx_js_http_headers();
        // Flat JSON object -> "Key: Value\r\n" lines (curl's header callback format).
        std::string j = hdrs ? hdrs : "{}";
        std::free(hdrs);
        std::string status_line = "HTTP/1.1 " + std::to_string(st) + "\r\n";
        c->hfn((char*)status_line.data(), 1, status_line.size(), c->hdata);
        size_t i = 0;
        while ((i = j.find('"', i)) != std::string::npos) {
            size_t e = j.find('"', i + 1);
            if (e == std::string::npos) break;
            std::string k = j.substr(i + 1, e - i - 1);
            size_t vs = j.find('"', e + 1);
            if (vs == std::string::npos) break;
            size_t ve = vs + 1;
            while (ve < j.size() && !(j[ve] == '"' && j[ve - 1] != '\\')) ++ve;
            std::string v = j.substr(vs + 1, ve - vs - 1);
            std::string line = k + ": " + v + "\r\n";
            c->hfn((char*)line.data(), 1, line.size(), c->hdata);
            i = ve + 1;
        }
        const char* crlf = "\r\n";
        c->hfn((char*)crlf, 1, 2, c->hdata);
    }
    const int n = rbx_js_http_body_len();
    if (n > 0 && c->wfn) {
        std::vector<char> buf((size_t)n);
        rbx_js_http_copy_body((uint8_t*)buf.data());
        const size_t chunk = 16384;
        for (size_t off = 0; off < buf.size(); off += chunk) {
            const size_t len = std::min(chunk, buf.size() - off);
            if (c->wfn(buf.data() + off, 1, len, c->wdata) != len) return CURLE_WRITE_ERROR;
        }
    }
    return CURLE_OK;
}

inline CURLcode curl_easy_getinfo(CURL* c, CURLINFO i, ...) {
    va_list ap;
    va_start(ap, i);
    void* out = va_arg(ap, void*);
    va_end(ap);
    if (i == CURLINFO_RESPONSE_CODE) *(long*)out = c->status;
    else if (i == CURLINFO_REDIRECT_URL) *(const char**)out = c->redirect.empty() ? nullptr : c->redirect.c_str();
    return CURLE_OK;
}
