/*
 * MyTerminal - 串口终端程序
 * net_terminal.h - 网络终端类定义
 */

#ifndef MY_TERMINAL_NET_TERMINAL_H
#define MY_TERMINAL_NET_TERMINAL_H

#include <gtk/gtk.h>
#include "terminal_tab.h"
#include "../ui/dialogs/netserial_dialog.h"

G_BEGIN_DECLS

#define NET_TERMINAL_TYPE (net_terminal_get_type())

G_DECLARE_FINAL_TYPE(NetTerminal, net_terminal, NET, TERMINAL, TerminalTab)

GtkWidget *net_terminal_new(const NetSerialConfig *config);

G_END_DECLS

#endif /* MY_TERMINAL_NET_TERMINAL_H */
