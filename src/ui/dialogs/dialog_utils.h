/*
 * MyTerminal - 串口终端程序
 * dialog_utils.h - 对话框布局辅助函数
 */

#ifndef MY_TERMINAL_DIALOG_UTILS_H
#define MY_TERMINAL_DIALOG_UTILS_H

#include <gtk/gtk.h>

G_BEGIN_DECLS

void dialog_utils_set_adaptive_default_size(GtkWindow *window,
                                            GtkWindow *parent,
                                            int desired_width,
                                            int desired_height);

G_END_DECLS

#endif /* MY_TERMINAL_DIALOG_UTILS_H */