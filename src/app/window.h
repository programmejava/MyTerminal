/*
 * MyTerminal - 串口终端程序
 * window.h - 主窗口类头文件
 */

#ifndef MY_TERMINAL_WINDOW_H
#define MY_TERMINAL_WINDOW_H

#include <adwaita.h>
#include "application.h"
#include "../config/app_config.h"

/* ... */
#include "../ui/dialogs/serial_dialog.h"
#include "../ui/dialogs/ssh_dialog.h"
#include "../ui/dialogs/netserial_dialog.h"
#include "../ui/dialogs/forward_dialog.h"
#include "../ui/tab_manager.h"
#include "../ui/statusbar.h"

G_BEGIN_DECLS

#define MY_TERMINAL_TYPE_WINDOW (my_terminal_window_get_type())

G_DECLARE_FINAL_TYPE(MyTerminalWindow, my_terminal_window, MY_TERMINAL, WINDOW, AdwApplicationWindow)

MyTerminalWindow *my_terminal_window_new(MyTerminalApp *app);

/* 公共方法 */
void my_terminal_window_add_serial_tab(MyTerminalWindow *self, SerialConfig *config);
void my_terminal_window_add_ssh_tab(MyTerminalWindow *self, SSHConfig *config);
void my_terminal_window_add_net_serial_tab(MyTerminalWindow *self);
void my_terminal_window_add_net_serial_tab_with_config(MyTerminalWindow *self, NetSerialConfig *config);
void my_terminal_window_add_server_tab(MyTerminalWindow *self, ForwardConfig *config);
void my_terminal_window_apply_config(MyTerminalWindow *self, AppConfig *config);

void my_terminal_window_close_current_tab(MyTerminalWindow *self);
void my_terminal_window_show_welcome(MyTerminalWindow *self);
void my_terminal_window_update_statusbar(MyTerminalWindow *self, const char *status);
TabManager *my_terminal_window_get_tab_manager(MyTerminalWindow *self);
Statusbar *my_terminal_window_get_statusbar(MyTerminalWindow *self);

/* 获取当前激活的终端Tab (需要包含 terminal_tab.h 使用) */
struct _TerminalTab;
typedef struct _TerminalTab TerminalTab;
TerminalTab *my_terminal_window_get_active_terminal(MyTerminalWindow *self);

/* 刷新会话侧边栏 */
void my_terminal_window_refresh_session_sidebar(MyTerminalWindow *self);
void my_terminal_window_refresh_ui(MyTerminalWindow *self);

/* 显示 Toast 通知 */
void my_terminal_window_show_toast(MyTerminalWindow *self, const char *message);

G_END_DECLS

#endif /* MY_TERMINAL_WINDOW_H */
