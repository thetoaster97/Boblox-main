#pragma once
#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#include <emscripten/websocket.h>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <queue>
#include <vector>

inline EMSCRIPTEN_WEBSOCKET_T g_relay_ws = 0;
inline std::queue<std::vector<uint8_t>> g_rx_queue;
inline constexpr int web_net_fd = 1;

inline EM_BOOL on_ws_message(int eventType, const EmscriptenWebSocketMessageEvent *e, void *userData) {
    if (!e->isText && e->numBytes > 0) {
        g_rx_queue.emplace(e->data, e->data + e->numBytes);
    }
    return EM_TRUE;
}

inline void web_net_init(const char* ws_url) {
    EmscriptenWebSocketCreateAttributes attr;
    emscripten_websocket_init_create_attributes(&attr);
    attr.url = ws_url;
    attr.protocols = "binary";
    g_relay_ws = emscripten_websocket_new(&attr);
    emscripten_websocket_set_onmessage_callback(g_relay_ws, nullptr, on_ws_message);
}

inline int web_net_sendto(const void* buf, size_t len) {
    if (!g_relay_ws) return -1;
    emscripten_websocket_send_binary(g_relay_ws, (void*)buf, (uint32_t)len);
    return (int)len;
}

inline int web_net_recvfrom(void* buf, size_t max_len) {
    if (g_rx_queue.empty()) return -1;
    auto& pkt = g_rx_queue.front();
    size_t copy_len = pkt.size() < max_len ? pkt.size() : max_len;
    memcpy(buf, pkt.data(), copy_len);
    g_rx_queue.pop();
    return (int)copy_len;
}
#endif
