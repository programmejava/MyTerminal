/*
 * MyTerminal - 串口终端程序
 * ssh_client.c - SSH客户端封装实现
 */

#include "ssh_client.h"
#include "../i18n.h"
#include <libssh/libssh.h>
#include <string.h>
#include <stdio.h>

struct _SSHClient {
    ssh_session session;
    ssh_channel channel;
    gboolean connected;
};

SSHClient *
ssh_client_new(void)
{
    SSHClient *client = g_new0(SSHClient, 1);
    client->session = ssh_new();
    client->channel = NULL;
    client->connected = FALSE;
    return client;
}

void
ssh_client_free(SSHClient *client)
{
    if (client) {
        ssh_client_disconnect(client);
        if (client->session) {
            ssh_free(client->session);
        }
        g_free(client);
    }
}

gboolean
ssh_client_connect(SSHClient *client, const SSHConfig *config, GError **error)
{
    if (!client || !client->session || !config) return FALSE;
    
    ssh_client_disconnect(client);
    
    /* 设置选项 */
    ssh_options_set(client->session, SSH_OPTIONS_HOST, config->hostname);
    if (config->port > 0) {
        int port = config->port;
        ssh_options_set(client->session, SSH_OPTIONS_PORT, &port);
    }
    if (config->username) {
        ssh_options_set(client->session, SSH_OPTIONS_USER, config->username);
    }
    if (config->timeout_ms > 0) {
        long timeout = config->timeout_ms / 1000; /* 秒 */
        ssh_options_set(client->session, SSH_OPTIONS_TIMEOUT, &timeout);
    }
    
    /* 连接 */
    int rc = ssh_connect(client->session);
    if (rc != SSH_OK) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_CONNECTION_REFUSED,
                    "%s: %s", _("Connection failed"), ssh_get_error(client->session));
        return FALSE;
    }
    
    /* 认证 */
    rc = SSH_AUTH_DENIED;
    if (config->auth_type == 0) { /* 密码认证 */
        if (config->password) {
            rc = ssh_userauth_password(client->session, NULL, config->password);
        } else {
             /* 尝试空密码或仅连接? 通常需要密码 */
             rc = ssh_userauth_none(client->session, NULL);
        }
    } else { /* 私钥认证 */
        if (config->private_key_path && strlen(config->private_key_path) > 0) {
            /* TODO: 手动加载私钥，libssh比较复杂，使用了ssh_userauth_publickey_auto作为简化 */
             /* 如果指定了路径，可能需要使用 ssh_pki_import_privkey_file */
             ssh_key pkey = NULL;
             rc = ssh_pki_import_privkey_file(config->private_key_path, config->passphrase, NULL, NULL, &pkey);
             if (rc == SSH_OK) {
                 rc = ssh_userauth_publickey(client->session, NULL, pkey);
                 ssh_key_free(pkey);
             }
        } else {
            rc = ssh_userauth_publickey_auto(client->session, NULL, config->passphrase);
        }
    }
    
    if (rc != SSH_AUTH_SUCCESS) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED,
                    "%s: %s", _("Authentication failed"), ssh_get_error(client->session));
        ssh_disconnect(client->session);
        return FALSE;
    }
    
    /* 打开通道 */
    client->channel = ssh_channel_new(client->session);
    if (!client->channel) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "%s", _("Unable to create channel"));
        ssh_disconnect(client->session);
        return FALSE;
    }
    
    rc = ssh_channel_open_session(client->channel);
    if (rc != SSH_OK) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "%s", _("Unable to open session channel"));
        ssh_channel_free(client->channel);
        client->channel = NULL;
        ssh_disconnect(client->session);
        return FALSE;
    }
    
    /* 请求PTY */
    rc = ssh_channel_request_pty(client->channel);
    if (rc != SSH_OK) {
        g_warning("PTY request failed: %s", ssh_get_error(client->session));
        /* PTY失败不一定是致命错误，继续尝试 */
    }
    
    /* 请求Shell (必须在阻塞模式下) */
    rc = ssh_channel_request_shell(client->channel);
    if (rc != SSH_OK) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "%s: %s", _("Unable to request shell"), ssh_get_error(client->session));
        ssh_channel_close(client->channel);
        ssh_channel_free(client->channel);
        client->channel = NULL;
        ssh_disconnect(client->session);
        return FALSE;
    }
    
    /* Shell请求成功后，设置非阻塞模式用于后续读写 */
    ssh_set_blocking(client->session, 0);
    
    client->connected = TRUE;
    return TRUE;
}

void
ssh_client_disconnect(SSHClient *client)
{
    if (client) {
        if (client->channel) {
            ssh_channel_send_eof(client->channel);
            ssh_channel_close(client->channel);
            ssh_channel_free(client->channel);
            client->channel = NULL;
        }
        if (client->session && ssh_is_connected(client->session)) {
            ssh_disconnect(client->session);
        }
        client->connected = FALSE;
    }
}

gboolean
ssh_client_is_connected(SSHClient *client)
{
    return client && client->connected && 
           client->session && ssh_is_connected(client->session) &&
           client->channel && ssh_channel_is_open(client->channel);
}

gssize
ssh_client_read(SSHClient *client, guint8 *buffer, gsize size)
{
    if (!ssh_client_is_connected(client)) return -1;
    
    int nbytes = ssh_channel_read_nonblocking(client->channel, buffer, size, 0);
    
    if (nbytes < 0) {
        /* 错误或EOF */
        return -1;
    }
    
    return nbytes;
}

gssize
ssh_client_write(SSHClient *client, const guint8 *buffer, gsize size)
{
    if (!ssh_client_is_connected(client)) return -1;
    
    int nbytes = ssh_channel_write(client->channel, buffer, size);
    
    return nbytes;
}

ssh_session
ssh_client_get_session(SSHClient *client)
{
    if (!client) return NULL;
    return client->session;
}
