/*
 * MyTerminal - 串口终端程序
 * application.h - 应用程序类头文件
 */

#ifndef MY_TERMINAL_APPLICATION_H
#define MY_TERMINAL_APPLICATION_H

#include <adwaita.h>

G_BEGIN_DECLS

#define MY_TERMINAL_TYPE_APP (my_terminal_app_get_type())

G_DECLARE_FINAL_TYPE(MyTerminalApp, my_terminal_app, MY_TERMINAL, APP, AdwApplication)

#include "../config/app_config.h"

MyTerminalApp *my_terminal_app_new(void);
AppConfig *my_terminal_app_get_config(MyTerminalApp *app);

G_END_DECLS

#endif /* MY_TERMINAL_APPLICATION_H */
