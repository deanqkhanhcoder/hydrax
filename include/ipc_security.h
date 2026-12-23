#pragma once

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace hydrax::security {

enum class LengthStatus : uint8_t {
    Ok = 0,
    Invalid = 1,
    TooLarge = 2,
};

enum class HeaderStatus : uint8_t {
    Missing = 0,
    Present = 1,
    Duplicate = 2,
};

inline bool ConstantTimeEquals(std::string_view a, std::string_view b) noexcept {
    if (a.empty() || a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    }
    return diff == 0;
}

inline bool IsValidHexToken(std::string_view token) noexcept {
    if (token.size() != 64) return false;
    for (unsigned char c : token) {
        const bool isDigit = (c >= '0' && c <= '9');
        const bool isLower = (c >= 'a' && c <= 'f');
        const bool isUpper = (c >= 'A' && c <= 'F');
        if (!isDigit && !isLower && !isUpper) return false;
    }
    return true;
}

inline std::string TrimHttpWhitespace(std::string_view s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r')) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r')) {
        --end;
    }
    return std::string(s.substr(start, end - start));
}

inline std::string ToLowerAscii(std::string_view s) {
    std::string out(s);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

inline bool IsAllowedHost(std::string_view rawHost, uint16_t port) noexcept {
    const std::string host = ToLowerAscii(TrimHttpWhitespace(rawHost));
    if (host.empty()) return false;
    const std::string portStr = std::to_string(port);
    return host == "127.0.0.1" ||
           host == "localhost" ||
           host == ("127.0.0.1:" + portStr) ||
           host == ("localhost:" + portStr);
}

inline bool IsAllowedOrigin(std::string_view rawOrigin, uint16_t port) noexcept {
    const std::string origin = ToLowerAscii(TrimHttpWhitespace(rawOrigin));
    if (origin.empty()) return true;
    const std::string portStr = std::to_string(port);
    return origin == ("http://127.0.0.1:" + portStr) ||
           origin == ("http://localhost:" + portStr);
}

inline bool IsAllowedFetchSite(std::string_view rawFetchSite) noexcept {
    const std::string site = ToLowerAscii(TrimHttpWhitespace(rawFetchSite));
    if (site.empty()) return true;
    return site == "same-origin" || site == "none";
}

inline LengthStatus ParseContentLength(std::string_view rawValue,
                                       size_t& outLength,
                                       size_t maxBytes = 262144) noexcept {
    outLength = 0;
    const std::string trimmed = TrimHttpWhitespace(rawValue);
    if (trimmed.empty()) return LengthStatus::Invalid;
    for (unsigned char c : trimmed) {
        if (c < '0' || c > '9') return LengthStatus::Invalid;
    }
    size_t value = 0;
    const auto res = std::from_chars(trimmed.data(), trimmed.data() + trimmed.size(), value);
    if (res.ptr != trimmed.data() + trimmed.size()) return LengthStatus::Invalid;
    if (res.ec == std::errc::result_out_of_range || value > maxBytes) return LengthStatus::TooLarge;
    if (res.ec != std::errc{}) return LengthStatus::Invalid;
    outLength = value;
    return LengthStatus::Ok;
}

inline HeaderStatus InspectHeader(std::string_view headerBlock,
                                  std::string_view lowerName,
                                  std::string& outValue) {
    outValue.clear();
    const std::string target = ToLowerAscii(lowerName);
    size_t pos = headerBlock.find("\r\n");
    if (pos == std::string_view::npos) return HeaderStatus::Missing;
    pos += 2;
    HeaderStatus status = HeaderStatus::Missing;
    while (pos < headerBlock.size()) {
        size_t next = headerBlock.find("\r\n", pos);
        const std::string_view line = (next == std::string_view::npos)
            ? headerBlock.substr(pos)
            : headerBlock.substr(pos, next - pos);
        const size_t colon = line.find(':');
        if (colon != std::string_view::npos) {
            const std::string name = ToLowerAscii(TrimHttpWhitespace(line.substr(0, colon)));
            if (name == target) {
                if (status == HeaderStatus::Present) {
                    outValue.clear();
                    return HeaderStatus::Duplicate;
                }
                outValue = TrimHttpWhitespace(line.substr(colon + 1));
                status = HeaderStatus::Present;
            }
        }
        if (next == std::string_view::npos) break;
        pos = next + 2;
    }
    return status;
}

inline std::string ExtractHeaderValue(std::string_view headerBlock, std::string_view lowerName) {
    std::string value;
    if (InspectHeader(headerBlock, lowerName, value) == HeaderStatus::Present) {
        return value;
    }
    return {};
}

inline int HexDigitValue(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

inline std::string UrlDecode(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) {
            const int hi = HexDigitValue(s[i + 1]);
            const int lo = HexDigitValue(s[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
        }
        out.push_back(s[i]);
    }
    return out;
}

inline std::string ExtractQueryParam(std::string_view rawPath, std::string_view key) {
    const size_t q = rawPath.find('?');
    if (q == std::string_view::npos) return {};
    std::string_view query = rawPath.substr(q + 1);
    while (!query.empty()) {
        const size_t amp = query.find('&');
        const std::string_view part = (amp == std::string_view::npos)
            ? query
            : query.substr(0, amp);
        const size_t eq = part.find('=');
        if (eq != std::string_view::npos && part.substr(0, eq) == key) {
            return UrlDecode(part.substr(eq + 1));
        }
        if (amp == std::string_view::npos) break;
        query.remove_prefix(amp + 1);
    }
    return {};
}

inline std::string JsonEscape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    static constexpr char kHex[] = "0123456789abcdef";
                    out += "\\u00";
                    out.push_back(kHex[(c >> 4) & 0xF]);
                    out.push_back(kHex[c & 0xF]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

namespace detail {

inline void JsonSkipWs(std::string_view s, size_t& pos) noexcept {
    while (pos < s.size()) {
        const char c = s[pos];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') ++pos;
        else break;
    }
}

inline void AppendUtf8(std::string& out, uint32_t code) {
    if (code < 0x80) {
        out.push_back(static_cast<char>(code));
    } else if (code < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (code >> 6)));
        out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    } else if (code < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (code >> 12)));
        out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    } else if (code <= 0x10FFFF) {
        out.push_back(static_cast<char>(0xF0 | (code >> 18)));
        out.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    }
}

inline bool JsonParseHex4(std::string_view s, size_t& pos, uint32_t& out) noexcept {
    if (pos + 4 > s.size()) return false;
    uint32_t val = 0;
    for (int i = 0; i < 4; ++i) {
        const int d = HexDigitValue(s[pos++]);
        if (d < 0) return false;
        val = (val << 4) | static_cast<uint32_t>(d);
    }
    out = val;
    return true;
}

inline bool JsonParseString(std::string_view s, size_t& pos, std::string& out) {
    out.clear();
    if (pos >= s.size() || s[pos] != '"') return false;
    ++pos;
    while (pos < s.size()) {
        const unsigned char ch = static_cast<unsigned char>(s[pos++]);
        if (ch == '"') return true;
        if (ch < 0x20) return false;
        if (ch != '\\') {
            out.push_back(static_cast<char>(ch));
            continue;
        }
        if (pos >= s.size()) return false;
        const char esc = s[pos++];
        switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                uint32_t code = 0;
                if (!JsonParseHex4(s, pos, code)) return false;
                // Handle UTF-16 surrogate pairs for emoji / supplementary chars.
                if (code >= 0xD800 && code <= 0xDBFF) {
                    if (pos + 2 <= s.size() && s[pos] == '\\' && s[pos + 1] == 'u') {
                        pos += 2;
                        uint32_t low = 0;
                        if (!JsonParseHex4(s, pos, low) || low < 0xDC00 || low > 0xDFFF) return false;
                        code = 0x10000 + (((code - 0xD800) << 10) | (low - 0xDC00));
                    } else {
                        return false;
                    }
                } else if (code >= 0xDC00 && code <= 0xDFFF) {
                    return false;
                }
                AppendUtf8(out, code);
                break;
            }
            default: return false;
        }
    }
    return false;
}

inline bool JsonSkipNumber(std::string_view s, size_t& pos) noexcept {
    if (pos < s.size() && s[pos] == '-') ++pos;
    if (pos >= s.size()) return false;
    if (s[pos] == '0') ++pos;
    else if (s[pos] >= '1' && s[pos] <= '9') {
        while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') ++pos;
    } else return false;
    if (pos < s.size() && s[pos] == '.') {
        ++pos;
        if (pos >= s.size() || s[pos] < '0' || s[pos] > '9') return false;
        while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') ++pos;
    }
    if (pos < s.size() && (s[pos] == 'e' || s[pos] == 'E')) {
        ++pos;
        if (pos < s.size() && (s[pos] == '+' || s[pos] == '-')) ++pos;
        if (pos >= s.size() || s[pos] < '0' || s[pos] > '9') return false;
        while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') ++pos;
    }
    return true;
}

inline bool JsonSkipValue(std::string_view s, size_t& pos, int depth) {
    if (depth > 16) return false;
    JsonSkipWs(s, pos);
    if (pos >= s.size()) return false;
    const char c = s[pos];
    if (c == '"') {
        std::string ignored;
        return JsonParseString(s, pos, ignored);
    }
    if (c == '{') {
        ++pos;
        JsonSkipWs(s, pos);
        if (pos < s.size() && s[pos] == '}') { ++pos; return true; }
        std::string key;
        while (true) {
            JsonSkipWs(s, pos);
            if (!JsonParseString(s, pos, key)) return false;
            JsonSkipWs(s, pos);
            if (pos >= s.size() || s[pos] != ':') return false;
            ++pos;
            if (!JsonSkipValue(s, pos, depth + 1)) return false;
            JsonSkipWs(s, pos);
            if (pos >= s.size()) return false;
            if (s[pos] == ',') { ++pos; continue; }
            if (s[pos] == '}') { ++pos; return true; }
            return false;
        }
    }
    if (c == '[') {
        ++pos;
        JsonSkipWs(s, pos);
        if (pos < s.size() && s[pos] == ']') { ++pos; return true; }
        while (true) {
            if (!JsonSkipValue(s, pos, depth + 1)) return false;
            JsonSkipWs(s, pos);
            if (pos >= s.size()) return false;
            if (s[pos] == ',') { ++pos; continue; }
            if (s[pos] == ']') { ++pos; return true; }
            return false;
        }
    }
    if (s.compare(pos, 4, "true") == 0) { pos += 4; return true; }
    if (s.compare(pos, 5, "false") == 0) { pos += 5; return true; }
    if (s.compare(pos, 4, "null") == 0) { pos += 4; return true; }
    if (c == '-' || (c >= '0' && c <= '9')) return JsonSkipNumber(s, pos);
    return false;
}

} // namespace detail

inline bool ParseStrictJsonInt(std::string_view raw, int& outValue) noexcept {
    if (raw.empty()) return false;
    size_t i = (raw[0] == '-') ? 1 : 0;
    if (i >= raw.size()) return false;
    for (; i < raw.size(); ++i) {
        if (raw[i] < '0' || raw[i] > '9') return false;
    }
    int parsed = 0;
    const auto res = std::from_chars(raw.data(), raw.data() + raw.size(), parsed);
    if (res.ec != std::errc{} || res.ptr != raw.data() + raw.size()) return false;
    outValue = parsed;
    return true;
}

inline bool ParseStrictJsonBool(std::string_view raw, bool& outValue) noexcept {
    if (raw == "true") { outValue = true; return true; }
    if (raw == "false") { outValue = false; return true; }
    return false;
}

inline bool ParseStrictJsonString(std::string_view raw, std::string& outValue) {
    size_t pos = 0;
    detail::JsonSkipWs(raw, pos);
    if (!detail::JsonParseString(raw, pos, outValue)) return false;
    detail::JsonSkipWs(raw, pos);
    return pos == raw.size();
}

template <typename Callback>
inline bool ForEachJsonObjectField(std::string_view body, Callback&& onField) {
    size_t pos = 0;
    detail::JsonSkipWs(body, pos);
    if (pos >= body.size() || body[pos] != '{') return false;
    ++pos;
    detail::JsonSkipWs(body, pos);
    if (pos < body.size() && body[pos] == '}') {
        ++pos;
        detail::JsonSkipWs(body, pos);
        return pos == body.size();
    }
    std::string key;
    while (true) {
        detail::JsonSkipWs(body, pos);
        if (!detail::JsonParseString(body, pos, key)) return false;
        detail::JsonSkipWs(body, pos);
        if (pos >= body.size() || body[pos] != ':') return false;
        ++pos;
        detail::JsonSkipWs(body, pos);
        const size_t valStart = pos;
        if (!detail::JsonSkipValue(body, pos, 1)) return false;
        const size_t valEnd = pos;
        if (!onField(std::string_view(key), body.substr(valStart, valEnd - valStart))) {
            return false;
        }
        detail::JsonSkipWs(body, pos);
        if (pos >= body.size()) return false;
        if (body[pos] == ',') { ++pos; continue; }
        if (body[pos] == '}') { ++pos; break; }
        return false;
    }
    detail::JsonSkipWs(body, pos);
    return pos == body.size();
}

template <typename Callback>
inline bool ForEachJsonArrayElement(std::string_view arr, Callback&& onElem) {
    size_t pos = 0;
    detail::JsonSkipWs(arr, pos);
    if (pos >= arr.size() || arr[pos] != '[') return false;
    ++pos;
    detail::JsonSkipWs(arr, pos);
    if (pos < arr.size() && arr[pos] == ']') {
        ++pos;
        detail::JsonSkipWs(arr, pos);
        return pos == arr.size();
    }
    while (true) {
        detail::JsonSkipWs(arr, pos);
        const size_t elemStart = pos;
        if (!detail::JsonSkipValue(arr, pos, 1)) return false;
        const size_t elemEnd = pos;
        if (!onElem(arr.substr(elemStart, elemEnd - elemStart))) return false;
        detail::JsonSkipWs(arr, pos);
        if (pos >= arr.size()) return false;
        if (arr[pos] == ',') { ++pos; continue; }
        if (arr[pos] == ']') { ++pos; break; }
        return false;
    }
    detail::JsonSkipWs(arr, pos);
    return pos == arr.size();
}

} // namespace hydrax::security
