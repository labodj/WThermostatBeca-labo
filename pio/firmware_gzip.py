"""Reproducible gzip streams for ESP8266 eboot and HTTP Content-Encoding."""
import zlib

try:
    from zopfli.gzip import compress
except ImportError:
    import gzip

    def compress(data):
        return gzip.compress(data, compresslevel=9, mtime=0)


def read_firmware_gzip(path, image):
    try:
        packed = path.read_bytes()
    except FileNotFoundError:
        packed = compress(image)
    # eboot reads the final ISIZE and inflates one member. Reject extra members and padding.
    stream = zlib.decompressobj(wbits=31)
    try:
        decoded = stream.decompress(packed, len(image) + 1)
    except zlib.error as exc:
        raise ValueError(f"{path.name}: invalid firmware gzip") from exc
    if not stream.eof or stream.unused_data or decoded != image:
        raise ValueError(f"{path.name}: gzip does not contain exactly the expected firmware")
    return packed
