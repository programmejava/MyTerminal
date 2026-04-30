/*
 * MyTerminal - 串口终端程序
 * serial_terminal.h - 串口终端头文件
 */

#ifndef MY_TERMINAL_SERIAL_TERMINAL_H
#define MY_TERMINAL_SERIAL_TERMINAL_H

#include "terminal_tab.h"
#include "../ui/dialogs/serial_dialog.h"

G_BEGIN_DECLS

#define SERIAL_TERMINAL_TYPE (serial_terminal_get_type())

G_DECLARE_FINAL_TYPE(SerialTerminal, serial_terminal, SERIAL, TERMINAL, TerminalTab)

GtkWidget *serial_terminal_new(const SerialConfig *config);

G_END_DECLS

#endif /* MY_TERMINAL_SERIAL_TERMINAL_H */
