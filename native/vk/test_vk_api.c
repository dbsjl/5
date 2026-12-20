#include "vk_api.h"
#include <string.h>

int main(void)
{
    char url[RV_VK_URL_CAPACITY];
    if (!rv_vk_build_search_url("кот & dog", "a+b/c", url, sizeof url)) return 1;
    if (strstr(url, "https://api.vk.ru/method/video.search?q=") == 0) return 2;
    if (strstr(url, "%D0%BA%D0%BE%D1%82%20%26%20dog") == 0) return 6;
    if (strstr(url, "filters=vk") == 0) return 3;
    if (strstr(url, "access_token=a%2Bb%2Fc") == 0) return 4;
    if (rv_vk_build_search_url("x", "y", url, 8)) return 4;
    if (rv_vk_build_search_url("", "token", url, sizeof url)) return 5;
    return 0;
}
