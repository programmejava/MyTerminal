/*
 * MyTerminal - 串口终端程序
 * ssh_dialog.h - SSH连接对话框头文件
 */

#ifndef MY_TERMINAL_SSH_DIALOG_H
#define MY_TERMINAL_SSH_DIALOG_H

#include <gtk/gtk.h>

G_BEGIN_DECLS

/* SSH配置结构体 */
typedef struct {
    char *hostname;
    int port;
    char *username;
    int auth_type;       /* 0=Password, 1=PrivateKey */
    char *password;
    char *private_key_path;
    char *passphrase;
    char *term_type;
    int timeout_ms;
    int keepalive_interval;
} SSHConfig;

void show_ssh_dialog(GtkWindow *parent);
SSHConfig *ssh_config_new(void);
SSHConfig *ssh_config_copy(const SSHConfig *src);
void ssh_config_free(SSHConfig *config);

G_END_DECLS

#endif /* MY_TERMINAL_SSH_DIALOG_H */
