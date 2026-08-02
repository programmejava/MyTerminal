/*
 * MyTerminal - 串口终端程序
 * secret_utils.c - 密码安全存储工具实现
 *
 * 使用机器特定密钥 (AES-256-GCM) 加密敏感数据。
 * 密钥由 /etc/machine-id 派生，配置文件即使被读取，
 * 在没有相同机器密钥的情况下也无法还原明文。
 */

#include "secret_utils.h"

#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/sha.h>

#include <string.h>

#define SECRET_PREFIX "MTENC:v1:"
#define SECRET_KEY_LEN 32
#define SECRET_IV_LEN 12
#define SECRET_TAG_LEN 16

/* 从机器标识派生 32 字节密钥 */
static gboolean
derive_machine_key(unsigned char key[SECRET_KEY_LEN])
{
    const char *machine_id = NULL;
    char *content = NULL;

    if (g_file_get_contents("/etc/machine-id", &content, NULL, NULL) &&
        content && *content) {
        machine_id = content;
    }

    if (!machine_id) {
        /* 回退：使用 HOME 路径作为部分熵源（不理想但可用） */
        const char *home = g_get_home_dir();
        machine_id = home ? home : "myterminal-default";
    }

    /* 使用 PBKDF2-HMAC-SHA256 派生密钥 */
    if (PKCS5_PBKDF2_HMAC(machine_id, (int)strlen(machine_id),
                          (const unsigned char *)"myterminal-salt", 16,
                          10000, EVP_sha256(), SECRET_KEY_LEN, key) != 1) {
        g_free(content);
        return FALSE;
    }

    g_free(content);
    return TRUE;
}

static char *
base64_encode(const unsigned char *data, size_t len)
{
    return g_base64_encode(data, len);
}

static gboolean
base64_decode(const char *str, unsigned char **out, size_t *out_len)
{
    gsize len = 0;
    guchar *decoded = g_base64_decode(str, &len);
    if (!decoded || len == 0) {
        g_free(decoded);
        return FALSE;
    }
    *out = decoded;
    *out_len = len;
    return TRUE;
}

char *
secret_encrypt_string(const char *plaintext)
{
    if (!plaintext || !*plaintext) return NULL;

    unsigned char key[SECRET_KEY_LEN];
    unsigned char iv[SECRET_IV_LEN];
    EVP_CIPHER_CTX *ctx = NULL;
    unsigned char *ciphertext = NULL;
    int outlen = 0, finallen = 0;
    char *iv_b64 = NULL, *result = NULL;

    if (!derive_machine_key(key)) return NULL;
    if (RAND_bytes(iv, SECRET_IV_LEN) != 1) return NULL;

    ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return NULL;

    ciphertext = g_malloc0(strlen(plaintext) + EVP_MAX_BLOCK_LENGTH);

    if (EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), NULL, NULL, NULL) != 1) goto done;
    if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, SECRET_IV_LEN, NULL) != 1) goto done;
    if (EVP_EncryptInit_ex(ctx, NULL, NULL, key, iv) != 1) goto done;
    if (EVP_EncryptUpdate(ctx, ciphertext, &outlen,
                          (const unsigned char *)plaintext, (int)strlen(plaintext)) != 1) goto done;
    if (EVP_EncryptFinal_ex(ctx, ciphertext + outlen, &finallen) != 1) goto done;
    outlen += finallen;

    /* 附加 GCM tag */
    unsigned char tag[SECRET_TAG_LEN];
    if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, SECRET_TAG_LEN, tag) != 1) goto done;

    /* 组装 iv:密文+tag 再 base64 */
    GByteArray *blob = g_byte_array_sized_new(SECRET_IV_LEN + outlen + SECRET_TAG_LEN);
    g_byte_array_append(blob, iv, SECRET_IV_LEN);
    g_byte_array_append(blob, ciphertext, outlen);
    g_byte_array_append(blob, tag, SECRET_TAG_LEN);

    iv_b64 = base64_encode(blob->data, blob->len);
    result = g_strdup_printf(SECRET_PREFIX "%s", iv_b64);

    g_byte_array_free(blob, TRUE);

done:
    EVP_CIPHER_CTX_free(ctx);
    g_free(ciphertext);
    g_free(iv_b64);
    return result;
}

char *
secret_decrypt_string(const char *encrypted)
{
    if (!encrypted || !secret_is_encrypted(encrypted)) return NULL;

    const char *payload = encrypted + strlen(SECRET_PREFIX);

    unsigned char key[SECRET_KEY_LEN];
    unsigned char *blob = NULL;
    size_t blob_len = 0;
    EVP_CIPHER_CTX *ctx = NULL;
    unsigned char *plaintext = NULL;
    int outlen = 0, finallen = 0;
    gboolean ok = FALSE;
    char *result = NULL;

    if (!derive_machine_key(key)) return NULL;
    if (!base64_decode(payload, &blob, &blob_len)) return NULL;
    if (blob_len < SECRET_IV_LEN + SECRET_TAG_LEN) goto done;

    const unsigned char *iv = blob;
    size_t ct_len = blob_len - SECRET_IV_LEN - SECRET_TAG_LEN;
    const unsigned char *ciphertext = blob + SECRET_IV_LEN;
    const unsigned char *tag = blob + SECRET_IV_LEN + ct_len;

    plaintext = g_malloc0(ct_len + EVP_MAX_BLOCK_LENGTH);

    ctx = EVP_CIPHER_CTX_new();
    if (!ctx) goto done;

    if (EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), NULL, NULL, NULL) != 1) goto done;
    if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, SECRET_IV_LEN, NULL) != 1) goto done;
    if (EVP_DecryptInit_ex(ctx, NULL, NULL, key, iv) != 1) goto done;
    if (EVP_DecryptUpdate(ctx, plaintext, &outlen, ciphertext, (int)ct_len) != 1) goto done;
    if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, SECRET_TAG_LEN, (void *)tag) != 1) goto done;
    if (EVP_DecryptFinal_ex(ctx, plaintext + outlen, &finallen) != 1) goto done;

    outlen += finallen;
    result = g_strndup((const char *)plaintext, outlen);
    ok = TRUE;

done:
    if (ctx) EVP_CIPHER_CTX_free(ctx);
    g_free(plaintext);
    g_free(blob);
    return ok ? result : NULL;
}

gboolean
secret_is_encrypted(const char *str)
{
    return str && g_str_has_prefix(str, SECRET_PREFIX);
}
