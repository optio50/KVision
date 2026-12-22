#ifndef CONSOLEQUIET_H
#define CONSOLEQUIET_H

#include <stddef.h>
#include <string.h>

// A line that is not a failure. Hidden unless KVision was started with --verbose.
// Informational lines, such as hardware decode and the archive picture path, stay.
inline bool routineConsoleNoise(const char *line, size_t length)
{
    if (!line || length == 0)
        return false;
    auto has = [line, length](const char *needle) {
        const size_t n = strlen(needle);
        if (n == 0 || length < n)
            return false;
        for (size_t i = 0; i + n <= length; ++i) {
            if (memcmp(line + i, needle, n) == 0)
                return true;
        }
        return false;
    };
    // The Hikvision SDK prints this while it looks for an IPv6 address.
    // errno 98 means that socket is already taken. The cameras use IPv4.
    if (has("schina GetIPv6ToAdapterInfo"))
        return true;
    // A camera on its own uses the SDK search. That is the normal path.
    if (has("Standalone camera; using SDK recording search"))
        return true;
    // One stream did not deliver the next frame. The tile opens it again.
    if (has("Unable read frame"))
        return true;
    return false;
}

// Send stderr through a filter. Call once, before the camera SDK starts.
void installConsoleQuiet();

#endif
