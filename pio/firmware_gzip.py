"""Reproducible gzip streams for ESP8266 eboot and HTTP Content-Encoding."""
try:
    from zopfli.gzip import compress
except ImportError:
    import gzip

    def compress(data):
        return gzip.compress(data, compresslevel=9, mtime=0)
