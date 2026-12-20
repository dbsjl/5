#include "vk_api.h"

#include <stdio.h>
#include <string.h>

static int append_encoded(char *out, size_t cap, size_t *used,
                          const unsigned char *src)
{
    static const char hex[] = "0123456789ABCDEF";
    for (; *src; ++src) {
        unsigned char c = *src;
        int unreserved = (c >= 'a' && c <= 'z')
            || (c >= 'A' && c <= 'Z')
            || (c >= '0' && c <= '9')
            || c == '-' || c == '_' || c == '.' || c == '~';
        size_t need = unreserved ? 1u : 3u;
        if (*used + need + 1u > cap) return 0;
        if (unreserved) out[(*used)++] = (char)c;
        else {
            out[(*used)++] = '%';
            out[(*used)++] = hex[c >> 4];
            out[(*used)++] = hex[c & 15u];
        }
    }
    out[*used] = '\0';
    return 1;
}

int rv_vk_build_search_url(const char *query, const char *access_token,
                           char *url, size_t url_size)
{
    static const char prefix[] = "https://api.vk.com/method/video.search?q=";
    static const char middle[] = "&count=20&sort=2&adult=0&filters=vk&access_token=";
    static const char suffix[] = "&v=" RV_VK_API_VERSION;
    size_t used = 0;
    if (!query || !access_token || !url || url_size == 0
        || query[0] == '\0' || access_token[0] == '\0') return 0;
    url[0] = '\0';
    if (sizeof(prefix) - 1u >= url_size) return 0;
    memcpy(url, prefix, sizeof(prefix) - 1u);
    used = sizeof(prefix) - 1u;
    if (!append_encoded(url, url_size, &used, (const unsigned char *)query))
        return 0;
    if (used + sizeof(middle) - 1u >= url_size) return 0;
    memcpy(url + used, middle, sizeof(middle) - 1u);
    used += sizeof(middle) - 1u;
    url[used] = '\0';
    if (!append_encoded(url, url_size, &used,
                        (const unsigned char *)access_token)) return 0;
    if (used + sizeof(suffix) > url_size) return 0;
    memcpy(url + used, suffix, sizeof(suffix));
    return 1;
}
