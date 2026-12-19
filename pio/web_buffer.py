"""Use fixed scratch space in the pinned ESP8266 web library, on a build copy only."""
from hashlib import sha256
from pathlib import Path

Import("env")


def use_local_web_buffer(build, node):
    source = Path(node.srcnode().get_abspath()).read_text(encoding="utf-8")
    # ESPAsyncWebServer 136daa4. If the second malloc fails, two callers lose
    # their 33-byte output. Remove this workaround when upstream fixes ownership.
    if sha256(source.encode()).hexdigest() != "6a03814571f89fac120b5803710c0721641d43d37a496e4bc3ccf6db9e9621e2":
        raise ValueError("ESPAsyncWebServer changed: review the temporary buffer in WebAuthentication.cpp")
    start = source.index("  uint8_t *_buf = (uint8_t *)malloc(16);")
    end = source.index("  MD5Init(", start)
    local = "  alignas(uint32_t) uint8_t _buf[16] = {};\n\n"
    result = source[:start] + local + source[end:].replace("\n  free(_buf);\n", "", 1)

    dest = Path(build.subst("$BUILD_DIR")) / "generated" / "WebAuthentication.cpp"
    dest.parent.mkdir(parents=True, exist_ok=True)
    if not dest.exists() or dest.read_text(encoding="utf-8") != result:
        dest.write_text(result, encoding="utf-8")
    return build.File(str(dest))


env.AddBuildMiddleware(use_local_web_buffer, "*ESPAsyncWebServer/src/WebAuthentication.cpp")
