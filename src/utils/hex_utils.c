/*
 * MyTerminal - 串口终端程序
 * hex_utils.c - HEX工具实现
 */

#include "hex_utils.h"
#include <string.h>
#include <ctype.h>

char *
bytes_to_hex_string(const guint8 *data, gsize len)
{
    if (!data || len == 0) return g_strdup("");
    
    GString *str = g_string_sized_new(len * 3);
    
    for (gsize i = 0; i < len; i++) {
        if (i > 0) g_string_append_c(str, ' ');
        g_string_append_printf(str, "%02X", data[i]);
    }
    
    return g_string_free(str, FALSE);
}

char *
bytes_to_hex_dump(const guint8 *data, gsize len, gsize base_addr)
{
    if (!data || len == 0) return g_strdup("");
    
    GString *str = g_string_sized_new(len * 5);
    
    for (gsize offset = 0; offset < len; offset += 16) {
        /* 地址 */
        g_string_append_printf(str, "%08zX  ", base_addr + offset);
        
        /* HEX部分 */
        for (gsize i = 0; i < 16; i++) {
            if (offset + i < len) {
                g_string_append_printf(str, "%02X ", data[offset + i]);
            } else {
                g_string_append(str, "   ");
            }
            if (i == 7) g_string_append_c(str, ' ');
        }
        
        g_string_append(str, " |");
        
        /* ASCII部分 */
        for (gsize i = 0; i < 16 && offset + i < len; i++) {
            guint8 c = data[offset + i];
            g_string_append_c(str, (c >= 32 && c < 127) ? c : '.');
        }
        
        g_string_append(str, "|\n");
    }
    
    return g_string_free(str, FALSE);
}

guint8 *
hex_string_to_bytes(const char *hex_str, gsize *out_len)
{
    if (!hex_str || !out_len) return NULL;
    
    *out_len = 0;
    
    /* 跳过空白，计算有效HEX字符数 */
    gsize hex_chars = 0;
    for (const char *p = hex_str; *p; p++) {
        if (isxdigit(*p)) hex_chars++;
    }
    
    if (hex_chars == 0 || hex_chars % 2 != 0) return NULL;
    
    gsize byte_len = hex_chars / 2;
    guint8 *result = g_new(guint8, byte_len);
    
    gsize idx = 0;
    guint8 byte = 0;
    gboolean high_nibble = TRUE;
    
    for (const char *p = hex_str; *p && idx < byte_len; p++) {
        if (!isxdigit(*p)) continue;
        
        guint8 nibble;
        if (*p >= '0' && *p <= '9') nibble = *p - '0';
        else if (*p >= 'a' && *p <= 'f') nibble = *p - 'a' + 10;
        else nibble = *p - 'A' + 10;
        
        if (high_nibble) {
            byte = nibble << 4;
            high_nibble = FALSE;
        } else {
            byte |= nibble;
            result[idx++] = byte;
            high_nibble = TRUE;
        }
    }
    
    *out_len = idx;
    return result;
}

gboolean
is_valid_hex_string(const char *hex_str)
{
    if (!hex_str) return FALSE;
    
    gsize hex_chars = 0;
    for (const char *p = hex_str; *p; p++) {
        if (isxdigit(*p)) {
            hex_chars++;
        } else if (!isspace(*p)) {
            return FALSE;
        }
    }
    
    return hex_chars > 0 && hex_chars % 2 == 0;
}
