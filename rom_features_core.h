#ifndef FASTECU_ROM_FEATURES_CORE_H
#define FASTECU_ROM_FEATURES_CORE_H

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <limits>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace rom_features {

// ============================================================================
// Minimal self-contained SHA-256 (FIPS 180-4) so the core engine has zero
// external dependencies and builds identically under Qt 5, Qt 6 and offline tests.
// ============================================================================
namespace detail {

inline std::uint32_t rotr32(std::uint32_t x, unsigned n) {
    return (x >> n) | (x << (32u - n));
}

inline std::string sha256Hex(const std::uint8_t *data, std::size_t len) {
    static constexpr std::uint32_t k[64] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
        0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
        0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
        0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
        0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
        0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
    };
    std::uint32_t h[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u,
    };

    auto processBlock = [&](const std::uint8_t *blk) {
        std::uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = (std::uint32_t(blk[i * 4]) << 24) |
                   (std::uint32_t(blk[i * 4 + 1]) << 16) |
                   (std::uint32_t(blk[i * 4 + 2]) << 8) |
                   std::uint32_t(blk[i * 4 + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            std::uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
            std::uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
        std::uint32_t e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            std::uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
            std::uint32_t ch = (e & f) ^ ((~e) & g);
            std::uint32_t temp1 = hh + S1 + ch + k[i] + w[i];
            std::uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
            std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            std::uint32_t temp2 = S0 + maj;
            hh = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
        h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    };

    std::size_t off = 0;
    while (off + 64 <= len) {
        processBlock(data + off);
        off += 64;
    }
    std::uint8_t tail[128];
    std::memset(tail, 0, sizeof(tail));
    std::size_t rem = len - off;
    if (rem > 0) std::memcpy(tail, data + off, rem);
    tail[rem] = 0x80u;
    std::size_t totalTail = (rem < 56) ? 64 : 128;
    std::uint64_t bitLen = std::uint64_t(len) * 8u;
    for (int i = 0; i < 8; ++i) {
        tail[totalTail - 1 - i] = static_cast<std::uint8_t>((bitLen >> (i * 8)) & 0xFFu);
    }
    processBlock(tail);
    if (totalTail == 128) processBlock(tail + 64);

    static const char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (int i = 0; i < 8; ++i) {
        for (int shift = 28; shift >= 0; shift -= 4) {
            out.push_back(hex[(h[i] >> shift) & 0xFu]);
        }
    }
    return out;
}

inline std::string toLowerAscii(std::string s) {
    for (char &c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

// ============================================================================
// Minimal JSON parser (supports the subset used by rom_features/*.json).
// ============================================================================
struct JsonValue {
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolVal = false;
    double numVal = 0.0;
    std::string strVal;
    std::vector<JsonValue> arrVal;
    std::map<std::string, JsonValue> objVal;

    bool has(const std::string &key) const {
        return type == Type::Object && objVal.find(key) != objVal.end();
    }
    const JsonValue &at(const std::string &key) const {
        if (type != Type::Object) throw std::runtime_error("JSON: expected object");
        auto it = objVal.find(key);
        if (it == objVal.end()) throw std::runtime_error("JSON: missing key '" + key + "'");
        return it->second;
    }
    const JsonValue &at(std::size_t idx) const {
        if (type != Type::Array || idx >= arrVal.size()) throw std::runtime_error("JSON: array index out of range");
        return arrVal[idx];
    }
    int asInt() const {
        if (type != Type::Number) throw std::runtime_error("JSON: expected number");
        return static_cast<int>(std::llround(numVal));
    }
    bool asBool() const {
        if (type != Type::Bool) throw std::runtime_error("JSON: expected bool");
        return boolVal;
    }
    const std::string &asString() const {
        if (type != Type::String) throw std::runtime_error("JSON: expected string");
        return strVal;
    }
};

class JsonParser {
    const std::string &s_;
    std::size_t p_ = 0;

    void skipWs() {
        while (p_ < s_.size() && (s_[p_] == ' ' || s_[p_] == '\t' || s_[p_] == '\r' || s_[p_] == '\n')) ++p_;
    }
    char peek() {
        skipWs();
        return p_ < s_.size() ? s_[p_] : '\0';
    }
    char get() {
        skipWs();
        if (p_ >= s_.size()) throw std::runtime_error("JSON: unexpected end of input");
        return s_[p_++];
    }
    std::string parseString() {
        if (get() != '"') throw std::runtime_error("JSON: expected '\"'");
        std::string out;
        while (p_ < s_.size()) {
            char c = s_[p_++];
            if (c == '"') return out;
            if (c == '\\') {
                if (p_ >= s_.size()) throw std::runtime_error("JSON: unterminated escape");
                char e = s_[p_++];
                switch (e) {
                    case '"': case '\\': case '/': out.push_back(e); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        if (p_ + 4 > s_.size()) throw std::runtime_error("JSON: short \\u escape");
                        unsigned cp = std::stoul(s_.substr(p_, 4), nullptr, 16);
                        p_ += 4;
                        if (cp < 0x80u) out.push_back(static_cast<char>(cp));
                        else out.push_back('?');
                        break;
                    }
                    default: throw std::runtime_error("JSON: invalid escape");
                }
            } else {
                out.push_back(c);
            }
        }
        throw std::runtime_error("JSON: unterminated string");
    }
    JsonValue parseNumber() {
        skipWs();
        std::size_t start = p_;
        if (p_ < s_.size() && s_[p_] == '-') ++p_;
        while (p_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[p_]))) ++p_;
        if (p_ < s_.size() && s_[p_] == '.') {
            ++p_;
            while (p_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[p_]))) ++p_;
        }
        if (p_ < s_.size() && (s_[p_] == 'e' || s_[p_] == 'E')) {
            ++p_;
            if (p_ < s_.size() && (s_[p_] == '+' || s_[p_] == '-')) ++p_;
            while (p_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[p_]))) ++p_;
        }
        JsonValue v;
        v.type = JsonValue::Type::Number;
        v.numVal = std::stod(s_.substr(start, p_ - start));
        return v;
    }
    JsonValue parseArray() {
        if (get() != '[') throw std::runtime_error("JSON: expected '['");
        JsonValue v;
        v.type = JsonValue::Type::Array;
        if (peek() == ']') { get(); return v; }
        for (;;) {
            v.arrVal.push_back(parseValue());
            char c = get();
            if (c == ']') break;
            if (c != ',') throw std::runtime_error("JSON: expected ',' or ']'");
        }
        return v;
    }
    JsonValue parseObject() {
        if (get() != '{') throw std::runtime_error("JSON: expected '{'");
        JsonValue v;
        v.type = JsonValue::Type::Object;
        if (peek() == '}') { get(); return v; }
        for (;;) {
            std::string key = parseString();
            if (get() != ':') throw std::runtime_error("JSON: expected ':'");
            v.objVal.emplace(std::move(key), parseValue());
            char c = get();
            if (c == '}') break;
            if (c != ',') throw std::runtime_error("JSON: expected ',' or '}'");
        }
        return v;
    }
public:
    explicit JsonParser(const std::string &s) : s_(s) {}
    JsonValue parseValue() {
        char c = peek();
        if (c == '"') {
            JsonValue v;
            v.type = JsonValue::Type::String;
            v.strVal = parseString();
            return v;
        }
        if (c == '[') return parseArray();
        if (c == '{') return parseObject();
        if (c == 't' && s_.compare(p_, 4, "true") == 0) {
            p_ += 4;
            JsonValue v; v.type = JsonValue::Type::Bool; v.boolVal = true; return v;
        }
        if (c == 'f' && s_.compare(p_, 5, "false") == 0) {
            p_ += 5;
            JsonValue v; v.type = JsonValue::Type::Bool; v.boolVal = false; return v;
        }
        if (c == 'n' && s_.compare(p_, 4, "null") == 0) {
            p_ += 4;
            return JsonValue{};
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return parseNumber();
        throw std::runtime_error("JSON: unexpected token");
    }
};

inline JsonValue parseJson(const std::string &text) {
    JsonParser p(text);
    return p.parseValue();
}

inline std::uint32_t parseHexU32(const std::string &s) {
    if (s.empty()) throw std::runtime_error("Empty hex address");
    std::size_t off = (s.size() >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) ? 2 : 0;
    std::size_t end = 0;
    unsigned long v = std::stoul(s.substr(off), &end, 16);
    if (end != s.size() - off) throw std::runtime_error("Invalid hex address: " + s);
    return static_cast<std::uint32_t>(v);
}

inline std::vector<std::uint8_t> parseHexBytes(const std::string &s) {
    std::size_t off = (s.size() >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) ? 2 : 0;
    std::size_t n = s.size() - off;
    if (n % 2 != 0) throw std::runtime_error("Odd-length hex blob");
    std::vector<std::uint8_t> out;
    out.reserve(n / 2);
    auto nib = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (std::size_t i = off; i < s.size(); i += 2) {
        int hi = nib(s[i]), lo = nib(s[i + 1]);
        if (hi < 0 || lo < 0) throw std::runtime_error("Invalid hex byte");
        out.push_back(static_cast<std::uint8_t>((hi << 4) | lo));
    }
    return out;
}

inline std::uint16_t u16be(const std::vector<std::uint8_t> &rom, std::size_t at) {
    return static_cast<std::uint16_t>((std::uint16_t(rom[at]) << 8) | rom[at + 1]);
}

inline std::uint32_t u32be(const std::vector<std::uint8_t> &rom, std::size_t at) {
    return (std::uint32_t(rom[at]) << 24) | (std::uint32_t(rom[at + 1]) << 16) |
           (std::uint32_t(rom[at + 2]) << 8) | std::uint32_t(rom[at + 3]);
}

inline void put16be(std::uint8_t *dst, std::uint16_t v) {
    dst[0] = static_cast<std::uint8_t>((v >> 8) & 0xFFu);
    dst[1] = static_cast<std::uint8_t>(v & 0xFFu);
}

inline void put32be(std::uint8_t *dst, std::uint32_t v) {
    dst[0] = static_cast<std::uint8_t>((v >> 24) & 0xFFu);
    dst[1] = static_cast<std::uint8_t>((v >> 16) & 0xFFu);
    dst[2] = static_cast<std::uint8_t>((v >> 8) & 0xFFu);
    dst[3] = static_cast<std::uint8_t>(v & 0xFFu);
}

inline bool hasBytes(const std::vector<std::uint8_t> &rom, std::uint32_t at, const std::vector<std::uint8_t> &bytes) {
    if (at > rom.size() || bytes.size() > rom.size() - at) return false;
    return std::memcmp(rom.data() + at, bytes.data(), bytes.size()) == 0;
}

inline bool isBlank(const std::vector<std::uint8_t> &rom, std::uint32_t from, std::uint32_t to) {
    if (from > to || to > rom.size()) return false;
    for (std::uint32_t i = from; i < to; ++i) {
        if (rom[i] != 0xFFu) return false;
    }
    return true;
}

inline std::string hexAddr(std::uint32_t addr) {
    std::ostringstream oss;
    oss << "0x" << std::uppercase << std::hex << addr;
    return oss.str();
}

inline bool isAlnumAscii(std::uint8_t c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

inline bool isUpperOrDigit(std::uint8_t c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z');
}

} // namespace detail

// ============================================================================
// Core types
// ============================================================================

constexpr std::size_t kWrx2MbSize = 0x200000u;
constexpr std::size_t kWrx25MbSize = 0x280000u;
constexpr double kRpmPerCount = 0.1953125;
constexpr double kLowestLaunchRpm = 2000.0;
constexpr double kHighestLaunchRpm = 9000.0;
constexpr double kLowestPhoneRpm = 2000.0;
constexpr double kHighestPhoneRpm = 6000.0;
constexpr const char *kProvenOnCarCalId = "LF9G002T";

enum class FeatureState { Off, On, Damaged };

enum class AddedCodeKind { None, LaunchControl, RollingLaunch, MapSwitching };

struct PatchChunk {
    std::uint32_t at = 0;
    std::vector<std::uint8_t> bytes;
};

struct CallPatch {
    std::uint32_t at = 0;
    std::vector<std::uint8_t> factory;
    std::vector<std::uint8_t> ours;
};

struct CodeParts {
    std::vector<PatchChunk> code;
    std::vector<CallPatch> calls;
    std::vector<PatchChunk> settings;
    bool phone = false;
};

struct LaunchSettings {
    double rpm = 4000.0;
    std::optional<double> flatFootRpm = std::nullopt;
    bool operator==(const LaunchSettings &o) const {
        auto close = [](double a, double b) { return std::abs(a - b) < 1e-3; };
        if (!close(rpm, o.rpm)) return false;
        if (flatFootRpm.has_value() != o.flatFootRpm.has_value()) return false;
        return !flatFootRpm.has_value() || close(*flatFootRpm, *o.flatFootRpm);
    }
};

struct LookupHook {
    std::uint32_t at = 0;
    std::vector<std::uint8_t> jump;
    std::uint32_t codeAt = 0;
    std::vector<std::uint8_t> code;
    std::size_t moved = 0;
};

struct SwitchedTable {
    std::uint32_t address = 0;
    std::uint32_t size = 0;
    bool twoAxes = false;
    std::vector<std::uint32_t> descriptors;
};

struct PlacedTable {
    const SwitchedTable *table = nullptr;
    std::vector<std::uint32_t> copies;
    std::uint32_t descriptorsAt = 0;
};

// Describes a setting table injected into FastECU's calibration tree.
struct SettingTableDef {
    std::string name;
    std::string category;
    std::string type;          // "1D" or "2D"
    std::uint32_t address = 0;
    int columns = 1;           // >1 for per-map 2D settings (Static X Axis)
    int rows = 1;
    std::uint32_t interval = 1; // in storage elements (FastECU hex IntervalList)
    std::string storageType;   // "uint8", "int8", "uint16"
    std::string endian = "big";
    std::string units;
    std::string fromByte;      // raw -> display (parenthesized for FastECU parser)
    std::string toByte;        // display -> raw
    std::string format;        // e.g. "0", "0.0", "0.00"
    double minValue = 0.0;
    double maxValue = 0.0;
    double coarseInc = 1.0;
    double fineInc = 1.0;
    std::vector<std::string> staticAxisLabels;
    std::string description;
};

struct BoostScalingHint {
    bool valid = false;
    bool imperialPsi = false;
    bool gauge = false;
    std::string units = {};
    std::string fromByte = {};
    std::string toByte = {};
};

inline bool isWrxRomSize(std::size_t size) {
    return size == kWrx2MbSize || size == kWrx25MbSize;
}

// Boot area (0x000000..0x0060FF) and end-of-flash checksum/reference trailer
// (size-0x20..size-1) must never be modified by any ROM feature.
inline bool touchesProtected(std::size_t romSize, std::uint32_t addr, std::size_t len) {
    if (len == 0) return false;
    if (addr > romSize || len > romSize - addr) return true;
    const std::uint64_t start = addr;
    const std::uint64_t last = start + len - 1u;
    if (start <= 0x0060FFu) return true;
    if (romSize >= 0x20u && last >= romSize - 0x20u) return true;
    return false;
}

inline void applyWritesChecked(std::vector<std::uint8_t> &rom, const std::vector<PatchChunk> &writes) {
    for (const auto &w : writes) {
        if (touchesProtected(rom.size(), w.at, w.bytes.size())) {
            throw std::runtime_error(detail::hexAddr(w.at) + " is in a protected part of the ROM.");
        }
    }
    for (const auto &w : writes) {
        std::memcpy(rom.data() + w.at, w.bytes.data(), w.bytes.size());
    }
}

inline std::vector<std::uint8_t> rpmBytes(double rpm) {
    long long raw = std::llround(rpm / kRpmPerCount);
    if (raw < 0) raw = 0;
    if (raw > 65535) raw = 65535;
    std::vector<std::uint8_t> out(2);
    detail::put16be(out.data(), static_cast<std::uint16_t>(raw));
    return out;
}

inline bool calMatchesSize(const std::string &calId, std::size_t romSize) {
    if (calId.size() != 8) return false;
    const std::string p4 = calId.substr(0, 4);
    if (romSize == kWrx2MbSize) {
        return p4 == "LF73" || p4 == "LF75" || p4 == "LF76" || p4 == "LF77" ||
               p4 == "LF78" || p4 == "LF79" || p4 == "LF9B" || p4 == "LF9C";
    }
    if (romSize == kWrx25MbSize) {
        return p4 == "LF9D" || p4 == "LF9F" || p4 == "LF9G" || p4 == "LF9J" ||
               p4 == "LF9K" || p4 == "LF9L";
    }
    return false;
}

// Mirrors RayTuned.Core.RomLayout.FindHitachi for 2015-2021 WRX 2 MB / 2.5 MB ROMs.
inline std::string detectWrxCalId(const std::vector<std::uint8_t> &rom) {
    if (!isWrxRomSize(rom.size())) return {};
    const std::size_t from = 0x20000u;
    const std::size_t to = (rom.size() == kWrx2MbSize) ? 0x60000u : 0x80000u;
    if (rom.size() < to) return {};
    std::string fallback;
    for (std::size_t i = from; i + 8 <= to; ++i) {
        if (rom[i] != 'L' || rom[i + 1] != 'F') continue;
        if (i > from && detail::isAlnumAscii(rom[i - 1])) continue;
        if (i + 8 < to && detail::isAlnumAscii(rom[i + 8])) continue;
        bool ok = true;
        for (std::size_t k = 2; k < 7; ++k) {
            if (!detail::isUpperOrDigit(rom[i + k])) { ok = false; break; }
        }
        if (!ok || !detail::isAlnumAscii(rom[i + 7])) continue;
        std::string cand(reinterpret_cast<const char *>(rom.data() + i), 8);
        if (calMatchesSize(cand, rom.size())) return cand;
        if (fallback.empty()) fallback = cand;
    }
    // Also check the standard Hitachi SH7254x offset 0x802A if present and valid for size.
    if (rom.size() >= 0x8032u) {
        bool ok = (rom[0x802A] == 'L' && rom[0x802B] == 'F');
        for (std::size_t k = 2; ok && k < 7; ++k) ok = detail::isUpperOrDigit(rom[0x802A + k]);
        if (ok && detail::isAlnumAscii(rom[0x802A + 7])) {
            std::string cand(reinterpret_cast<const char *>(rom.data() + 0x802A), 8);
            if (calMatchesSize(cand, rom.size())) return cand;
        }
    }
    return fallback;
}

inline std::string faultWarning(bool driven) {
    return std::string("If the added code has a fault, the engine may stall or not start. ")
         + "It sleeps while the engine is off, so you should still be able to write another ROM, "
         + "but nobody has tried that. "
         + (driven ? "Have your backup ready." : "Test it on a bench ECU first, and have your backup ready.");
}

// ============================================================================
// DAM Warning Light
// ============================================================================
struct DamLightProfile {
    std::vector<std::string> calIds;
    std::uint32_t programStart = 0;
    std::uint32_t programEnd = 0;
    std::string programSha256;
    std::uint32_t start = 0;
    std::uint32_t end = 0;
    std::vector<PatchChunk> code;
    CallPatch call;

    bool supports(const std::string &calId) const {
        return std::find(calIds.begin(), calIds.end(), calId) != calIds.end();
    }

    std::string triedWarning(const std::string &calId) const {
        const std::string base = (calId == kProvenOnCarCalId)
            ? "It has run on one 2020 WRX for a few days, and the check engine light flashed after a start. Nobody has seen low DAM flash it in a car yet."
            : "It has run on one 2020 WRX. In this ROM it has only run in an emulator, never in a real ECU.";
        return base + " If the added code has a fault, the engine may stall or not start. Have your backup ready.";
    }

    std::string brokenMessage() const {
        return "This ROM has part of the DAM warning light in it, but not as expected. Don't write it to a car. Start again from a ROM without it.";
    }

    std::vector<PatchChunk> onWrites() const {
        std::vector<std::uint8_t> space(end - start, 0xFFu);
        for (const auto &c : code) {
            if (c.at < start || c.at + c.bytes.size() > end) {
                throw std::runtime_error("DAM light code falls outside its flash region.");
            }
            std::memcpy(space.data() + (c.at - start), c.bytes.data(), c.bytes.size());
        }
        return { {start, std::move(space)}, {call.at, call.ours} };
    }

    FeatureState stateOf(const std::vector<std::uint8_t> &rom) const {
        const auto writes = onWrites();
        bool allOn = true;
        for (const auto &w : writes) {
            if (!detail::hasBytes(rom, w.at, w.bytes)) { allOn = false; break; }
        }
        if (allOn) return FeatureState::On;
        if (!detail::hasBytes(rom, call.at, call.factory) &&
            (detail::hasBytes(rom, call.at, call.ours) || !detail::isBlank(rom, start, end))) {
            return FeatureState::Damaged;
        }
        return FeatureState::Off;
    }

    std::optional<std::string> whyNot(const std::vector<std::uint8_t> &romWithoutAddedCode) const {
        switch (stateOf(romWithoutAddedCode)) {
            case FeatureState::On:
                return std::string("It's already in this ROM.");
            case FeatureState::Damaged:
                return brokenMessage();
            case FeatureState::Off:
                break;
        }
        if (!detail::isBlank(romWithoutAddedCode, start, end)) {
            return std::string("Something is already stored in the part of the ROM it needs.");
        }
        if (programEnd > romWithoutAddedCode.size() || programStart >= programEnd) {
            return std::string("ROM size does not match this calibration.");
        }
        const std::string got = detail::sha256Hex(
            romWithoutAddedCode.data() + programStart, programEnd - programStart);
        if (got != detail::toLowerAscii(programSha256)) {
            return std::string("The program in this ROM isn't the factory one, so another tool has changed more than its tables. The DAM warning light is only safe on the factory program.");
        }
        return std::nullopt;
    }

    std::vector<std::uint8_t> with(const std::vector<std::uint8_t> &rom, bool on) const {
        std::vector<std::uint8_t> to = rom;
        if (on) {
            applyWritesChecked(to, onWrites());
        } else if (stateOf(rom) == FeatureState::On) {
            std::vector<PatchChunk> off = {
                {start, std::vector<std::uint8_t>(end - start, 0xFFu)},
                {call.at, call.factory},
            };
            applyWritesChecked(to, off);
        }
        return to;
    }

    // Temporarily restores the single DAM light call site so AddedCode's
    // factory-program SHA-256 verification succeeds when DAM light is installed.
    std::vector<std::uint8_t> factoryProgram(const std::vector<std::uint8_t> &rom) const {
        if (!detail::hasBytes(rom, call.at, call.ours)) return rom;
        std::vector<std::uint8_t> copy = rom;
        std::memcpy(copy.data() + call.at, call.factory.data(), call.factory.size());
        return copy;
    }
};

// ============================================================================
// Setting table metadata builder (shared by Launch Control, Rolling Launch,
// and Map Switching)
// ============================================================================
struct SettingSpec {
    std::string name = {};
    std::uint32_t offset = 0;
    int mapRows = 1; // 1 = scalar 1D, >1 = per-map 2D (stride 16 bytes)
    std::optional<double> maxOverride = std::nullopt;
};

inline SettingTableDef buildSettingTable(const SettingSpec &spec,
                                         std::uint32_t settingsAt,
                                         const std::string &category,
                                         bool hasMultipleMaps,
                                         const BoostScalingHint &boostHint) {
    SettingTableDef t;
    t.name = spec.name;
    t.category = category;
    t.address = settingsAt + spec.offset;
    const bool perMap = spec.mapRows > 1;
    t.type = perMap ? "2D" : "1D";
    t.columns = perMap ? spec.mapRows : 1;
    t.rows = 1;
    if (perMap) {
        for (int i = 1; i <= spec.mapRows; ++i) {
            t.staticAxisLabels.push_back("Map " + std::to_string(i));
        }
    }

    auto setPressure = [&](const std::string &desc) {
        const bool us = boostHint.valid && boostHint.imperialPsi;
        auto kpaToUnit = [&](double kpa) {
            return us ? (kpa * 0.1450377 - (boostHint.gauge ? 101.325 * 0.1450377 : 0.0)) : kpa;
        };
        t.storageType = "uint16";
        t.units = boostHint.valid ? boostHint.units : "kPa abs";
        t.fromByte = boostHint.valid ? boostHint.fromByte : "(x+3404)/256";
        t.toByte = boostHint.valid ? boostHint.toByte : "(x*256)-3404";
        t.format = us ? "0.0" : "0";
        t.minValue = kpaToUnit(100.0);
        t.maxValue = kpaToUnit(200.0);
        t.coarseInc = 1.0;
        t.fineInc = us ? 0.1 : 1.0;
        t.description = desc;
    };
    auto setScalar = [&](const std::string &units, const std::string &fromExpr, const std::string &toExpr,
                         const std::string &storage, const std::string &fmt,
                         double minV, double maxV, double step, const std::string &desc) {
        t.units = units;
        t.fromByte = fromExpr;
        t.toByte = toExpr;
        t.storageType = storage;
        t.format = fmt;
        t.minValue = minV;
        t.maxValue = maxV;
        t.coarseInc = step;
        t.fineInc = step >= 10.0 ? step / 5.0 : step;
        t.description = desc;
    };

    if (spec.name == "Launch RPM") {
        setScalar("rpm", "x*0.1953125", "x/0.1953125", "uint16", "0", kLowestLaunchRpm, kHighestLaunchRpm, 50,
                  "The engine speed launch control holds with the clutch in, the pedal down and the car stopped. Above the rev limit it's off.");
    } else if (spec.name == "Launch Boost Target") {
        setPressure("Launch control pulls timing to build boost until it gets here, then timing goes back to normal. It's a starting point: how much boost it really makes hasn't been tested.");
    } else if (spec.name == "Launch Timing Pull per kPa") {
        setScalar("degrees", "x/32", "x*32", "uint8", "0.00", 0, 2, 0.125,
                  "How much timing comes out for each kPa (0.145 psi) that boost is under the target. Rolling launch uses it too.");
    } else if (spec.name == "Launch Timing Pull Limit") {
        setScalar("degrees", "x/2", "x*2", "uint8", "0.0", 0, 30, 1,
                  "The most timing launch control and rolling launch may take out. 0 turns boost building off and keeps the rpm limit.");
    } else if (spec.name == "Launch Lowest Timing") {
        setScalar("degrees", "x/2", "x*2", "int8", "0.0", -20, 20, 1,
                  "Launch control and rolling launch never pull timing below this. Late timing is hard on the turbo and the catalytic converter.");
    } else if (spec.name == "Launch and Flat-Foot Pedal") {
        setScalar("%", "x/2.56", "x*2.56", "uint8", "0", 20, 99, 5,
                  "The least accelerator pedal for launch control and flat-foot shift.");
    } else if (spec.name == "Launch Top Speed") {
        setScalar("km/h", "x", "x", "uint8", "0", 0, 20, 1,
                  "Launch control works up to this speed.");
    } else if (spec.name == "Flat-Foot Shift RPM") {
        setScalar("rpm", "x*0.1953125", "x/0.1953125", "uint16", "0", kLowestLaunchRpm, 12799, 50,
                  "The engine speed held when the clutch goes in while driving with the pedal down, so you can shift without lifting. Above the rev limit it's off, and 12,800 is how it's switched off.");
    } else if (spec.name == "Flat-Foot Lowest Speed") {
        setScalar("km/h", "x", "x", "uint8", "0", 10, 250, 5,
                  "Flat-foot shift works from this speed up.");
    } else if (spec.name == "Launch Timing Pull Time Limit") {
        setScalar("seconds", "x/100", "x*100", "uint16", "0.0", 1, 15, 1,
                  "The longest launch control and rolling launch may pull timing at a stretch. After that it needs as long again to cool down. The rpm limit keeps working.");
    } else if (spec.name == "Launch Lowest Coolant Temperature") {
        if (boostHint.valid && boostHint.imperialPsi) {
            setScalar("F", "((x/409.6)*1.8)-40", "((x+40)/1.8)*409.6", "uint16", "0", 104, 212, 5,
                      "Launch control pulls no timing while the engine is colder than this, though the rpm limit still works. Rolling launch doesn't work at all below it.");
        } else {
            setScalar("C", "(x/409.6)-40", "(x+40)*409.6", "uint16", "0", 40, 100, 5,
                      "Launch control pulls no timing while the engine is colder than this, though the rpm limit still works. Rolling launch doesn't work at all below it.");
        }
    } else if (spec.name == "Rolling Launch Boost Target") {
        setPressure("Rolling launch pulls timing to build boost until it gets here, then timing goes back to normal. It's a starting point: how much boost it really makes hasn't been tested.");
    } else if (spec.name == "Rolling Launch Time Limit") {
        setScalar("seconds", "x/100", "x*100", "uint16", "0.0", 0, 10, 0.5,
                  "The longest rolling launch holds the engine. After that full power comes back by itself, even with Cancel still held. 0 turns rolling launch off.");
    } else if (spec.name == "Rolling Launch Pedal") {
        setScalar("%", "x/2.56", "x*2.56", "uint8", "0", 20, 99, 5,
                  "The least accelerator pedal for rolling launch. Lifting off below it ends the hold.");
    } else if (spec.name == "Rolling Launch Lowest Speed") {
        setScalar("km/h", "x", "x", "uint8", "0", 20, 250, 5,
                  "Rolling launch works from this speed up.");
    } else if (spec.name == "Rolling Launch Top Speed") {
        setScalar("km/h", "x", "x", "uint8", "0", 20, 250, 5,
                  "Rolling launch works up to this speed.");
    } else if (spec.name == "Rolling Launch Lowest RPM") {
        setScalar("rpm", "x*0.1953125", "x/0.1953125", "uint16", "0", kLowestLaunchRpm, kHighestLaunchRpm, 50,
                  "Rolling launch can start from this engine speed up. It holds the speed the engine was at.");
    } else if (spec.name == "Rolling Launch Highest RPM") {
        setScalar("rpm", "x*0.1953125", "x/0.1953125", "uint16", "0", kLowestLaunchRpm, kHighestLaunchRpm, 50,
                  "Rolling launch can start up to this engine speed. It does nothing at or above the rev limit.");
    } else if (spec.name == "Number of Maps") {
        setScalar("", "x", "x", "uint8", "0", 1, 4, 1,
                  "How many maps the Cancel button goes through.");
    } else if (spec.name == "Start on the Last Map") {
        setScalar("", "x", "x", "uint8", "0", 0, 1, 1,
                  "1 starts the engine on the map used last. 0 always starts on map 1. If the ECU has lost its memory, as when the battery was off, it starts on map 1.");
    } else if (spec.name == "Map Change Hold Time") {
        setScalar("seconds", "x/100", "x*100", "uint16", "0.0", 0.5, 5, 0.5,
                  "How long to hold cruise Cancel for the next map. The car has to be stopped, with the engine running and your foot off the pedal.");
    } else {
        throw std::runtime_error("Unknown ROM feature setting: " + spec.name);
    }

    if (spec.maxOverride.has_value()) t.maxValue = *spec.maxOverride;
    if (hasMultipleMaps && !perMap) t.description += " The same on every map.";

    // Per-map settings sit 16 bytes apart in the settings block.
    // FastECU's interval is in storage elements: step = width * interval.
    if (perMap) {
        const std::uint32_t width = (t.storageType == "uint16" || t.storageType == "int16") ? 2u : 1u;
        t.interval = 16u / width;
    } else {
        t.interval = 1u;
    }
    return t;
}

inline std::uint32_t settingStorageBytes(const std::string &name) {
    if (name == "Launch RPM" || name == "Launch Boost Target" || name == "Flat-Foot Shift RPM" ||
        name == "Launch Timing Pull Time Limit" || name == "Launch Lowest Coolant Temperature" ||
        name == "Rolling Launch Boost Target" || name == "Rolling Launch Time Limit" ||
        name == "Rolling Launch Lowest RPM" || name == "Rolling Launch Highest RPM" ||
        name == "Map Change Hold Time") {
        return 2u;
    }
    return 1u;
}

// ============================================================================
// Launch Control & Rolling Launch (standalone code-patch features)
// ============================================================================
struct LaunchCodeProfile {
    AddedCodeKind kind = AddedCodeKind::LaunchControl;
    std::vector<std::string> calIds;
    std::uint32_t programStart = 0;
    std::uint32_t programEnd = 0;
    std::string programSha256;
    std::uint32_t start = 0;
    std::uint32_t end = 0;
    std::uint32_t settingsAt = 0;
    std::uint32_t revLimitAddr = 0;
    std::uint32_t launchAt = 0; // 0 for launch control, 4 for rolling launch
    CodeParts plain;
    std::optional<CodeParts> withPhone;

    bool supports(const std::string &calId) const {
        return std::find(calIds.begin(), calIds.end(), calId) != calIds.end();
    }
    bool canHavePhone() const { return withPhone.has_value(); }
    std::string name() const {
        return kind == AddedCodeKind::RollingLaunch ? "Rolling launch" : "Launch control";
    }
    std::string folder() const {
        return kind == AddedCodeKind::RollingLaunch ? "Rolling Launch" : "Launch Control";
    }
    std::string brokenMessage() const {
        return kind == AddedCodeKind::RollingLaunch
            ? "This ROM has part of rolling launch in it, but not as expected. Don't write it to a car. Start again from a ROM without it."
            : "This ROM has part of launch control in it, but not as expected. Don't write it to a car. Start again from a ROM without it.";
    }
    bool isDriven(const std::string &calId) const {
        return kind == AddedCodeKind::RollingLaunch && calId == kProvenOnCarCalId;
    }
    std::string triedWarning(const std::string &calId) const {
        if (kind == AddedCodeKind::LaunchControl) {
            return "It has only run in an emulator, never in a real ECU.";
        }
        return isDriven(calId)
            ? "Rolling launch has only run on one 2020 WRX so far."
            : "Rolling launch has run on one 2020 WRX. In this ROM it has only run in an emulator, never in a real ECU.";
    }
    std::string phoneTriedWarning(const std::string &calId) const {
        return std::string(isDriven(calId) ? "With rolling launch" : "In this ROM")
             + ", setting the launch rpm from a phone has only run in an emulator, never in a real ECU.";
    }
    std::string ifItFails(const std::string &calId) const {
        return faultWarning(isDriven(calId));
    }

    const CodeParts &partsIn(const std::vector<std::uint8_t> &rom) const {
        if (withPhone.has_value() && !withPhone->calls.empty()) {
            const auto &last = withPhone->calls.back();
            if (detail::hasBytes(rom, last.at, last.ours)) return *withPhone;
        }
        return plain;
    }

    bool phoneIn(const std::vector<std::uint8_t> &rom) const {
        return partsIn(rom).phone;
    }

    bool present(const std::vector<std::uint8_t> &rom) const {
        auto anyCall = [&](const CodeParts &p) {
            for (const auto &c : p.calls) {
                if (detail::hasBytes(rom, c.at, c.ours)) return true;
            }
            return false;
        };
        return anyCall(plain) || (withPhone.has_value() && anyCall(*withPhone));
    }

    bool otherVersion(const std::vector<std::uint8_t> &rom) const {
        if (detail::isBlank(rom, start, end)) return false;
        for (const auto &c : plain.calls) {
            if (detail::hasBytes(rom, c.at, c.factory)) return false;
        }
        return true;
    }

    std::optional<std::string> whyNot(const std::vector<std::uint8_t> &rom,
                                      const DamLightProfile *damLight) const {
        if (present(rom)) return std::string("It's already in this ROM.");
        if (!detail::isBlank(rom, start, end)) {
            return std::string("Something is already stored in the part of the ROM it needs.");
        }
        if (programEnd > rom.size() || programStart >= programEnd) {
            return std::string("ROM size does not match this calibration.");
        }
        const std::vector<std::uint8_t> base = damLight ? damLight->factoryProgram(rom) : rom;
        const std::string got = detail::sha256Hex(base.data() + programStart, programEnd - programStart);
        const std::string notFactory =
            "The program in this ROM isn't the factory one, so another tool has changed more than its tables. "
            + name() + " is only safe on the factory program.";
        if (got != detail::toLowerAscii(programSha256)) return notFactory;
        const CodeParts &checkCalls = withPhone.has_value() ? *withPhone : plain;
        for (const auto &c : checkCalls.calls) {
            if (c.at < programStart || c.at >= programEnd || !detail::hasBytes(rom, c.at, c.factory)) {
                return notFactory;
            }
        }
        return std::nullopt;
    }

    std::vector<PatchChunk> turnOnWrites(const std::vector<std::uint8_t> &rom,
                                         const CodeParts &parts,
                                         const DamLightProfile *damLight) const {
        if (auto no = whyNot(rom, damLight)) throw std::runtime_error(*no);
        std::vector<PatchChunk> w;
        w.insert(w.end(), parts.code.begin(), parts.code.end());
        w.insert(w.end(), parts.settings.begin(), parts.settings.end());
        for (const auto &c : parts.calls) w.push_back({c.at, c.ours});
        return w;
    }

    std::vector<PatchChunk> turnOnWrites(const std::vector<std::uint8_t> &rom,
                                         bool phone,
                                         const DamLightProfile *damLight) const {
        if (phone && !withPhone.has_value()) {
            throw std::runtime_error("A phone can't set the launch rpm of " + name() + " in this ROM.");
        }
        return turnOnWrites(rom, phone ? *withPhone : plain, damLight);
    }

    std::vector<PatchChunk> turnOffWrites(const std::vector<std::uint8_t> &rom) const {
        const auto &calls = partsIn(rom).calls;
        for (const auto &c : calls) {
            if (!detail::hasBytes(rom, c.at, c.ours)) {
                throw std::runtime_error(name() + " isn't all there in this ROM, so it can't be taken out. Start again from a ROM without it.");
            }
        }
        std::vector<PatchChunk> w;
        for (const auto &c : calls) w.push_back({c.at, c.factory});
        w.push_back({start, std::vector<std::uint8_t>(end - start, 0xFFu)});
        return w;
    }

    std::vector<std::uint8_t> rebuilt(const std::vector<std::uint8_t> &rom,
                                      const CodeParts &parts,
                                      const DamLightProfile *damLight) const {
        std::vector<std::uint8_t> to = rom;
        applyWritesChecked(to, turnOffWrites(rom));
        applyWritesChecked(to, turnOnWrites(to, parts, damLight));
        for (const auto &s : plain.settings) {
            std::memcpy(to.data() + s.at, rom.data() + s.at, s.bytes.size());
        }
        return to;
    }

    std::vector<std::uint8_t> withPhoneOption(const std::vector<std::uint8_t> &rom,
                                              bool on,
                                              const DamLightProfile *damLight) const {
        if (on && !withPhone.has_value()) {
            throw std::runtime_error("A phone can't set the launch rpm of " + name() + " in this ROM.");
        }
        return rebuilt(rom, on ? *withPhone : plain, damLight);
    }

    FeatureState stateOf(const std::vector<std::uint8_t> &rom, const DamLightProfile *damLight) const {
        if (!present(rom)) return FeatureState::Off;
        try {
            return rebuilt(rom, partsIn(rom), damLight) == rom ? FeatureState::On : FeatureState::Damaged;
        } catch (...) {
            return FeatureState::Damaged;
        }
    }

    double revLimit(const std::vector<std::uint8_t> &rom) const {
        if (revLimitAddr + 2 > rom.size()) return 6700.0;
        return detail::u16be(rom, revLimitAddr) * kRpmPerCount;
    }

    double highestRpm(const std::vector<std::uint8_t> &rom) const {
        return std::min(kHighestLaunchRpm, std::floor((revLimit(rom) - 1.0) / 50.0) * 50.0);
    }

    LaunchSettings readLaunch(const std::vector<std::uint8_t> &rom) const {
        const double rpm = detail::u16be(rom, settingsAt + launchAt) * kRpmPerCount;
        const double flat = detail::u16be(rom, settingsAt + launchAt + 2) * kRpmPerCount;
        LaunchSettings s;
        s.rpm = rpm;
        if (flat < revLimit(rom)) s.flatFootRpm = flat;
        return s;
    }

    void checkLaunch(const std::vector<std::uint8_t> &rom, const LaunchSettings &s) const {
        const double hi = highestRpm(rom);
        auto checkOne = [&](const char *what, double v) {
            if (!(v >= kLowestLaunchRpm && v <= hi)) {
                std::ostringstream oss;
                oss << "Pick a " << what << " rpm from " << static_cast<int>(kLowestLaunchRpm)
                    << " to " << static_cast<int>(hi) << ". The rev limit in this tune is "
                    << static_cast<int>(std::llround(revLimit(rom))) << " rpm.";
                throw std::runtime_error(oss.str());
            }
        };
        checkOne("launch", s.rpm);
        if (s.flatFootRpm.has_value()) checkOne("flat-foot", *s.flatFootRpm);
    }

    std::vector<PatchChunk> setLaunchWrites(const std::vector<std::uint8_t> &rom, const LaunchSettings &s) const {
        checkLaunch(rom, s);
        std::vector<std::uint8_t> bytes = rpmBytes(s.rpm);
        if (s.flatFootRpm.has_value()) {
            auto fb = rpmBytes(*s.flatFootRpm);
            bytes.insert(bytes.end(), fb.begin(), fb.end());
        } else {
            bytes.push_back(0xFFu);
            bytes.push_back(0xFFu);
        }
        return { {settingsAt + launchAt, std::move(bytes)} };
    }

    std::vector<SettingSpec> settingSpecs() const {
        if (kind == AddedCodeKind::LaunchControl) {
            return {
                {"Launch RPM", 0},
                {"Flat-Foot Shift RPM", 2},
                {"Launch and Flat-Foot Pedal", 4},
                {"Launch Top Speed", 5},
                {"Flat-Foot Lowest Speed", 6},
            };
        }
        return {
            {"Rolling Launch Boost Target", 22},
            {"Rolling Launch Time Limit", 28},
            {"Rolling Launch Pedal", 36},
            {"Rolling Launch Lowest Speed", 37},
            {"Rolling Launch Top Speed", 38},
            {"Rolling Launch Lowest RPM", 24},
            {"Rolling Launch Highest RPM", 26},
            {"Launch RPM", 4},
            {"Launch Boost Target", 20},
            {"Launch and Flat-Foot Pedal", 32},
            {"Launch Top Speed", 33},
            {"Flat-Foot Shift RPM", 6},
            {"Flat-Foot Lowest Speed", 34},
            {"Launch Timing Pull per kPa", 39},
            {"Launch Timing Pull Limit", 40},
            {"Launch Lowest Timing", 41},
            {"Launch Timing Pull Time Limit", 18},
            {"Launch Lowest Coolant Temperature", 14},
        };
    }

    std::vector<SettingTableDef> settingTables(const BoostScalingHint &boostHint) const {
        std::vector<SettingTableDef> out;
        for (const auto &spec : settingSpecs()) {
            out.push_back(buildSettingTable(spec, settingsAt, folder(), false, boostHint));
        }
        return out;
    }

    std::vector<PatchChunk> carryFrom(const LaunchCodeProfile &from, const std::vector<std::uint8_t> &oldRom) const {
        std::vector<PatchChunk> w;
        const auto mine = settingSpecs();
        const auto theirs = from.settingSpecs();
        for (const auto &s : mine) {
            auto it = std::find_if(theirs.begin(), theirs.end(), [&](const SettingSpec &x) { return x.name == s.name; });
            if (it == theirs.end()) continue;
            const std::uint32_t sz = settingStorageBytes(s.name);
            const std::uint32_t src = from.settingsAt + it->offset;
            if (src + sz <= oldRom.size()) {
                w.push_back({settingsAt + s.offset, std::vector<std::uint8_t>(oldRom.begin() + src, oldRom.begin() + src + sz)});
            }
        }
        return w;
    }
};

// ============================================================================
// Map Switching (2-map 2015-2018 & 4-map 2019-2021, manual + CVT, + Phone RPM)
// ============================================================================
struct MapSwitchingProfile {
    static constexpr std::uint32_t kRollingTimeAt = 0x16u;
    static constexpr std::uint16_t kRollingTimeDefault = 500u; // 5.00 s
    static constexpr std::uint32_t kLastMapAt = 0x1Bu;

    std::vector<std::string> calIds;
    bool automatic = false; // CVT
    int maps = 2;
    std::uint32_t programStart = 0;
    std::uint32_t programEnd = 0;
    std::string programSha256;
    std::uint32_t descriptorsFrom = 0;
    std::uint32_t descriptorsTo = 0;
    std::uint32_t multiplier = 0;
    std::uint32_t indexAt = 0;
    std::uint32_t rowsAt = 0;
    std::uint32_t dataAt = 0;
    std::uint32_t start = 0;
    std::uint32_t end = 0;
    std::uint32_t settingsAt = 0;
    std::vector<LookupHook> lookups;
    std::vector<SwitchedTable> tables;
    CodeParts plain;
    std::optional<CodeParts> withPhone;
    std::optional<CodeParts> withPhoneBefore;

    bool supports(const std::string &calId) const {
        return std::find(calIds.begin(), calIds.end(), calId) != calIds.end();
    }
    bool canRoll() const { return !automatic; }
    bool canHavePhone() const { return withPhone.has_value(); }
    std::string name() const { return "Map switching"; }
    std::string folder() const { return "Map Switching"; }
    std::string noLaunchMessage() const {
        return "Launch control, rolling launch and flat-foot shift need a clutch, so there are none for a car with a CVT.";
    }
    std::string brokenMessage() const {
        return "This ROM has map switching from an older version, or only part of it. Don't write it to a car. Start again from a ROM without it.";
    }
    bool isDriven(const std::string &calId) const {
        return !automatic && calId == kProvenOnCarCalId;
    }
    std::string triedWarning(const std::string &calId) const {
        if (automatic) {
            return "Map switching has run on one 2020 WRX with a manual gearbox. For a CVT it has only run in an emulator, never in a real ECU, and the gearbox's own computer wasn't part of that.";
        }
        return isDriven(calId)
            ? "Map switching has only run on one 2020 WRX so far."
            : "Map switching has run on one 2020 WRX. In this ROM it has only run in an emulator, never in a real ECU.";
    }
    std::string phoneTriedWarning(const std::string &calId) const {
        return isDriven(calId)
            ? "Setting the launch rpm from a phone has worked on one 2020 WRX."
            : "In this ROM, setting the launch rpm from a phone has only run in an emulator, never in a real ECU.";
    }
    std::string ifItFails(const std::string &calId) const {
        return faultWarning(isDriven(calId));
    }

    std::uint32_t fromAddr() const {
        return lookups.empty() ? start : lookups.front().codeAt;
    }

    static std::uint32_t dataPtrOffset(const SwitchedTable &t) {
        return t.twoAxes ? 16u : 8u;
    }
    static std::uint32_t descriptorLength(const SwitchedTable &t) {
        return dataPtrOffset(t) + 4u;
    }

    bool pointsAt(const std::vector<std::uint8_t> &rom, const SwitchedTable &t, std::uint32_t descriptor) const {
        const std::uint32_t off = descriptor + dataPtrOffset(t);
        if (off + 4u > rom.size()) return false;
        const std::uint32_t a = detail::u32be(rom, off);
        return (descriptor == t.descriptors.front()) ? (a == t.address) : (a < programStart);
    }

    std::vector<PlacedTable> placed() const {
        std::vector<PlacedTable> out;
        out.reserve(tables.size());
        std::uint32_t p = dataAt;
        const int extraMaps = maps - 1;
        for (const auto &t : tables) {
            PlacedTable pt;
            pt.table = &t;
            pt.copies.resize(static_cast<std::size_t>(extraMaps));
            for (int m = 0; m < extraMaps; ++m) {
                pt.copies[static_cast<std::size_t>(m)] = p;
                p = (p + t.size + 3u) & ~3u;
            }
            pt.descriptorsAt = p;
            p += static_cast<std::uint32_t>(t.descriptors.size()) * static_cast<std::uint32_t>(extraMaps) * descriptorLength(t);
            out.push_back(std::move(pt));
        }
        if (p != end) {
            throw std::runtime_error("Map switching layout for " + (calIds.empty() ? std::string("?") : calIds[0]) + " does not add up.");
        }
        return out;
    }

    const CodeParts &partsIn(const std::vector<std::uint8_t> &rom) const {
        if (withPhone.has_value() && !withPhone->calls.empty() &&
            detail::hasBytes(rom, withPhone->calls.back().at, withPhone->calls.back().ours)) {
            return *withPhone;
        }
        if (withPhoneBefore.has_value() && !withPhoneBefore->calls.empty() &&
            detail::hasBytes(rom, withPhoneBefore->calls.back().at, withPhoneBefore->calls.back().ours)) {
            return *withPhoneBefore;
        }
        return plain;
    }

    bool phoneIn(const std::vector<std::uint8_t> &rom) const {
        return partsIn(rom).phone;
    }

    bool onePhoneRpmIn(const std::vector<std::uint8_t> &rom) const {
        return withPhoneBefore.has_value() && &partsIn(rom) == &(*withPhoneBefore);
    }

    bool present(const std::vector<std::uint8_t> &rom) const {
        auto anyCall = [&](const CodeParts &p) {
            for (const auto &c : p.calls) {
                if (detail::hasBytes(rom, c.at, c.ours)) return true;
            }
            return false;
        };
        if (anyCall(plain)) return true;
        if (withPhone.has_value() && anyCall(*withPhone)) return true;
        if (withPhoneBefore.has_value() && anyCall(*withPhoneBefore)) return true;
        for (const auto &l : lookups) {
            if (detail::hasBytes(rom, l.at, l.jump)) return true;
        }
        return false;
    }

    bool otherVersion(const std::vector<std::uint8_t> &rom) const {
        if (detail::isBlank(rom, start, end)) return false;
        for (const auto &c : plain.calls) {
            if (detail::hasBytes(rom, c.at, c.factory)) return false;
        }
        return true;
    }

    std::optional<std::string> whyNot(const std::vector<std::uint8_t> &rom,
                                      const DamLightProfile *damLight) const {
        if (present(rom)) return std::string("It's already in this ROM.");
        if (!detail::isBlank(rom, fromAddr(), end)) {
            return std::string("Something is already stored in the part of the ROM it needs.");
        }
        if (programEnd > rom.size() || programStart >= programEnd) {
            return std::string("ROM size does not match this calibration.");
        }
        const std::vector<std::uint8_t> base = damLight ? damLight->factoryProgram(rom) : rom;
        const std::string got = detail::sha256Hex(base.data() + programStart, programEnd - programStart);
        const std::string notFactory =
            "The program in this ROM isn't the factory one, so another tool has changed more than its tables. "
            "Map switching is only safe on the factory program.";
        if (got != detail::toLowerAscii(programSha256)) return notFactory;
        for (const auto &l : lookups) {
            if (l.at < programStart || l.at >= programEnd) return notFactory;
        }
        for (const auto &c : plain.calls) {
            if (c.at < programStart || c.at >= programEnd) return notFactory;
        }
        for (const auto &t : tables) {
            for (std::uint32_t d : t.descriptors) {
                if (!pointsAt(rom, t, d)) return notFactory;
            }
        }
        return std::nullopt;
    }

    std::vector<PatchChunk> turnOnWrites(const std::vector<std::uint8_t> &rom,
                                         const CodeParts &parts,
                                         const DamLightProfile *damLight) const {
        if (auto no = whyNot(rom, damLight)) throw std::runtime_error(*no);
        std::vector<PatchChunk> w;
        for (const auto &l : lookups) {
            std::vector<std::uint8_t> code = l.code;
            std::memcpy(code.data() + l.moved, rom.data() + l.at, 6);
            std::memcpy(code.data() + l.moved + 8, rom.data() + l.at + 6, 2);
            w.push_back({l.codeAt, std::move(code)});
            w.push_back({l.at, l.jump});
        }
        w.insert(w.end(), parts.code.begin(), parts.code.end());
        w.insert(w.end(), parts.settings.begin(), parts.settings.end());
        for (const auto &h : parts.calls) {
            if (!detail::hasBytes(rom, h.at, h.factory)) {
                throw std::runtime_error("The factory code at " + detail::hexAddr(h.at) + " isn't what it should be.");
            }
            w.push_back({h.at, h.ours});
        }

        const bool two = (maps == 2);
        const std::size_t rowSize = two ? 8u : 16u;
        std::vector<std::uint8_t> index(two ? 1024u : static_cast<std::size_t>((descriptorsTo - descriptorsFrom) / 4u), 0xFFu);
        std::size_t totalDescs = 0;
        for (const auto &t : tables) totalDescs += t.descriptors.size();
        std::vector<std::uint8_t> rows(totalDescs * rowSize, 0xFFu);

        std::size_t slot = 0;
        const auto placedList = placed();
        for (const auto &pt : placedList) {
            const auto &t = *pt.table;
            for (std::uint32_t c : pt.copies) {
                w.push_back({c, std::vector<std::uint8_t>(rom.begin() + t.address, rom.begin() + t.address + t.size)});
            }
            std::uint32_t p = pt.descriptorsAt;
            const std::uint32_t dLen = descriptorLength(t);
            const std::uint32_t ptrOff = dataPtrOffset(t);
            for (std::uint32_t d : t.descriptors) {
                const std::size_t idxPos = two
                    ? static_cast<std::size_t>((((d >> 2) * multiplier) & 0xFFFFu) >> 6)
                    : static_cast<std::size_t>((d - descriptorsFrom) / 4u);
                if (idxPos >= index.size()) {
                    throw std::runtime_error("Descriptor index out of bounds for " + detail::hexAddr(d));
                }
                index[idxPos] = static_cast<std::uint8_t>(slot);
                for (std::size_t m = 0; m < pt.copies.size(); ++m) {
                    std::vector<std::uint8_t> desc(rom.begin() + d, rom.begin() + d + dLen);
                    detail::put32be(desc.data() + ptrOff, pt.copies[m]);
                    w.push_back({p, std::move(desc)});
                    detail::put32be(rows.data() + slot * rowSize + (two ? 4u : m * 4u), p);
                    p += dLen;
                }
                detail::put32be(rows.data() + slot * rowSize + (two ? 0u : 12u), d);
                ++slot;
            }
        }
        w.push_back({indexAt, std::move(index)});
        w.push_back({rowsAt, std::move(rows)});
        return w;
    }

    std::vector<PatchChunk> turnOnWrites(const std::vector<std::uint8_t> &rom,
                                         bool phone,
                                         const DamLightProfile *damLight) const {
        if (phone && !withPhone.has_value()) {
            throw std::runtime_error(automatic ? noLaunchMessage() : "A phone can't set the launch rpm of map switching in this ROM.");
        }
        return turnOnWrites(rom, phone ? *withPhone : plain, damLight);
    }

    std::vector<PatchChunk> turnOffWrites(const std::vector<std::uint8_t> &rom) const {
        const auto &parts = partsIn(rom);
        std::vector<PatchChunk> w;
        for (const auto &l : lookups) {
            if (!detail::hasBytes(rom, l.at, l.jump)) {
                throw std::runtime_error("Map switching isn't all there in this ROM, so it can't be taken out. Start again from a ROM without it.");
            }
            const std::uint32_t movedAt = l.codeAt + static_cast<std::uint32_t>(l.moved);
            std::vector<std::uint8_t> orig(8);
            std::memcpy(orig.data(), rom.data() + movedAt, 6);
            std::memcpy(orig.data() + 6, rom.data() + movedAt + 8, 2);
            w.push_back({l.at, std::move(orig)});
        }
        for (const auto &h : parts.calls) w.push_back({h.at, h.factory});
        w.push_back({fromAddr(), std::vector<std::uint8_t>(end - fromAddr(), 0xFFu)});
        return w;
    }

    std::vector<std::uint8_t> rebuilt(const std::vector<std::uint8_t> &rom,
                                      const CodeParts &parts,
                                      const DamLightProfile *damLight) const {
        std::vector<std::uint8_t> to = rom;
        applyWritesChecked(to, turnOffWrites(rom));
        applyWritesChecked(to, turnOnWrites(to, parts, damLight));
        for (const auto &s : plain.settings) {
            std::memcpy(to.data() + s.at, rom.data() + s.at, s.bytes.size());
        }
        for (const auto &pt : placed()) {
            for (std::uint32_t c : pt.copies) {
                std::memcpy(to.data() + c, rom.data() + c, pt.table->size);
            }
        }
        return to;
    }

    std::vector<std::uint8_t> withPhoneOption(const std::vector<std::uint8_t> &rom,
                                              bool on,
                                              const DamLightProfile *damLight) const {
        if (on && !withPhone.has_value()) {
            throw std::runtime_error(automatic ? noLaunchMessage() : "A phone can't set the launch rpm of map switching in this ROM.");
        }
        return rebuilt(rom, on ? *withPhone : plain, damLight);
    }

    FeatureState stateOf(const std::vector<std::uint8_t> &rom, const DamLightProfile *damLight) const {
        if (!present(rom)) return FeatureState::Off;
        try {
            return rebuilt(rom, partsIn(rom), damLight) == rom ? FeatureState::On : FeatureState::Damaged;
        } catch (...) {
            return FeatureState::Damaged;
        }
    }

    bool rollingIn(const std::vector<std::uint8_t> &rom) const {
        return canRoll() && settingsAt + kRollingTimeAt + 2u <= rom.size() &&
               detail::u16be(rom, settingsAt + kRollingTimeAt) > 0;
    }

    std::vector<PatchChunk> setRollingWrites(bool on) const {
        if (automatic && on) throw std::runtime_error(noLaunchMessage());
        const std::uint16_t v = on ? kRollingTimeDefault : 0u;
        std::vector<std::uint8_t> b(2);
        detail::put16be(b.data(), v);
        return { {settingsAt + kRollingTimeAt, std::move(b)} };
    }

    bool lastMapIn(const std::vector<std::uint8_t> &rom) const {
        return settingsAt + kLastMapAt < rom.size() && rom[settingsAt + kLastMapAt] != 0;
    }

    std::vector<PatchChunk> setLastMapWrites(bool on) const {
        return { {settingsAt + kLastMapAt, {static_cast<std::uint8_t>(on ? 1u : 0u)}} };
    }

    std::vector<PatchChunk> setLaunchAllMapsWrites(double rpm) const {
        if (automatic) throw std::runtime_error(noLaunchMessage());
        std::vector<PatchChunk> w;
        const auto bytes = rpmBytes(rpm);
        for (int m = 0; m < maps; ++m) {
            w.push_back({settingsAt + 0x40u + 16u * static_cast<std::uint32_t>(m), bytes});
        }
        return w;
    }

    std::vector<PatchChunk> copyMapWrites(const std::vector<std::uint8_t> &rom, int fromMap, int toMap) const {
        if (fromMap == toMap || fromMap < 1 || toMap < 1 || fromMap > maps || toMap > maps) {
            throw std::runtime_error("Pick two different maps.");
        }
        const auto placedList = placed();
        auto addrOf = [](const PlacedTable &pt, int m) -> std::uint32_t {
            return m == 1 ? pt.table->address : pt.copies[static_cast<std::size_t>(m - 2)];
        };
        std::vector<PatchChunk> w;
        std::map<std::uint32_t, std::vector<std::uint8_t>> writtenByFactory;
        for (const auto &pt : placedList) {
            const std::uint32_t src = addrOf(pt, fromMap);
            const std::uint32_t dst = addrOf(pt, toMap);
            std::vector<std::uint8_t> bytes(rom.begin() + src, rom.begin() + src + pt.table->size);
            if (toMap == 1) writtenByFactory[pt.table->address] = bytes;
            w.push_back({dst, std::move(bytes)});
        }
        if (toMap == 1) {
            // Map 1's torque tables have a second copy read by the torque monitor.
            for (const auto &t : tables) {
                for (std::size_t i = 1; i < t.descriptors.size(); ++i) {
                    const std::uint32_t twin = detail::u32be(rom, t.descriptors[i] + dataPtrOffset(t));
                    if (twin != t.address) {
                        auto it = writtenByFactory.find(t.address);
                        if (it != writtenByFactory.end()) w.push_back({twin, it->second});
                    }
                }
            }
        }
        return w;
    }

    std::vector<SettingSpec> settingSpecs() const {
        std::vector<SettingSpec> out;
        if (!automatic) {
            out = {
                {"Launch RPM", 0x40, maps},
                {"Launch Boost Target", 0x44, maps},
                {"Launch Timing Pull per kPa", 0x46, maps},
                {"Launch Timing Pull Limit", 0x47, maps},
                {"Launch Lowest Timing", 0x48, maps},
                {"Launch and Flat-Foot Pedal", 0x49, maps},
                {"Launch Top Speed", 0x4A, maps},
                {"Flat-Foot Shift RPM", 0x42, maps},
                {"Flat-Foot Lowest Speed", 0x4B, maps},
                {"Rolling Launch Boost Target", 0x4C, maps},
                {"Rolling Launch Time Limit", kRollingTimeAt, 1},
                {"Rolling Launch Pedal", 0x18, 1},
                {"Rolling Launch Lowest Speed", 0x19, 1},
                {"Rolling Launch Top Speed", 0x1A, 1},
                {"Rolling Launch Lowest RPM", 0x12, 1},
                {"Rolling Launch Highest RPM", 0x14, 1},
            };
        }
        out.push_back({"Number of Maps", 0x09, 1, static_cast<double>(maps)});
        out.push_back({"Start on the Last Map", kLastMapAt, 1});
        out.push_back({"Map Change Hold Time", 0x04, 1});
        if (!automatic) {
            out.push_back({"Launch Timing Pull Time Limit", 0x10, 1});
            out.push_back({"Launch Lowest Coolant Temperature", 0x0C, 1});
        }
        return out;
    }

    std::vector<SettingTableDef> settingTables(const BoostScalingHint &boostHint) const {
        std::vector<SettingTableDef> out;
        for (const auto &spec : settingSpecs()) {
            out.push_back(buildSettingTable(spec, settingsAt, folder(), true, boostHint));
        }
        return out;
    }

    std::vector<PatchChunk> carryFrom(const LaunchCodeProfile &from, const std::vector<std::uint8_t> &oldRom) const {
        std::vector<PatchChunk> w;
        const auto mine = settingSpecs();
        const auto theirs = from.settingSpecs();
        for (const auto &s : mine) {
            auto it = std::find_if(theirs.begin(), theirs.end(), [&](const SettingSpec &x) { return x.name == s.name; });
            if (it == theirs.end()) continue;
            const std::uint32_t sz = settingStorageBytes(s.name);
            const std::uint32_t src = from.settingsAt + it->offset;
            if (src + sz > oldRom.size()) continue;
            std::vector<std::uint8_t> val(oldRom.begin() + src, oldRom.begin() + src + sz);
            for (int r = 0; r < s.mapRows; ++r) {
                w.push_back({settingsAt + s.offset + 16u * static_cast<std::uint32_t>(r), val});
            }
        }
        return w;
    }
};

// ============================================================================
// Catalog of all bundled 2015-2021 WRX ROM feature profiles
// ============================================================================
class RomFeatureCatalog {
public:
    std::vector<DamLightProfile> damLights;
    std::vector<LaunchCodeProfile> launchControls;
    std::vector<LaunchCodeProfile> rollingLaunches;
    std::vector<MapSwitchingProfile> mapSwitchings;

    void loadDamLightsJson(const std::string &jsonText) {
        damLights.clear();
        const auto root = detail::parseJson(jsonText);
        for (const auto &r : root.at("roms").arrVal) {
            DamLightProfile p;
            for (const auto &id : r.at("calIds").arrVal) p.calIds.push_back(id.asString());
            p.programStart = detail::parseHexU32(r.at("program").at(0).asString());
            p.programEnd = detail::parseHexU32(r.at("program").at(1).asString());
            p.programSha256 = r.at("programSha256").asString();
            p.start = detail::parseHexU32(r.at("start").asString());
            p.end = detail::parseHexU32(r.at("end").asString());
            for (const auto &c : r.at("code").arrVal) {
                p.code.push_back({detail::parseHexU32(c.at(0).asString()), detail::parseHexBytes(c.at(1).asString())});
            }
            const auto &call = r.at("calls").at(0);
            p.call = {detail::parseHexU32(call.at(0).asString()),
                      detail::parseHexBytes(call.at(1).asString()),
                      detail::parseHexBytes(call.at(2).asString())};
            damLights.push_back(std::move(p));
        }
    }

    void loadLaunchControlJson(const std::string &jsonText) {
        launchControls = parseLaunchJson(jsonText, AddedCodeKind::LaunchControl, 0);
    }

    void loadRollingLaunchJson(const std::string &jsonText) {
        rollingLaunches = parseLaunchJson(jsonText, AddedCodeKind::RollingLaunch, 4);
    }

    void loadMapSwitchingJson(const std::string &jsonText) {
        mapSwitchings.clear();
        const auto root = detail::parseJson(jsonText);
        for (const auto &r : root.at("roms").arrVal) {
            MapSwitchingProfile m;
            for (const auto &id : r.at("calIds").arrVal) m.calIds.push_back(id.asString());
            m.automatic = r.has("cvt") || r.has("automatic");
            m.maps = r.at("maps").asInt();
            m.programStart = detail::parseHexU32(r.at("program").at(0).asString());
            m.programEnd = detail::parseHexU32(r.at("program").at(1).asString());
            m.programSha256 = r.at("programSha256").asString();
            m.descriptorsFrom = detail::parseHexU32(r.at("descriptors").at(0).asString());
            m.descriptorsTo = detail::parseHexU32(r.at("descriptors").at(1).asString());
            m.multiplier = static_cast<std::uint32_t>(r.at("multiplier").asInt());
            m.indexAt = detail::parseHexU32(r.at("index").asString());
            m.rowsAt = detail::parseHexU32(r.at("rows").asString());
            m.dataAt = detail::parseHexU32(r.at("data").asString());
            m.start = detail::parseHexU32(r.at("start").asString());
            m.end = detail::parseHexU32(r.at("end").asString());
            m.settingsAt = detail::parseHexU32(r.at("settingsAt").asString());
            for (const auto &l : r.at("lookups").arrVal) {
                LookupHook h;
                h.at = detail::parseHexU32(l.at("at").asString());
                h.jump = detail::parseHexBytes(l.at("jump").asString());
                h.codeAt = detail::parseHexU32(l.at("code").asString());
                h.code = detail::parseHexBytes(l.at("bytes").asString());
                h.moved = h.code.size() - 10u;
                m.lookups.push_back(std::move(h));
            }
            for (const auto &t : r.at("tables").arrVal) {
                SwitchedTable st;
                st.address = detail::parseHexU32(t.at(0).asString());
                st.size = static_cast<std::uint32_t>(t.at(1).asInt() * t.at(2).asInt() * t.at(3).asInt());
                st.twoAxes = t.at(2).asInt() > 1;
                for (const auto &d : t.at(4).arrVal) st.descriptors.push_back(detail::parseHexU32(d.asString()));
                m.tables.push_back(std::move(st));
            }
            auto settings = parseChunks(r.at("settings"));
            m.plain = parseParts(r, settings, false);
            if (r.has("phone")) m.withPhone = parsePhoneParts(r.at("phone"), settings);
            if (r.has("phoneBefore")) m.withPhoneBefore = parsePhoneParts(r.at("phoneBefore"), settings);
            mapSwitchings.push_back(std::move(m));
        }
    }

    const DamLightProfile *damLightFor(const std::string &calId) const {
        for (const auto &p : damLights) if (p.supports(calId)) return &p;
        return nullptr;
    }
    const LaunchCodeProfile *launchControlFor(const std::string &calId) const {
        for (const auto &p : launchControls) if (p.supports(calId)) return &p;
        return nullptr;
    }
    const LaunchCodeProfile *rollingLaunchFor(const std::string &calId) const {
        for (const auto &p : rollingLaunches) if (p.supports(calId)) return &p;
        return nullptr;
    }
    const MapSwitchingProfile *mapSwitchingFor(const std::string &calId) const {
        for (const auto &p : mapSwitchings) if (p.supports(calId)) return &p;
        return nullptr;
    }

private:
    static std::vector<PatchChunk> parseChunks(const detail::JsonValue &arr) {
        std::vector<PatchChunk> out;
        for (const auto &b : arr.arrVal) {
            out.push_back({detail::parseHexU32(b.at(0).asString()), detail::parseHexBytes(b.at(1).asString())});
        }
        return out;
    }
    static std::vector<CallPatch> parseCalls(const detail::JsonValue &arr) {
        std::vector<CallPatch> out;
        for (const auto &c : arr.arrVal) {
            out.push_back({detail::parseHexU32(c.at(0).asString()),
                           detail::parseHexBytes(c.at(1).asString()),
                           detail::parseHexBytes(c.at(2).asString())});
        }
        return out;
    }
    static CodeParts parseParts(const detail::JsonValue &obj, const std::vector<PatchChunk> &settings, bool phone) {
        CodeParts p;
        p.code = parseChunks(obj.at("code"));
        p.calls = parseCalls(obj.at("calls"));
        p.settings = settings;
        p.phone = phone;
        return p;
    }
    static CodeParts parsePhoneParts(const detail::JsonValue &obj, const std::vector<PatchChunk> &baseSettings) {
        std::vector<PatchChunk> merged = baseSettings;
        const auto &extra = obj.at("settings");
        merged.push_back({detail::parseHexU32(extra.at(0).asString()), detail::parseHexBytes(extra.at(1).asString())});
        return parseParts(obj, merged, true);
    }
    static std::vector<LaunchCodeProfile> parseLaunchJson(const std::string &jsonText,
                                                          AddedCodeKind kind,
                                                          std::uint32_t launchAt) {
        std::vector<LaunchCodeProfile> out;
        const auto root = detail::parseJson(jsonText);
        for (const auto &r : root.at("roms").arrVal) {
            LaunchCodeProfile p;
            p.kind = kind;
            p.launchAt = launchAt;
            for (const auto &id : r.at("calIds").arrVal) p.calIds.push_back(id.asString());
            p.programStart = detail::parseHexU32(r.at("program").at(0).asString());
            p.programEnd = detail::parseHexU32(r.at("program").at(1).asString());
            p.programSha256 = r.at("programSha256").asString();
            p.start = detail::parseHexU32(r.at("start").asString());
            p.end = detail::parseHexU32(r.at("end").asString());
            p.settingsAt = detail::parseHexU32(r.at("settingsAt").asString());
            p.revLimitAddr = detail::parseHexU32(r.at("revLimit").asString());
            std::vector<PatchChunk> settings = {
                {p.settingsAt, detail::parseHexBytes(r.at("settings").asString())}
            };
            p.plain = parseParts(r, settings, false);
            if (r.has("phone")) p.withPhone = parsePhoneParts(r.at("phone"), settings);
            out.push_back(std::move(p));
        }
        return out;
    }
};

// ============================================================================
// High-level document inspection & mutation helpers (mirrors TuneDocument.cs)
// ============================================================================
struct RomFeatureStatus {
    std::string calId;
    const DamLightProfile *damLight = nullptr;
    const LaunchCodeProfile *launchControl = nullptr;
    const LaunchCodeProfile *rollingLaunch = nullptr;
    const MapSwitchingProfile *mapSwitching = nullptr;

    AddedCodeKind activeAdded = AddedCodeKind::None;
    AddedCodeKind damagedAdded = AddedCodeKind::None;
    FeatureState damLightState = FeatureState::Off;

    bool phoneRpm = false;
    bool onePhoneRpm = false;
    bool mapRollingOn = false;
    bool startOnLastMap = false;

    bool anySupported() const {
        return damLight != nullptr || launchControl != nullptr ||
               rollingLaunch != nullptr || mapSwitching != nullptr;
    }
    bool anyActive() const {
        return activeAdded != AddedCodeKind::None || damLightState == FeatureState::On;
    }
    bool anyDamaged() const {
        return damagedAdded != AddedCodeKind::None || damLightState == FeatureState::Damaged;
    }
    FeatureState stateOf(AddedCodeKind k) const {
        if (k == AddedCodeKind::None) return FeatureState::Off;
        if (activeAdded == k) return FeatureState::On;
        if (damagedAdded == k) return FeatureState::Damaged;
        return FeatureState::Off;
    }
};

inline RomFeatureStatus inspectRom(const RomFeatureCatalog &catalog, const std::vector<std::uint8_t> &rom) {
    RomFeatureStatus s;
    s.calId = detectWrxCalId(rom);
    if (s.calId.empty()) return s;

    s.damLight = catalog.damLightFor(s.calId);
    s.launchControl = catalog.launchControlFor(s.calId);
    s.rollingLaunch = catalog.rollingLaunchFor(s.calId);
    s.mapSwitching = catalog.mapSwitchingFor(s.calId);

    if (s.damLight) s.damLightState = s.damLight->stateOf(rom);

    // Check mutually exclusive AddedCode features in the same priority order as RayTuned.Core.
    if (s.mapSwitching && s.mapSwitching->present(rom)) {
        auto st = s.mapSwitching->stateOf(rom, s.damLight);
        if (st == FeatureState::On) {
            s.activeAdded = AddedCodeKind::MapSwitching;
            s.phoneRpm = s.mapSwitching->phoneIn(rom);
            s.onePhoneRpm = s.mapSwitching->onePhoneRpmIn(rom);
            s.mapRollingOn = s.mapSwitching->rollingIn(rom);
            s.startOnLastMap = s.mapSwitching->lastMapIn(rom);
        } else if (st == FeatureState::Damaged) {
            s.damagedAdded = AddedCodeKind::MapSwitching;
        }
    } else if (s.rollingLaunch && s.rollingLaunch->present(rom)) {
        auto st = s.rollingLaunch->stateOf(rom, s.damLight);
        if (st == FeatureState::On) {
            s.activeAdded = AddedCodeKind::RollingLaunch;
            s.phoneRpm = s.rollingLaunch->phoneIn(rom);
        } else if (st == FeatureState::Damaged) {
            s.damagedAdded = AddedCodeKind::RollingLaunch;
        }
    } else if (s.launchControl && s.launchControl->present(rom)) {
        auto st = s.launchControl->stateOf(rom, s.damLight);
        if (st == FeatureState::On) {
            s.activeAdded = AddedCodeKind::LaunchControl;
        } else if (st == FeatureState::Damaged) {
            s.damagedAdded = AddedCodeKind::LaunchControl;
        }
    } else {
        if (s.mapSwitching && s.mapSwitching->otherVersion(rom)) s.damagedAdded = AddedCodeKind::MapSwitching;
        else if (s.rollingLaunch && s.rollingLaunch->otherVersion(rom)) s.damagedAdded = AddedCodeKind::RollingLaunch;
        else if (s.launchControl && s.launchControl->otherVersion(rom)) s.damagedAdded = AddedCodeKind::LaunchControl;
    }

    return s;
}

inline std::vector<std::uint8_t> stripAddedCode(const RomFeatureStatus &st, const std::vector<std::uint8_t> &rom) {
    std::vector<std::uint8_t> out = rom;
    if (st.activeAdded == AddedCodeKind::MapSwitching && st.mapSwitching) {
        applyWritesChecked(out, st.mapSwitching->turnOffWrites(rom));
    } else if (st.activeAdded == AddedCodeKind::RollingLaunch && st.rollingLaunch) {
        applyWritesChecked(out, st.rollingLaunch->turnOffWrites(rom));
    } else if (st.activeAdded == AddedCodeKind::LaunchControl && st.launchControl) {
        applyWritesChecked(out, st.launchControl->turnOffWrites(rom));
    }
    return out;
}

inline std::string damagedMessage(const RomFeatureStatus &st) {
    if (st.damagedAdded == AddedCodeKind::MapSwitching && st.mapSwitching) return st.mapSwitching->brokenMessage();
    if (st.damagedAdded == AddedCodeKind::RollingLaunch && st.rollingLaunch) return st.rollingLaunch->brokenMessage();
    if (st.damagedAdded == AddedCodeKind::LaunchControl && st.launchControl) return st.launchControl->brokenMessage();
    if (st.damLightState == FeatureState::Damaged && st.damLight) return st.damLight->brokenMessage();
    return {};
}

inline std::optional<std::string> whyNotAdded(const RomFeatureStatus &st,
                                              AddedCodeKind target,
                                              const std::vector<std::uint8_t> &rom) {
    if (st.damagedAdded != AddedCodeKind::None) return damagedMessage(st);
    if (target == AddedCodeKind::LaunchControl) {
        if (!st.launchControl) return std::string("Launch control hasn't been worked out for this ROM.");
        if (st.activeAdded == AddedCodeKind::MapSwitching)
            return std::string("Map switching has launch control of its own. To use launch control alone, turn map switching off first.");
        if (st.activeAdded == AddedCodeKind::RollingLaunch)
            return std::string("Rolling launch has launch control of its own. To use launch control alone, turn rolling launch off first.");
        const auto checkRom = (st.activeAdded == target) ? rom : stripAddedCode(st, rom);
        return st.launchControl->whyNot(checkRom, st.damLight);
    }
    if (target == AddedCodeKind::RollingLaunch) {
        if (!st.rollingLaunch) return std::string("Rolling launch hasn't been worked out for this ROM.");
        if (st.activeAdded == AddedCodeKind::MapSwitching)
            return std::string("Map switching has rolling launch of its own. To use rolling launch without the maps, turn map switching off first.");
        const auto checkRom = (st.activeAdded == target) ? rom : stripAddedCode(st, rom);
        return st.rollingLaunch->whyNot(checkRom, st.damLight);
    }
    if (target == AddedCodeKind::MapSwitching) {
        if (!st.mapSwitching) return std::string("Map switching hasn't been worked out for this ROM.");
        const auto checkRom = (st.activeAdded == target) ? rom : stripAddedCode(st, rom);
        return st.mapSwitching->whyNot(checkRom, st.damLight);
    }
    return std::string("Unknown feature.");
}

inline std::optional<std::string> whyNotDamLight(const RomFeatureStatus &st, const std::vector<std::uint8_t> &rom) {
    if (!st.damLight) return std::string("The DAM warning light hasn't been worked out for this ROM.");
    if (st.damLightState == FeatureState::Damaged) return st.damLight->brokenMessage();
    if (st.damagedAdded != AddedCodeKind::None) return damagedMessage(st);
    return st.damLight->whyNot(stripAddedCode(st, rom));
}

inline std::vector<std::uint8_t> setDamLight(const RomFeatureCatalog &catalog,
                                             const std::vector<std::uint8_t> &rom,
                                             bool on) {
    const auto st = inspectRom(catalog, rom);
    if (!st.damLight) throw std::runtime_error("The DAM warning light hasn't been worked out for this ROM.");
    if (on == (st.damLightState == FeatureState::On)) return rom;
    if (on) {
        if (auto no = whyNotDamLight(st, rom)) throw std::runtime_error(*no);
    }
    return st.damLight->with(rom, on);
}

inline std::vector<std::uint8_t> setLaunchFeature(const RomFeatureCatalog &catalog,
                                                  const std::vector<std::uint8_t> &rom,
                                                  AddedCodeKind target,
                                                  const std::optional<LaunchSettings> &settings,
                                                  std::optional<bool> phone = std::nullopt) {
    const auto st = inspectRom(catalog, rom);
    const LaunchCodeProfile *profile =
        (target == AddedCodeKind::RollingLaunch) ? st.rollingLaunch : st.launchControl;
    if (!profile) {
        throw std::runtime_error((target == AddedCodeKind::RollingLaunch ? std::string("Rolling launch") : std::string("Launch control"))
                                 + " hasn't been worked out for this ROM.");
    }
    const bool alreadyOn = (st.activeAdded == target);
    if (!settings.has_value()) {
        return alreadyOn ? stripAddedCode(st, rom) : rom;
    }
    std::vector<std::uint8_t> out;
    if (!alreadyOn) {
        if (auto no = whyNotAdded(st, target, rom)) throw std::runtime_error(*no);
        out = stripAddedCode(st, rom);
        const bool wantPhone = phone.has_value() ? *phone : (st.phoneRpm && profile->canHavePhone());
        applyWritesChecked(out, profile->turnOnWrites(out, wantPhone, st.damLight));
        if (st.activeAdded == AddedCodeKind::LaunchControl && st.launchControl && target == AddedCodeKind::RollingLaunch) {
            applyWritesChecked(out, profile->carryFrom(*st.launchControl, rom));
        }
    } else if (phone.has_value() && *phone != st.phoneRpm) {
        out = profile->withPhoneOption(rom, *phone, st.damLight);
    } else {
        out = rom;
    }
    applyWritesChecked(out, profile->setLaunchWrites(out, *settings));
    return out;
}

inline std::vector<std::uint8_t> setMapSwitching(const RomFeatureCatalog &catalog,
                                                 const std::vector<std::uint8_t> &rom,
                                                 bool on,
                                                 std::optional<double> launchRpm = std::nullopt,
                                                 std::optional<bool> rolling = std::nullopt,
                                                 bool startOnLastMap = false,
                                                 std::optional<bool> phone = std::nullopt) {
    const auto st = inspectRom(catalog, rom);
    if (!st.mapSwitching) throw std::runtime_error("Map switching hasn't been worked out for this ROM.");
    const bool alreadyOn = (st.activeAdded == AddedCodeKind::MapSwitching);
    if (on == alreadyOn) return rom;
    if (!on) return stripAddedCode(st, rom);

    if (st.mapSwitching->automatic &&
        (launchRpm.has_value() || rolling == true || phone == true)) {
        throw std::runtime_error(st.mapSwitching->noLaunchMessage());
    }
    if (auto no = whyNotAdded(st, AddedCodeKind::MapSwitching, rom)) throw std::runtime_error(*no);
    std::vector<std::uint8_t> out = stripAddedCode(st, rom);
    const bool wantPhone = phone.has_value() ? *phone : (st.phoneRpm && st.mapSwitching->canHavePhone());
    applyWritesChecked(out, st.mapSwitching->turnOnWrites(out, wantPhone, st.damLight));
    if (st.activeAdded == AddedCodeKind::LaunchControl && st.launchControl) {
        applyWritesChecked(out, st.mapSwitching->carryFrom(*st.launchControl, rom));
    } else if (st.activeAdded == AddedCodeKind::RollingLaunch && st.rollingLaunch) {
        applyWritesChecked(out, st.mapSwitching->carryFrom(*st.rollingLaunch, rom));
    }
    if (launchRpm.has_value()) {
        if (st.launchControl) st.launchControl->checkLaunch(rom, LaunchSettings{*launchRpm, std::nullopt});
        applyWritesChecked(out, st.mapSwitching->setLaunchAllMapsWrites(*launchRpm));
    }
    if (rolling.has_value() && *rolling != st.mapSwitching->rollingIn(out)) {
        applyWritesChecked(out, st.mapSwitching->setRollingWrites(*rolling));
    }
    if (startOnLastMap) {
        applyWritesChecked(out, st.mapSwitching->setLastMapWrites(true));
    }
    return out;
}

inline std::vector<std::uint8_t> setMapRolling(const RomFeatureCatalog &catalog,
                                               const std::vector<std::uint8_t> &rom,
                                               bool on) {
    const auto st = inspectRom(catalog, rom);
    if (st.activeAdded != AddedCodeKind::MapSwitching || !st.mapSwitching) {
        throw std::runtime_error("Map switching isn't on in this tune.");
    }
    if (on == st.mapRollingOn) return rom;
    std::vector<std::uint8_t> out = rom;
    applyWritesChecked(out, st.mapSwitching->setRollingWrites(on));
    return out;
}

inline std::vector<std::uint8_t> setStartOnLastMap(const RomFeatureCatalog &catalog,
                                                   const std::vector<std::uint8_t> &rom,
                                                   bool on) {
    const auto st = inspectRom(catalog, rom);
    if (st.activeAdded != AddedCodeKind::MapSwitching || !st.mapSwitching) {
        throw std::runtime_error("Map switching isn't on in this tune.");
    }
    if (on == st.startOnLastMap) return rom;
    std::vector<std::uint8_t> out = rom;
    applyWritesChecked(out, st.mapSwitching->setLastMapWrites(on));
    return out;
}

inline std::vector<std::uint8_t> setPhoneRpm(const RomFeatureCatalog &catalog,
                                             const std::vector<std::uint8_t> &rom,
                                             bool on) {
    const auto st = inspectRom(catalog, rom);
    if (st.activeAdded == AddedCodeKind::MapSwitching && st.mapSwitching) {
        if (on && st.mapSwitching->automatic) throw std::runtime_error(st.mapSwitching->noLaunchMessage());
        if (on != st.phoneRpm || (on && st.onePhoneRpm)) {
            return st.mapSwitching->withPhoneOption(rom, on, st.damLight);
        }
        return rom;
    }
    if (st.activeAdded == AddedCodeKind::RollingLaunch && st.rollingLaunch) {
        if (on != st.phoneRpm) {
            return st.rollingLaunch->withPhoneOption(rom, on, st.damLight);
        }
        return rom;
    }
    throw std::runtime_error("Rolling launch or map switching has to be on in this tune for that.");
}

inline std::vector<std::uint8_t> copyMap(const RomFeatureCatalog &catalog,
                                         const std::vector<std::uint8_t> &rom,
                                         int fromMap,
                                         int toMap) {
    const auto st = inspectRom(catalog, rom);
    if (st.activeAdded != AddedCodeKind::MapSwitching || !st.mapSwitching) {
        throw std::runtime_error("Map switching isn't on in this tune.");
    }
    std::vector<std::uint8_t> out = rom;
    applyWritesChecked(out, st.mapSwitching->copyMapWrites(rom, fromMap, toMap));
    return out;
}

inline std::string activeProofSummary(const RomFeatureStatus &st) {
    std::vector<std::string> notes;
    if (st.activeAdded == AddedCodeKind::MapSwitching && st.mapSwitching) {
        std::string s = std::string(st.mapSwitching->automatic ? "Map switching is on. " : "Map switching and launch control are on. ")
                      + st.mapSwitching->triedWarning(st.calId);
        if (st.phoneRpm && !st.mapSwitching->isDriven(st.calId)) {
            s += " " + st.mapSwitching->phoneTriedWarning(st.calId);
        }
        s += " " + st.mapSwitching->ifItFails(st.calId);
        notes.push_back(std::move(s));
    } else if (st.activeAdded == AddedCodeKind::RollingLaunch && st.rollingLaunch) {
        std::string s = "Rolling launch is on. " + st.rollingLaunch->triedWarning(st.calId);
        if (st.phoneRpm) s += " " + st.rollingLaunch->phoneTriedWarning(st.calId);
        s += " " + faultWarning(st.rollingLaunch->isDriven(st.calId) && !st.phoneRpm);
        notes.push_back(std::move(s));
    } else if (st.activeAdded == AddedCodeKind::LaunchControl && st.launchControl) {
        notes.push_back("Launch control is on. " + st.launchControl->triedWarning(st.calId) + " " + st.launchControl->ifItFails(st.calId));
    }
    if (st.damLightState == FeatureState::On && st.damLight) {
        notes.push_back("The DAM warning light is on. " + st.damLight->triedWarning(st.calId));
    }
    std::string out;
    for (std::size_t i = 0; i < notes.size(); ++i) {
        if (i > 0) out += "\n\n";
        out += notes[i];
    }
    return out;
}

} // namespace rom_features

#endif // FASTECU_ROM_FEATURES_CORE_H
