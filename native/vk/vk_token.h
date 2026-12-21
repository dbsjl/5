#ifndef RV_VK_TOKEN_H
#define RV_VK_TOKEN_H
#include <stddef.h>
/* Reads a user-owned token from a local text file. The file is never created
 * by this routine and the token is never logged. Returns 1 on success. */
int rv_vk_load_token_file(const char *path, char *token, size_t capacity);
#endif
