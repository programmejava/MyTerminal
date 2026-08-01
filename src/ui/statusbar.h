/*
 * MyTerminal - 串口终端程序
 * statusbar.h - 状态栏头文件
 */

#ifndef MY_TERMINAL_STATUSBAR_H
#define MY_TERMINAL_STATUSBAR_H

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define STATUSBAR_TYPE (statusbar_get_type())

G_DECLARE_FINAL_TYPE(Statusbar, statusbar, MY_TERMINAL, STATUSBAR, GtkBox)

#define MY_TERMINAL_STATUSBAR(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), STATUSBAR_TYPE, Statusbar))

GtkWidget *statusbar_new(void);
void statusbar_set_status(Statusbar *self, const char *status);

#define STATUSBAR_STATUS_DISCONNECTED "disconnected"
#define STATUSBAR_STATUS_CONNECTING "connecting"
#define STATUSBAR_STATUS_CONNECTED "connected"

void statusbar_set_connection_info(Statusbar *self, const char *info);
void statusbar_set_rx_count(Statusbar *self, guint64 count);
void statusbar_set_tx_count(Statusbar *self, guint64 count);
void statusbar_set_logging(Statusbar *self, gboolean enabled);
void statusbar_refresh_texts(Statusbar *self);
void statusbar_reset_counts(Statusbar *self);

G_END_DECLS

#endif /* MY_TERMINAL_STATUSBAR_H */
