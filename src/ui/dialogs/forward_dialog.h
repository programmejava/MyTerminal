/*
 * MyTerminal - 串口终端程序
 * forward_dialog.h - 串口转发设置对话框头文件
 */

#ifndef MY_TERMINAL_FORWARD_DIALOG_H
#define MY_TERMINAL_FORWARD_DIALOG_H

#include <gtk/gtk.h>
#include <adwaita.h>
#include "../../terminal/terminal_tab.h"

G_BEGIN_DECLS

typedef struct {
    TerminalTab *source_terminal;  /* 源串口Tab (已打开的) */
    int protocol;                  /* 0=TCP, 1=UDP */
    char *local_ip;
    int local_port;
    gboolean allow_write_back;
    gboolean udp_auto_approve;
    gboolean show_log;
} ForwardConfig;

void show_forward_dialog(GtkWindow *parent);

ForwardConfig *forward_config_new(void);
ForwardConfig *forward_config_copy(const ForwardConfig *config);
void forward_config_free(ForwardConfig *config);

G_END_DECLS

#endif /* MY_TERMINAL_FORWARD_DIALOG_H */
