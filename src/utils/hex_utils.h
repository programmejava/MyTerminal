/*
 * MyTerminal - 串口终端程序
 * hex_utils.h - HEX工具头文件
 */

#ifndef MY_TERMINAL_HEX_UTILS_H
#define MY_TERMINAL_HEX_UTILS_H

#include <glib.h>

G_BEGIN_DECLS

/* 字节数组转HEX字符串 */
char *bytes_to_hex_string(const guint8 *data, gsize len);

/* 带地址的HEX显示格式 */
char *bytes_to_hex_dump(const guint8 *data, gsize len, gsize base_addr);

/* HEX字符串转字节数组 */
guint8 *hex_string_to_bytes(const char *hex_str, gsize *out_len);

/* 验证HEX字符串是否有效 */
gboolean is_valid_hex_string(const char *hex_str);

G_END_DECLS

#endif /* MY_TERMINAL_HEX_UTILS_H */
