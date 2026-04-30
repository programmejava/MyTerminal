/*
 * MyTerminal - 串口终端程序
 * menubar.h - 菜单栏头文件
 */

#ifndef MY_TERMINAL_MENUBAR_H
#define MY_TERMINAL_MENUBAR_H

#include <gtk/gtk.h>

G_BEGIN_DECLS

GMenuModel *menubar_create_model(void);

G_END_DECLS

#endif /* MY_TERMINAL_MENUBAR_H */
