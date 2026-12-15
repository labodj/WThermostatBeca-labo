#pragma once
#include "Arduino.h"
#include <array>
#include <algorithm>

// The journal reuses the SDK's EEPROM session buffer and field accessors.
struct EEPROMClass {
protected:
    uint32_t _sector = 1;
    uint8_t* _data = nullptr;
    size_t _size = 0;
    bool _dirty = false;
public:
    size_t length() const { return _size; }
    template<class T> void get(size_t i, T& value) const {
        assert(i + sizeof(T) <= _size);
        memcpy(&value, _data + i, sizeof(T));
    }
    template<class T> void put(size_t i, const T& value) {
        const auto* raw = reinterpret_cast<const byte*>(&value);
        for (size_t j = 0; j < sizeof(T); ++j) write(i + j, raw[j]);
    }
    uint8_t read(size_t i) const { assert(i < _size); return _data[i]; }
    void write(size_t i, uint8_t value) {
        assert(i < _size);
        _dirty |= _data[i] != value;
        _data[i] = value;
    }
};

struct NorFlash {
    std::array<uint8_t, 8192> bytes;
    int remaining = -1;
    unsigned erases = 0;
    bool readError = false;
    int readsBeforeError = -1;
    bool step() { return remaining < 0 || (remaining > 0 && remaining--); }
    bool flashRead(unsigned address, void* output, size_t count) {
        assert(address + count <= bytes.size());
        if (readError || readsBeforeError == 0) return false;
        if (readsBeforeError > 0) --readsBeforeError;
        memcpy(output, bytes.data() + address, count);
        return true;
    }
    bool flashWrite(unsigned address, const void* data, size_t count) {
        assert(address + count <= bytes.size());
        auto* src = static_cast<const uint8_t*>(data);
        for (size_t i = 0; i < count; ++i) {
            if (!step()) return false;
            bytes[address + i] &= src[i];
        }
        return true;
    }
    bool flashEraseSector(unsigned sector) {
        assert(sector < 2);
        ++erases;
        for (unsigned i = 0; i < 4096; ++i) {
            if (!step()) return false;
            bytes[sector * 4096 + i] = 0xff;
        }
        return true;
    }
} ESP;
