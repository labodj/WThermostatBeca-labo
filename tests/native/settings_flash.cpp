#include "flash_mock.h"
#include "lib/WAdapter/WAdapter/WSettingsFlash.h"

using Image = std::array<uint8_t, 1024>;

static Image readBoot() {
    WSettingsFlash store(0);
    store.begin(1024);
    assert(store.length() == 1024);
    Image image;
    for (unsigned i = 0; i < image.size(); ++i) image[i] = store.read(i);
    assert(store.commit());
    store.end();
    return image;
}

static bool save(const Image& image) {
    WSettingsFlash store(0);
    store.begin(image.size());
    for (unsigned i = 0; i < image.size(); ++i) store.write(i, image[i]);
    bool ok = store.commit();
    store.end();
    return ok;
}

// A damaged source after mount must never cause us to erase the last
// readable snapshot. Include legacy migration and both journal slots.
static void verifySourceFaults(unsigned active, bool journal) {
    const auto baseline = ESP.bytes;
    for (unsigned offset : {0U, 1023U, 1024U, 1028U, 1032U}) {
        ESP.bytes = baseline;
        WSettingsFlash store(0);
        store.begin(1024);
        store.write(7, store.read(7) ^ 1);
        ESP.bytes[active * 4096 + offset] ^= 1;
        const auto damaged = ESP.bytes;
        const unsigned erases = ESP.erases;
        assert(!store.commit() && ESP.erases == erases && ESP.bytes == damaged);
        store.end();
        store.begin(1024);
        assert(!store.length() && !store.commit());
        store.end();
    }

    ESP.bytes = baseline;
    WSettingsFlash same(0);
    same.begin(1024);
    const unsigned erases = ESP.erases;
    same.write(4, same.read(4) ^ 3);
    same.write(4, same.read(4) ^ 3);
    assert(same.commit() && ESP.erases == erases && ESP.bytes == baseline);
    same.end();
    assert(!journal || ESP.bytes[active * 4096 + 1024] != 0xff);
}

int main() {
    ESP.bytes.fill(0xff);
    Image old, next, previous;
    for (unsigned i = 0; i < old.size(); ++i) old[i] = static_cast<uint8_t>(i);
    std::copy(old.begin(), old.end(), ESP.bytes.begin() + 4096);
    verifySourceFaults(1, false);
    // First migration, first replacement of legacy storage, then slot reuse.
    for (unsigned round = 0; round < 3; ++round) {
        for (unsigned i = 0; i < next.size(); ++i) next[i] = old[i] ^ (0xab + round);
        const auto baseline = ESP.bytes;
        constexpr int operations = 4096 + 1024 + 12;
        for (int cut = 0; cut <= operations; ++cut) {
            ESP.bytes = baseline;
            ESP.remaining = cut;
            bool ok = save(next);
            ESP.remaining = -1;
            unsigned erases = ESP.erases;
            Image recovered = readBoot();
            assert(recovered == old || recovered == next);
            if (ok) assert(recovered == next);
            assert(ESP.erases == erases);
        }
        unsigned erases = ESP.erases;
        assert(save(next) && ESP.erases == erases);
        verifySourceFaults(round % 2, true);
        previous = old;
        old = next;
    }
    // Latest image is in sector 0. Fall back on a damaged payload.
    ESP.bytes[100] ^= 1;
    assert(readBoot() == previous);
    // Generation zero is the successor to UINT32_MAX.
    uint32_t sequence = UINT32_MAX;
    memcpy(ESP.bytes.data()+4096+1028, &sequence, 4);
    uint32_t crc = crc32(previous.data(), previous.size(), crc32(&sequence, sizeof(sequence)));
    memcpy(ESP.bytes.data()+4096+1032, &crc, 4);
    assert(save(next) && readBoot() == next);
    WSettingsFlash mounted(0);
    mounted.begin(1024);
    mounted.end();
    ESP.bytes[20] ^= 1;
    mounted.begin(1024);
    assert(!mounted.length() && !mounted.commit());
    mounted.end();
    const auto before = ESP.bytes;
    WSettingsFlash unreadable(0);
    ESP.readError = true;
    unreadable.begin(1024);
    ESP.readError = false;
    unreadable.begin(1024);
    assert(!unreadable.length() && !unreadable.commit() && before == ESP.bytes);
    unreadable.end();

    // Fail each source and destination read. A failed source check must
    // leave the spare sector intact. Only the last read can follow publication.
    ESP.bytes.fill(0xff);
    assert(save(previous));
    const auto oneRecord = ESP.bytes;
    constexpr int payloadReads = 1024 / 64;
    constexpr int beforeErase = 1 + payloadReads;
    constexpr int afterPublication = beforeErase + payloadReads;
    for (int read = 0; read <= afterPublication; ++read) {
        ESP.bytes = oneRecord;
        WSettingsFlash store(0);
        store.begin(next.size());
        for (size_t i = 0; i < next.size(); ++i) store.write(i, next[i]);
        const unsigned erases = ESP.erases;
        ESP.readsBeforeError = read;
        assert(!store.commit());
        ESP.readsBeforeError = -1;
        store.end();
        store.begin(next.size());
        if (read < beforeErase || read == afterPublication) assert(!store.length() && !store.commit());
        else assert(store.length() == next.size());
        store.end();
        assert(readBoot() == (read == afterPublication ? next : previous));
        assert(ESP.erases == erases + (read >= beforeErase));
    }

    // Flip each individual payload, tag, sequence and CRC bit in either slot.
    // With both records damaged and no legacy image, never publish defaults.
    const unsigned erases = ESP.erases;
    for (unsigned slot : {0U, 1U}) {
        for (size_t bit = 0; bit < (next.size() + 12) * 8; ++bit) {
            auto& target = ESP.bytes[slot * 4096 + bit / 8];
            target ^= 1U << (bit % 8);
            assert(readBoot() == (slot ? previous : next));
            target ^= 1U << (bit % 8);
        }
    }
    ESP.bytes[0] ^= 1;
    ESP.bytes[4096] ^= 1;
    WSettingsFlash damaged(0);
    damaged.begin(next.size());
    assert(!damaged.length() && !damaged.commit() && ESP.erases == erases);
    damaged.end();

    // Cross both 32-bit boundaries with the newer record in either physical slot.
    for (uint32_t older : {0x7fffffffU, UINT32_MAX}) {
        for (unsigned newerSlot : {0U, 1U}) {
            ESP.bytes.fill(0xff);
            assert(save(previous) && save(next)); // sector 0 then sector 1
            for (unsigned slot = 0; slot < 2; ++slot) {
                const uint32_t gen = older + (slot == newerSlot ? 1U : 0U);
                auto* record = ESP.bytes.data() + slot * 4096;
                const uint32_t sum = crc32(record, 1024, crc32(&gen, sizeof(gen)));
                memcpy(record + 1028, &gen, sizeof(gen));
                memcpy(record + 1032, &sum, sizeof(sum));
            }
            const unsigned erases = ESP.erases;
            assert(readBoot() == (newerSlot ? next : previous));
            ESP.bytes[newerSlot * 4096 + 20] ^= 1;
            assert(readBoot() == (newerSlot ? previous : next));
            assert(ESP.erases == erases);
        }
    }

    // Leave every torn erase/write in place for the next boot and save.
    ESP.bytes.fill(0xff);
    Image committed = readBoot();
    uint32_t random = 12;
    for (unsigned day = 0; day < 3653; ++day) {
        Image proposed = committed;
        random = random * 1664525U + 1013904223U;
        proposed[(random >> 16) % proposed.size()] ^= 0x80;
        ESP.remaining = day % 7 == 6 ? -1 : static_cast<int>(random % (4096 + 1024 + 12));
        const bool saved = save(proposed);
        ESP.remaining = -1;
        unsigned erases = ESP.erases;
        const Image recovered = readBoot();
        assert(recovered == proposed || (!saved && recovered == committed));
        committed = recovered;
        assert(save(committed) && ESP.erases == erases);
    }
}
