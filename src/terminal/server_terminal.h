/*
 * MyTerminal - 串口终端程序
 * server_terminal.h - 串口转发服务器终端类
 */

#ifndef MY_TERMINAL_SERVER_TERMINAL_H
#define MY_TERMINAL_SERVER_TERMINAL_H

#include <gtk/gtk.h>
#include "terminal_tab.h"
#include "../ui/dialogs/forward_dialog.h"

G_BEGIN_DECLS

#define SERVER_TERMINAL_TYPE (server_terminal_get_type())

G_DECLARE_FINAL_TYPE(ServerTerminal, server_terminal, SERVER, TERMINAL, TerminalTab)

GtkWidget *server_terminal_new(const ForwardConfig *config);

G_END_DECLS

#endif /* MY_TERMINAL_SERVER_TERMINAL_H */
