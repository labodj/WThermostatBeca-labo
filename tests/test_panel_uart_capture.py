"""Check the optional on-device UART capture window under native sanitizers."""
import unittest

from native_support import BECA, NativeTests


class PanelUartCaptureTests(unittest.TestCase):
    compile_run = NativeTests.compile_run

    def test_order_and_offsets_across_ring_and_counter_boundaries(self):
        text = BECA.read_text()
        start = text.index("    template <size_t N>\n    struct CaptureWindow")
        end = text.index("    CaptureWindow<1024> captureRx;", start)
        source = r"""
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <string>
struct WCheckedPrint {
    std::string hex;
    void write(const uint8_t* data, size_t size) {
        hex.append(reinterpret_cast<const char*>(data), size);
    }
};
""" + text[start:end] + r"""
template <size_t N> void checkWindow() {
    CaptureWindow<N> ring;
    WCheckedPrint page;
    ring.render(&page);
    assert(page.hex.empty());

    // Model a running collector approaching the 32-bit byte-count boundary.
    ring.count = UINT64_C(0xffffffff) - N;
    std::string expected;
    const char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < 10000; ++i) {
        const uint8_t value = static_cast<uint8_t>(i);
        ring.append(value);
        expected += digits[value >> 4];
        expected += digits[value & 15];
        // Fill the entire window before reading the simulated prior history.
        if (i + 1 >= N && i % 37 == 0) {
            page.hex.clear();
            ring.render(&page);
            assert(page.hex == expected.substr(expected.size() - 2 * N));
        }
    }
    assert(ring.count == UINT64_C(0xffffffff) - N + 10000);
}
int main() { checkWindow<512>(); checkWindow<1024>(); }
"""
        self.compile_run(source, "panel_uart_capture")
