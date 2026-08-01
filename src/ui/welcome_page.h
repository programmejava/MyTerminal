/*
 * MyTerminal - 串口终端程序
 * welcome_page.h - 欢迎页面头文件
 */

#ifndef MY_TERMINAL_WELCOME_PAGE_H
#define MY_TERMINAL_WELCOME_PAGE_H

#include <gtk/gtk.h>

G_BEGIN_DECLS

GtkWidget *welcome_page_new(void);
void welcome_page_refresh_ui(GtkWidget *page);

G_END_DECLS

#endif /* MY_TERMINAL_WELCOME_PAGE_H */
