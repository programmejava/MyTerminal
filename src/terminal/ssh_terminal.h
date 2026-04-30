/*
 * MyTerminal - 串口终端程序
 * ssh_terminal.h - SSH终端头文件
 */

#ifndef MY_TERMINAL_SSH_TERMINAL_H
#define MY_TERMINAL_SSH_TERMINAL_H

#include "terminal_tab.h"
#include "../ui/dialogs/ssh_dialog.h"
#include <libssh/libssh.h>

G_BEGIN_DECLS

#define SSH_TERMINAL_TYPE (ssh_terminal_get_type())

G_DECLARE_FINAL_TYPE(SSHTerminal, ssh_terminal, SSH, TERMINAL, TerminalTab)

GtkWidget *ssh_terminal_new(const SSHConfig *config);

/* 获取SSH会话句柄 (用于SFTP/端口转发) */
ssh_session ssh_terminal_get_session(SSHTerminal *terminal);

/* 获取SSH配置 (用于SFTP独立连接) */
const SSHConfig *ssh_terminal_get_config(SSHTerminal *terminal);

G_END_DECLS

#endif /* MY_TERMINAL_SSH_TERMINAL_H */

