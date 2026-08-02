/*
 * MyTerminal - 串口终端程序
 * secret_utils.h - 密码安全存储工具
 *
 * 使用机器特定密钥 (AES-256-GCM) 加密敏感数据，
 * 避免明文保存在配置文件中。
 */

#ifndef MY_TERMINAL_SECRET_UTILS_H
#define MY_TERMINAL_SECRET_UTILS_H

#include <glib.h>

G_BEGIN_DECLS

/* 加密字符串。返回新分配的字符串，用后需 g_free。
 * 格式: MTENC:v1:<base64(iv)>:<base64(cipher+tag)>
 * 失败返回 NULL。 */
char *secret_encrypt_string(const char *plaintext);

/* 解密字符串。返回新分配的明文字符串，用后需 g_free。
 * 无法识别/解密失败返回 NULL。 */
char *secret_decrypt_string(const char *encrypted);

/* 判断字符串是否为加密格式 */
gboolean secret_is_encrypted(const char *str);

G_END_DECLS

#endif /* MY_TERMINAL_SECRET_UTILS_H */
