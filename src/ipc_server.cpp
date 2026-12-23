#include "ipc_server.h"
#include "ipc_security.h"
#include "config_store.h"
#include "macro_engine.h"
#include "embedded_ui.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <bcrypt.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace hydrax::ipc {
namespace {

constexpr size_t kMaxClients = 16;
constexpr size_t kMaxSseClients = 8;
constexpr size_t kMaxBodyBytes = 262144;
constexpr size_t kMaxHeaderBytes = 16384;

std::atomic<bool> s_running{false};
std::atomic<SOCKET> s_listenSocket{INVALID_SOCKET};
std::atomic<size_t> s_activeClients{0};
std::thread s_acceptThread;
std::thread s_pingThread;

uint16_t s_port = kDefaultPort;
std::string s_sessionToken;
std::mutex s_apiMutex;

std::mutex s_sseMutex;
std::vector<SOCKET> s_sseClients;

bool InitSessionToken() {
    unsigned char raw[32]{};
    if (BCryptGenRandom(nullptr, raw, sizeof(raw), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        return false;
    }
    static constexpr char kHex[] = "0123456789abcdef";
    s_sessionToken.clear();
    s_sessionToken.reserve(64);
    for (unsigned char b : raw) {
        s_sessionToken.push_back(kHex[(b >> 4) & 0xF]);
        s_sessionToken.push_back(kHex[b & 0xF]);
    }
    SecureZeroMemory(raw, sizeof(raw));
    return true;
}

bool SendAll(SOCKET s, const char* data, size_t len) noexcept {
    size_t sent = 0;
    while (sent < len) {
        const int chunk = static_cast<int>(std::min<size_t>(len - sent, 65536));
        const int n = send(s, data + sent, chunk, 0);
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

void SendHttpResponse(SOCKET s, const char* status, const char* contentType,
                      std::string_view body, const char* extraHeaders = "") {
    std::string hdr;
    hdr.reserve(512);
    hdr += "HTTP/1.1 ";
    hdr += status;
    hdr += "\r\nContent-Type: ";
    hdr += contentType;
    hdr += "\r\nContent-Length: " + std::to_string(body.size());
    hdr += "\r\nConnection: close";
    hdr += "\r\nX-Content-Type-Options: nosniff";
    hdr += "\r\nX-Frame-Options: DENY";
    hdr += "\r\nReferrer-Policy: no-referrer";
    hdr += "\r\nCache-Control: no-store";
    if (extraHeaders && extraHeaders[0] != '\0') {
        hdr += extraHeaders;
    }
    hdr += "\r\n\r\n";
    if (SendAll(s, hdr.data(), hdr.size()) && !body.empty()) {
        SendAll(s, body.data(), body.size());
    }
}

void SendJson(SOCKET s, const char* status, std::string_view json) {
    SendHttpResponse(s, status, "application/json; charset=utf-8", json);
}

void SendJsonError(SOCKET s, const char* status, std::string_view msg) {
    SendJson(s, status, "{\"error\":\"" + security::JsonEscape(msg) + "\"}");
}

void BroadcastSseRaw(const char* eventName, std::string_view jsonData) {
    std::string frame;
    frame.reserve(jsonData.size() + 64);
    frame += "event: ";
    frame += eventName;
    frame += "\ndata: ";
    frame += jsonData;
    frame += "\n\n";

    std::lock_guard<std::mutex> lock(s_sseMutex);
    for (auto it = s_sseClients.begin(); it != s_sseClients.end();) {
        if (!SendAll(*it, frame.data(), frame.size())) {
            closesocket(*it);
            it = s_sseClients.erase(it);
        } else {
            ++it;
        }
    }
}

void BroadcastKeepAlive() {
    static constexpr std::string_view kPing = ": keepalive\n\n";
    std::lock_guard<std::mutex> lock(s_sseMutex);
    for (auto it = s_sseClients.begin(); it != s_sseClients.end();) {
        if (!SendAll(*it, kPing.data(), kPing.size())) {
            closesocket(*it);
            it = s_sseClients.erase(it);
        } else {
            ++it;
        }
    }
}

std::string_view StripQuery(std::string_view rawPath) noexcept {
    const size_t q = rawPath.find('?');
    return (q == std::string_view::npos) ? rawPath : rawPath.substr(0, q);
}

bool AuthorizeApi(std::string_view headers, std::string_view rawPath, bool allowQueryToken) {
    std::string token;
    const auto hdrStatus = security::InspectHeader(headers, "x-hydrax-token", token);
    if (hdrStatus == security::HeaderStatus::Duplicate) return false;
    if (hdrStatus == security::HeaderStatus::Present) {
        return security::ConstantTimeEquals(token, s_sessionToken);
    }
    if (allowQueryToken) {
        const std::string qTok = security::ExtractQueryParam(rawPath, "token");
        return security::ConstantTimeEquals(qTok, s_sessionToken);
    }
    return false;
}

void ServeStaticAsset(SOCKET s, std::string_view path) {
    std::string_view target = (path == "/" || path.empty()) ? "/index.html" : path;
    const auto* asset = embedded_ui::FindAsset(target);
    if (!asset && target.find('.') == std::string_view::npos) {
        asset = embedded_ui::FindAsset("/index.html");
    }
    if (!asset) {
        SendHttpResponse(s, "404 Not Found", "text/plain; charset=utf-8", "Not found");
        return;
    }
    const char* extra =
        (std::string_view(asset->mime).rfind("text/html", 0) == 0)
            ? "\r\nContent-Security-Policy: default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; font-src 'self'; connect-src 'self'; base-uri 'none'; frame-ancestors 'none'"
            : "";
    SendHttpResponse(
        s,
        "200 OK",
        asset->mime,
        std::string_view(reinterpret_cast<const char*>(asset->data), asset->size),
        extra);
}

void HandleSseClient(SOCKET s) {
    static constexpr const char* kSseHeaders =
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/event-stream; charset=utf-8\r\n"
        "Cache-Control: no-store\r\n"
        "Connection: keep-alive\r\n"
        "X-Content-Type-Options: nosniff\r\n"
        "\r\n";

    if (!SendAll(s, kSseHeaders, strlen(kSseHeaders))) {
        closesocket(s);
        return;
    }

    // Set short send timeout so stalled browser tabs never freeze broadcasts.
    DWORD sendTimeout = 1500;
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&sendTimeout), sizeof(sendTimeout));

    // Send initial telemetry snapshot immediately.
    const std::string initTel = config_store::TelemetryToJson(engine::GetTelemetry());
    const std::string firstFrame = "event: telemetry\ndata: " + initTel + "\n\n";
    if (!SendAll(s, firstFrame.data(), firstFrame.size())) {
        closesocket(s);
        return;
    }

    std::lock_guard<std::mutex> lock(s_sseMutex);
    if (s_sseClients.size() >= kMaxSseClients) {
        closesocket(s_sseClients.front());
        s_sseClients.erase(s_sseClients.begin());
    }
    s_sseClients.push_back(s);
}

void HandleClient(SOCKET s) {
    struct ClientGuard {
        SOCKET sock;
        bool transferred = false;
        ~ClientGuard() {
            if (!transferred) closesocket(sock);
            s_activeClients.fetch_sub(1, std::memory_order_relaxed);
        }
    } guard{s};

    DWORD timeoutMs = 4000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));

    std::string req;
    req.reserve(4096);
    char buf[4096];
    size_t headerEnd = std::string::npos;

    while (headerEnd == std::string::npos) {
        const int n = recv(s, buf, sizeof(buf), 0);
        if (n <= 0) return;
        req.append(buf, static_cast<size_t>(n));
        if (req.size() > kMaxHeaderBytes) {
            SendJsonError(s, "431 Request Header Fields Too Large", "Headers too large");
            return;
        }
        headerEnd = req.find("\r\n\r\n");
    }

    const std::string_view headers(req.data(), headerEnd);
    const size_t lineEnd = headers.find("\r\n");
    const std::string_view reqLine = (lineEnd == std::string_view::npos) ? headers : headers.substr(0, lineEnd);

    const size_t sp1 = reqLine.find(' ');
    const size_t sp2 = (sp1 == std::string_view::npos) ? std::string_view::npos : reqLine.find(' ', sp1 + 1);
    if (sp1 == std::string_view::npos || sp2 == std::string_view::npos) {
        SendJsonError(s, "400 Bad Request", "Malformed request");
        return;
    }
    const std::string_view method = reqLine.substr(0, sp1);
    const std::string_view rawPath = reqLine.substr(sp1 + 1, sp2 - sp1 - 1);
    const std::string_view path = StripQuery(rawPath);

    std::string host;
    if (security::InspectHeader(headers, "host", host) != security::HeaderStatus::Present ||
        !security::IsAllowedHost(host, s_port)) {
        SendJsonError(s, "403 Forbidden", "Invalid host");
        return;
    }

    std::string origin;
    if (security::InspectHeader(headers, "origin", origin) == security::HeaderStatus::Duplicate ||
        !security::IsAllowedOrigin(origin, s_port)) {
        SendJsonError(s, "403 Forbidden", "Invalid origin");
        return;
    }

    std::string fetchSite;
    if (security::InspectHeader(headers, "sec-fetch-site", fetchSite) == security::HeaderStatus::Duplicate ||
        !security::IsAllowedFetchSite(fetchSite)) {
        SendJsonError(s, "403 Forbidden", "Invalid fetch site");
        return;
    }

    // Parse body if present.
    std::string te;
    if (security::InspectHeader(headers, "transfer-encoding", te) != security::HeaderStatus::Missing) {
        SendJsonError(s, "400 Bad Request", "Chunked transfer not supported");
        return;
    }

    size_t contentLength = 0;
    std::string clRaw;
    const auto clStatus = security::InspectHeader(headers, "content-length", clRaw);
    if (clStatus == security::HeaderStatus::Duplicate) {
        SendJsonError(s, "400 Bad Request", "Duplicate content-length");
        return;
    }
    if (clStatus == security::HeaderStatus::Present) {
        const auto parsed = security::ParseContentLength(clRaw, contentLength, kMaxBodyBytes);
        if (parsed == security::LengthStatus::TooLarge) {
            SendJsonError(s, "413 Payload Too Large", "Body too large");
            return;
        }
        if (parsed == security::LengthStatus::Invalid) {
            SendJsonError(s, "400 Bad Request", "Invalid content-length");
            return;
        }
    }

    const size_t bodyStart = headerEnd + 4;
    while (req.size() - bodyStart < contentLength) {
        const int n = recv(s, buf, sizeof(buf), 0);
        if (n <= 0) return;
        req.append(buf, static_cast<size_t>(n));
    }
    const std::string_view body(req.data() + bodyStart, contentLength);

    // Static assets (GET only).
    if (path.rfind("/api/", 0) != 0) {
        if (method != "GET") {
            SendJsonError(s, "405 Method Not Allowed", "Method not allowed");
            return;
        }
        ServeStaticAsset(s, path);
        return;
    }

    // All /api/* endpoints require session token.
    const bool isSse = (path == "/api/events" && method == "GET");
    if (!AuthorizeApi(headers, rawPath, isSse)) {
        SendJsonError(s, "401 Unauthorized", "Missing or invalid session token");
        return;
    }

    if (isSse) {
        guard.transferred = true;
        HandleSseClient(s);
        return;
    }

    if (path == "/api/config" && method == "GET") {
        std::lock_guard<std::mutex> lock(s_apiMutex);
        SendJson(s, "200 OK", config_store::ConfigToJson(engine::GetConfig()));
        return;
    }

    if (path == "/api/config" && method == "POST") {
        std::lock_guard<std::mutex> lock(s_apiMutex);
        HydraxConfig next = engine::GetConfig();
        std::string err;
        if (!config_store::ParseConfigJson(body, next, err)) {
            SendJsonError(s, "400 Bad Request", err);
            return;
        }
        if (!config_store::Save(next)) {
            SendJsonError(s, "500 Internal Server Error", "Failed to save hydrax.ini");
            return;
        }
        engine::ApplyConfig(next);
        const std::string json = config_store::ConfigToJson(next);
        SendJson(s, "200 OK", json);
        BroadcastSseRaw("config_changed", json);
        return;
    }

    if (path == "/api/state" && method == "POST") {
        bool hasPaused = false;
        bool pausedVal = false;
        std::string action;
        const bool ok = security::ForEachJsonObjectField(body, [&](std::string_view k, std::string_view v) {
            if (k == "paused") {
                if (!security::ParseStrictJsonBool(v, pausedVal)) return false;
                hasPaused = true;
            } else if (k == "action") {
                if (!security::ParseStrictJsonString(v, action)) return false;
            }
            return true;
        });
        if (!ok) {
            SendJsonError(s, "400 Bad Request", "Invalid state payload");
            return;
        }
        if (hasPaused) engine::SetPaused(pausedVal);
        if (action == "emergency_stop") engine::EmergencyStop();
        else if (action == "toggle_lock") engine::TriggerToggleLock();
        else if (action == "toggle_spam") engine::TriggerToggleSpam();
        else if (action == "run_combo") engine::TriggerRunCombo();
        else if (!action.empty()) {
            SendJsonError(s, "400 Bad Request", "Unknown action");
            return;
        }
        SendJson(s, "200 OK", config_store::TelemetryToJson(engine::GetTelemetry()));
        return;
    }

    if (path == "/api/capture/start" && method == "POST") {
        std::string mode = "hotkey";
        security::ForEachJsonObjectField(body, [&](std::string_view k, std::string_view v) {
            if (k == "mode") security::ParseStrictJsonString(v, mode);
            return true;
        });
        engine::StartCapture(mode);
        SendJson(s, "200 OK", "{\"ok\":true}");
        return;
    }

    if (path == "/api/capture/stop" && method == "POST") {
        engine::StopCapture();
        SendJson(s, "200 OK", "{\"ok\":true}");
        return;
    }

    if (path == "/api/record/start" && method == "POST") {
        std::string comboId;
        security::ForEachJsonObjectField(body, [&](std::string_view k, std::string_view v) {
            if (k == "comboId") security::ParseStrictJsonString(v, comboId);
            return true;
        });
        engine::StartRecording(comboId);
        SendJson(s, "200 OK", "{\"ok\":true}");
        return;
    }

    if (path == "/api/record/stop" && method == "POST") {
        bool trimTrailingLmb = true;
        security::ForEachJsonObjectField(body, [&](std::string_view k, std::string_view v) {
            if (k == "trimTrailingLmb") security::ParseStrictJsonBool(v, trimTrailingLmb);
            return true;
        });
        engine::StopRecording(trimTrailingLmb);
        SendJson(s, "200 OK", "{\"ok\":true}");
        return;
    }

    SendJsonError(s, "404 Not Found", "Endpoint not found");
}

void AcceptLoop() {
    while (s_running.load(std::memory_order_acquire)) {
        SOCKET listener = s_listenSocket.load(std::memory_order_acquire);
        if (listener == INVALID_SOCKET) break;
        sockaddr_in addr{};
        int len = sizeof(addr);
        SOCKET client = accept(listener, reinterpret_cast<sockaddr*>(&addr), &len);
        if (client == INVALID_SOCKET) {
            if (!s_running.load(std::memory_order_acquire)) break;
            continue;
        }
        if (s_activeClients.load(std::memory_order_relaxed) >= kMaxClients) {
            closesocket(client);
            continue;
        }
        s_activeClients.fetch_add(1, std::memory_order_relaxed);
        std::thread(HandleClient, client).detach();
    }
}

void KeepAliveLoop() {
    int ticks = 0;
    while (s_running.load(std::memory_order_acquire)) {
        Sleep(250);
        if (++ticks >= 40) { // ~10s keepalive
            ticks = 0;
            BroadcastKeepAlive();
        }
    }
}

} // namespace

bool Start(uint16_t port) {
    if (s_running.load(std::memory_order_acquire)) return true;
    s_port = port;

    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;
    if (!InitSessionToken()) {
        WSACleanup();
        return false;
    }

    SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == INVALID_SOCKET) {
        WSACleanup();
        return false;
    }

    BOOL exclusive = TRUE;
    setsockopt(listener, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
               reinterpret_cast<const char*>(&exclusive), sizeof(exclusive));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR ||
        listen(listener, SOMAXCONN) == SOCKET_ERROR) {
        closesocket(listener);
        WSACleanup();
        return false;
    }

    s_listenSocket.store(listener, std::memory_order_release);
    s_running.store(true, std::memory_order_release);
    s_acceptThread = std::thread(AcceptLoop);
    s_pingThread = std::thread(KeepAliveLoop);
    return true;
}

void Stop() {
    if (!s_running.exchange(false, std::memory_order_acq_rel)) return;

    SOCKET listener = s_listenSocket.exchange(INVALID_SOCKET, std::memory_order_acq_rel);
    if (listener != INVALID_SOCKET) closesocket(listener);

    {
        std::lock_guard<std::mutex> lock(s_sseMutex);
        for (SOCKET s : s_sseClients) closesocket(s);
        s_sseClients.clear();
    }

    if (s_acceptThread.joinable()) s_acceptThread.join();
    if (s_pingThread.joinable()) s_pingThread.join();

    // Brief grace window for detached client threads to finish cleanup.
    for (int i = 0; i < 20 && s_activeClients.load(std::memory_order_relaxed) > 0; ++i) {
        Sleep(25);
    }

    if (!s_sessionToken.empty()) {
        SecureZeroMemory(s_sessionToken.data(), s_sessionToken.size());
        s_sessionToken.clear();
    }
    WSACleanup();
}

std::wstring GetDashboardUrl() {
    if (s_running.load(std::memory_order_acquire) && !s_sessionToken.empty()) {
        std::wstring wt(s_sessionToken.begin(), s_sessionToken.end());
        return L"http://127.0.0.1:" + std::to_wstring(s_port) + L"/#token=" + wt;
    }
    return L"http://127.0.0.1:" + std::to_wstring(s_port);
}

void BroadcastTelemetry(const LiveTelemetry& t) {
    if (!s_running.load(std::memory_order_acquire)) return;
    BroadcastSseRaw("telemetry", config_store::TelemetryToJson(t));
}

void BroadcastConfigChanged(const HydraxConfig& cfg) {
    if (!s_running.load(std::memory_order_acquire)) return;
    BroadcastSseRaw("config_changed", config_store::ConfigToJson(cfg));
}

void BroadcastCaptureResult(const std::string& keyName, bool cancelled) {
    if (!s_running.load(std::memory_order_acquire)) return;
    std::string payload = cancelled
        ? "{\"cancelled\":true}"
        : ("{\"cancelled\":false,\"key\":\"" + security::JsonEscape(keyName) + "\"}");
    BroadcastSseRaw("capture_result", payload);
}

void BroadcastRecordDone(const std::string& comboId, const std::vector<ComboStep>& steps) {
    if (!s_running.load(std::memory_order_acquire)) return;
    std::string payload = "{\"comboId\":\"" + security::JsonEscape(comboId) +
                          "\",\"stepCount\":" + std::to_string(steps.size()) + "}";
    BroadcastSseRaw("record_done", payload);
}

} // namespace hydrax::ipc
