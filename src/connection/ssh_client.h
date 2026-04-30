/*
 * MyTerminal - 串口终端程序
 * ssh_client.h - SSH客户端封装头文件
 */

#ifndef MY_TERMINAL_SSH_CLIENT_H
#define MY_TERMINAL_SSH_CLIENT_H

#include <glib.h>
#include <libssh/libssh.h>
#include "../ui/dialogs/ssh_dialog.h"

G_BEGIN_DECLS

typedef struct _SSHClient SSHClient;

SSHClient *ssh_client_new(void);
void ssh_client_free(SSHClient *client);

gboolean ssh_client_connect(SSHClient *client, const SSHConfig *config, GError **error);
void ssh_client_disconnect(SSHClient *client);
gboolean ssh_client_is_connected(SSHClient *client);

gssize ssh_client_read(SSHClient *client, guint8 *buffer, gsize size);
gssize ssh_client_write(SSHClient *client, const guint8 *buffer, gsize size);

/* 获取原始SSH会话句柄 */
ssh_session ssh_client_get_session(SSHClient *client);

G_END_DECLS

#endif /* MY_TERMINAL_SSH_CLIENT_H */
