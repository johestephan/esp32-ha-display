#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <vector>

// STL-compatible PSRAM allocator (falls back to internal heap if PSRAM is absent)
template <typename T>
struct PsramStlAllocator {
    using value_type = T;

    PsramStlAllocator() noexcept = default;
    template <typename U>
    PsramStlAllocator(const PsramStlAllocator<U> &) noexcept {}

    T *allocate(std::size_t n) {
        if (n == 0) return nullptr;
        std::size_t bytes = n * sizeof(T);
        void *p = ps_malloc(bytes);
        if (!p) p = std::malloc(bytes);
        if (!p) std::abort();
        return static_cast<T *>(p);
    }

    void deallocate(T *p, std::size_t) noexcept {
        std::free(p);
    }

    template <typename U>
    bool operator==(const PsramStlAllocator<U> &) const noexcept { return true; }
    template <typename U>
    bool operator!=(const PsramStlAllocator<U> &) const noexcept { return false; }
};

// Lightweight PSRAM-backed string so large Home Assistant entity tables consume
// zero bytes of internal ESP32 DRAM while remaining drop-in compatible with Arduino String.
class PsStr {
public:
    PsStr() noexcept = default;

    PsStr(const char *s) { assign(s, s ? std::strlen(s) : 0); }
    PsStr(const String &s) { assign(s.c_str(), s.length()); }

    PsStr(const PsStr &other) { assign(other._buf, other._len); }

    PsStr(PsStr &&other) noexcept : _buf(other._buf), _len(other._len) {
        other._buf = nullptr;
        other._len = 0;
    }

    ~PsStr() { clear(); }

    PsStr &operator=(const PsStr &other) {
        if (this != &other) assign(other._buf, other._len);
        return *this;
    }

    PsStr &operator=(PsStr &&other) noexcept {
        if (this != &other) {
            clear();
            _buf = other._buf;
            _len = other._len;
            other._buf = nullptr;
            other._len = 0;
        }
        return *this;
    }

    PsStr &operator=(const char *s) {
        assign(s, s ? std::strlen(s) : 0);
        return *this;
    }

    PsStr &operator=(const String &s) {
        assign(s.c_str(), s.length());
        return *this;
    }

    void clear() noexcept {
        if (_buf) {
            std::free(_buf);
            _buf = nullptr;
        }
        _len = 0;
    }

    const char *c_str() const noexcept { return _buf ? _buf : ""; }
    std::size_t length() const noexcept { return _len; }
    bool isEmpty() const noexcept { return _len == 0; }
    float toFloat() const noexcept { return _buf ? std::strtof(_buf, nullptr) : 0.0f; }
    long toInt() const noexcept { return _buf ? std::strtol(_buf, nullptr, 10) : 0; }

    int indexOf(char ch, unsigned int fromIndex = 0) const noexcept {
        if (!_buf || fromIndex >= _len) return -1;
        const char *p = std::strchr(_buf + fromIndex, ch);
        return p ? static_cast<int>(p - _buf) : -1;
    }

    String substring(unsigned int beginIndex) const {
        if (!_buf || beginIndex >= _len) return String();
        return String(_buf + beginIndex);
    }

    String substring(unsigned int beginIndex, unsigned int endIndex) const {
        if (!_buf || beginIndex >= _len || endIndex <= beginIndex) return String();
        if (endIndex > _len) endIndex = _len;
        String out;
        unsigned int n = endIndex - beginIndex;
        out.reserve(n);
        for (unsigned int i = beginIndex; i < endIndex; i++) out += _buf[i];
        return out;
    }

    explicit operator String() const { return String(c_str()); }

    bool operator==(const PsStr &rhs) const noexcept {
        return _len == rhs._len && std::strcmp(c_str(), rhs.c_str()) == 0;
    }
    bool operator!=(const PsStr &rhs) const noexcept { return !(*this == rhs); }

    bool operator==(const char *rhs) const noexcept {
        return std::strcmp(c_str(), rhs ? rhs : "") == 0;
    }
    bool operator!=(const char *rhs) const noexcept { return !(*this == rhs); }

    bool operator==(const String &rhs) const noexcept {
        return _len == rhs.length() && std::strcmp(c_str(), rhs.c_str()) == 0;
    }
    bool operator!=(const String &rhs) const noexcept { return !(*this == rhs); }

    bool operator<(const PsStr &rhs) const noexcept {
        return std::strcmp(c_str(), rhs.c_str()) < 0;
    }

private:
    char *_buf = nullptr;
    uint32_t _len = 0;

    void assign(const char *s, std::size_t len) {
        if (!s || len == 0) {
            clear();
            return;
        }
        char *nb = static_cast<char *>(ps_malloc(len + 1));
        if (!nb) nb = static_cast<char *>(std::malloc(len + 1));
        if (!nb) {
            clear();
            return;
        }
        std::memcpy(nb, s, len);
        nb[len] = '\0';
        if (_buf) std::free(_buf);
        _buf = nb;
        _len = static_cast<uint32_t>(len);
    }
};

inline bool operator==(const String &lhs, const PsStr &rhs) noexcept {
    return rhs == lhs;
}

inline bool operator!=(const String &lhs, const PsStr &rhs) noexcept {
    return !(rhs == lhs);
}

// Heterogeneous comparator so std::map<PsStr, ...>::find(const String&) does zero allocations
struct PsStrLess {
    using is_transparent = void;
    bool operator()(const PsStr &a, const PsStr &b) const noexcept {
        return std::strcmp(a.c_str(), b.c_str()) < 0;
    }
    bool operator()(const PsStr &a, const String &b) const noexcept {
        return std::strcmp(a.c_str(), b.c_str()) < 0;
    }
    bool operator()(const String &a, const PsStr &b) const noexcept {
        return std::strcmp(a.c_str(), b.c_str()) < 0;
    }
    bool operator()(const PsStr &a, const char *b) const noexcept {
        return std::strcmp(a.c_str(), b ? b : "") < 0;
    }
    bool operator()(const char *a, const PsStr &b) const noexcept {
        return std::strcmp(a ? a : "", b.c_str()) < 0;
    }
};

// Allow ArduinoJson to serialize PsStr directly
inline bool convertToJson(const PsStr &src, ArduinoJson::JsonVariant dst) {
    return dst.set(src.c_str());
}

using PsStrVector = std::vector<PsStr, PsramStlAllocator<PsStr>>;
