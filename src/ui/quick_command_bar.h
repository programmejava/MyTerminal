/*
 * MyTerminal - 串口终端程序
 * quick_command_bar.h - 快速命令栏头文件
 */

#ifndef MY_TERMINAL_QUICK_COMMAND_BAR_H
#define MY_TERMINAL_QUICK_COMMAND_BAR_H

#include <gtk/gtk.h>
#include "../terminal/terminal_tab.h"

G_BEGIN_DECLS

#define QUICK_COMMAND_BAR_TYPE (quick_command_bar_get_type())
G_DECLARE_FINAL_TYPE(QuickCommandBar, quick_command_bar, QUICK, COMMAND_BAR, GtkBox)

GtkWidget *quick_command_bar_new(TerminalTab *target);
void quick_command_bar_reload(QuickCommandBar *bar);
void quick_command_bar_set_target(QuickCommandBar *bar, TerminalTab *target);

G_END_DECLS

#endif /* MY_TERMINAL_QUICK_COMMAND_BAR_H */
