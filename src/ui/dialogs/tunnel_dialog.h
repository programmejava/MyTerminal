/*
 * MyTerminal - 串口终端程序
 * tunnel_dialog.h - SSH隧道配置对话框
 */

#ifndef TUNNEL_DIALOG_H
#define TUNNEL_DIALOG_H

#include <gtk/gtk.h>
#include "../../connection/ssh_tunnel.h"

G_BEGIN_DECLS

/* 显示隧道配置对话框 */
void show_tunnel_dialog(GtkWindow *parent, ssh_session session);

/* 显示添加隧道对话框 */
SshTunnelConfig *show_add_tunnel_dialog(GtkWindow *parent);

G_END_DECLS

#endif /* TUNNEL_DIALOG_H */
