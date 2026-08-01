/*
 * MyTerminal - 串口终端程序
 * session_sidebar.h - 会话管理器侧边栏头文件
 */

#ifndef MY_TERMINAL_SESSION_SIDEBAR_H
#define MY_TERMINAL_SESSION_SIDEBAR_H

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define SESSION_SIDEBAR_TYPE (session_sidebar_get_type())
G_DECLARE_FINAL_TYPE(SessionSidebar, session_sidebar, SESSION, SIDEBAR, GtkBox)

GtkWidget *session_sidebar_new(GtkWindow *parent_window);
void session_sidebar_reload(SessionSidebar *sidebar);
void session_sidebar_refresh_ui(SessionSidebar *sidebar);

G_END_DECLS

#endif /* MY_TERMINAL_SESSION_SIDEBAR_H */
