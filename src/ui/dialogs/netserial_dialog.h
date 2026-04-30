/*
 * MyTerminal - 串口终端程序
 * netserial_dialog.h - 网络串口对话框头文件
 */

#ifndef MY_TERMINAL_NETSERIAL_DIALOG_H
#define MY_TERMINAL_NETSERIAL_DIALOG_H

#include <gtk/gtk.h>
#include <adwaita.h>

G_BEGIN_DECLS

typedef struct {
    char *address;
    int port;
    gboolean is_udp;    /* TRUE for UDP, FALSE for TCP */
    int timeout_ms;
} NetSerialConfig;

void show_netserial_dialog(GtkWindow *parent);

NetSerialConfig *net_serial_config_new(void);
NetSerialConfig *net_serial_config_copy(const NetSerialConfig *src);
void net_serial_config_free(NetSerialConfig *config);

G_END_DECLS

#endif /* MY_TERMINAL_NETSERIAL_DIALOG_H */
