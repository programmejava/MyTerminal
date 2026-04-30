/*
 * MyTerminal - 串口终端程序
 * serial_port.h - 串口通信封装头文件
 */

#ifndef MY_TERMINAL_SERIAL_PORT_H
#define MY_TERMINAL_SERIAL_PORT_H

#include <glib.h>
#include "../ui/dialogs/serial_dialog.h"

G_BEGIN_DECLS

typedef struct _SerialPort SerialPort;

/* 枚举可用串口 */
char **serial_port_list(void);

/* 创建/释放 */
SerialPort *serial_port_new(void);
void serial_port_free(SerialPort *port);

/* 打开/关闭 */
gboolean serial_port_open(SerialPort *port, const SerialConfig *config);
void serial_port_close(SerialPort *port);

/* 读写 */
gssize serial_port_read(SerialPort *port, guint8 *buffer, gsize size);
gssize serial_port_write(SerialPort *port, const guint8 *buffer, gsize size);

/* 状态 */
gboolean serial_port_is_open(SerialPort *port);
int serial_port_get_fd(SerialPort *port);

/* DTR/RTS控制 */
void serial_port_set_dtr(SerialPort *port, gboolean state);
void serial_port_set_rts(SerialPort *port, gboolean state);

G_END_DECLS

#endif /* MY_TERMINAL_SERIAL_PORT_H */
