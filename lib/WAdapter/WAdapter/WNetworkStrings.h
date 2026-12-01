#ifndef W_NETWORK_STRINGS_H
#define W_NETWORK_STRINGS_H

#include "WSettings.h"

// Keep legacy fields, BSSID and Wi-Fi password storage at their original offsets.
class WNetworkStrings {
public:
    static unsigned limit(unsigned field) { return field < 2 ? 32U : 64U; }
    static unsigned legacyLength(unsigned field) { return field < 2 ? 16U : 32U; }

    bool available() const { return ready; }
    bool canRetry() const { return retryable; }

    const char* get(unsigned field, const char* legacy) const {
        if (field >= 4 || !ready) return "";
        return extended[field].length() ? extended[field].c_str() : legacy;
    }

    using FieldValues = const char* [4];  // Device ID, MQTT user, MQTT password, base topic.

    bool loadAndMigrate(const FieldValues& prefixes, const FieldValues* previous) {
        byte record[recordSize]{};
        ready = false;
        settingsFlash.begin(EEPROM_SIZE);
        if (settingsFlash.length() != EEPROM_SIZE) { settingsFlash.end(); return false; }
        for (unsigned i = 0; i < recordSize; ++i) record[i] = settingsFlash.read(static_cast<int>(address + i));
        uint32_t stored = 0;
        for (unsigned i = 0; i < 4; ++i) stored |= static_cast<uint32_t>(record[4 + i]) << (8 * i);
        if (record[0] != 0x4E || record[1] != 0x53 || record[2] != 1 || stored != checksum(record))
            memset(record, 0, sizeof(record));
        const char* values[4];
        bool migrate = false;
        unsigned position = 8;
        for (unsigned field = 0; field < 4; ++field) {
            char* value = reinterpret_cast<char*>(record + position);
            const unsigned width = limit(field) + 1;
            const unsigned prefixWidth = legacyLength(field);
            const size_t length = previous ? strnlen((*previous)[field], width) : 0;
            if (length == width) { retryable = false; settingsFlash.end(); return false; }
            if (length > prefixWidth) {
                memcpy(value, (*previous)[field], length);
                memset(value + length, 0, width - length);  // Terminator and legacy checksum padding.
                migrate = true;
            } else {
                const char* end = static_cast<const char*>(memchr(value, 0, width));
                if (!end || static_cast<unsigned>(end - value) <= prefixWidth ||
                    strnlen(prefixes[field], prefixWidth + 1) != prefixWidth ||
                    memcmp(value, prefixes[field], prefixWidth) != 0)
                    memset(value, 0, width);
            }
            values[field] = value;
            position += width;
        }
        // Preserve old-layout values before allocating their runtime copies.
        // A later retry can then reload them after the legacy settings object has gone.
        const bool saved = !migrate || writeRecord(record, true, false);
        if (!saved) settingsFlash.begin(EEPROM_SIZE);
        settingsFlash.end();
        retryable = saved;

        String pending[4];
        for (unsigned field = 0; field < 4; ++field) {
            if (extended[field] == values[field]) continue;
            String value(values[field]);
            if (value.length() != strlen(values[field])) return false;
            pending[field] = std::move(value);
        }
        for (unsigned field = 0; field < 4; ++field)
            if (extended[field] != values[field]) extended[field] = std::move(pending[field]);
        ready = true;
        return saved;
    }

    static bool save(const String (&values)[4], bool staged = false) {
        byte record[recordSize]{};
        unsigned position = 8;
        bool needed = false;
        for (unsigned field = 0; field < 4; ++field) {
            const unsigned length = values[field].length();
            if (length > limit(field) || strlen(values[field].c_str()) != length) return false;
            if (length > legacyLength(field)) {
                memcpy(record + position, values[field].c_str(), length);
                needed = true;
            }
            position += limit(field) + 1;
        }
        if (!staged) settingsFlash.begin(EEPROM_SIZE);
        if (settingsFlash.length() != EEPROM_SIZE) { if (!staged) settingsFlash.end(); return false; }
        const bool saved = writeRecord(record, needed, staged);
        if (!staged) {
            if (!saved) settingsFlash.begin(EEPROM_SIZE);
            settingsFlash.end();
        }
        return saved;
    }

private:
    static constexpr unsigned address = 640;
    static constexpr unsigned recordSize = 204;
    static_assert(address + recordSize <= EEPROM_SIZE, "Network strings exceed EEPROM");
    String extended[4];
    bool ready = true, retryable = true;

    static bool writeRecord(byte (&record)[recordSize], bool needed, bool staged) {
        if (needed) {
            record[0] = 0x4E; record[1] = 0x53; record[2] = 1;
            const uint32_t hash = checksum(record);
            for (unsigned i = 0; i < 4; ++i) record[4 + i] = static_cast<byte>(hash >> (8 * i));
        } else memset(record, 0xFF, sizeof(record));
        bool changed = false;
        for (unsigned i = 0; i < recordSize; ++i) changed |= settingsFlash.read(static_cast<int>(address + i)) != record[i];
        if (changed)
            for (unsigned i = 0; i < recordSize; ++i) settingsFlash.write(static_cast<int>(address + i), record[i]);
        return staged || !changed || settingsFlash.commit();
    }

    static uint32_t checksum(const byte* record) {
        uint32_t hash = 2166136261UL;
        for (unsigned i = 8; i < recordSize; ++i) hash = (hash ^ record[i]) * 16777619UL;
        return hash;
    }

};

#endif
