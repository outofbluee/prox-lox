#pragma once

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

// Lightweight Arduino.h shim for running unit tests natively on host g++.
class String {
public:
    String() = default;
    String(const char* s) : data_(s ? s : "") {}
    String(const std::string& s) : data_(s) {}

    bool isEmpty() const { return data_.empty(); }
    size_t length() const { return data_.size(); }
    const char* c_str() const { return data_.c_str(); }

    bool operator==(const String& rhs) const { return data_ == rhs.data_; }
    bool operator!=(const String& rhs) const { return data_ != rhs.data_; }
    bool operator==(const char* rhs) const { return data_ == (rhs ? rhs : ""); }
    bool operator!=(const char* rhs) const { return !(*this == rhs); }

    String& operator+=(const char* rhs) {
        if (rhs) data_ += rhs;
        return *this;
    }
    String& operator+=(const String& rhs) {
        data_ += rhs.data_;
        return *this;
    }

    friend String operator+(const String& lhs, const String& rhs) {
        return String(lhs.data_ + rhs.data_);
    }
    friend String operator+(const String& lhs, const char* rhs) {
        return String(lhs.data_ + (rhs ? rhs : ""));
    }
    friend String operator+(const char* lhs, const String& rhs) {
        return String(std::string(lhs ? lhs : "") + rhs.data_);
    }

private:
    std::string data_;
};

struct MockSerial {
    void begin(unsigned long) {}
    void println(const char* s = "") { std::printf("%s\n", s ? s : ""); }
    void printf(const char* fmt, ...) {
        va_list args;
        va_start(args, fmt);
        std::vprintf(fmt, args);
        va_end(args);
    }
};

inline MockSerial Serial;
inline void delay(unsigned long) {}
