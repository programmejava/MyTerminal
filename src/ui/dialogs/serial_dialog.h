/*
 * MyTerminal - 串口终端程序
 * serial_dialog.h - 串口连接对话框头文件
 */

#ifndef MY_TERMINAL_SERIAL_DIALOG_H
#define MY_TERMINAL_SERIAL_DIALOG_H

#include <gtk/gtk.h>

G_BEGIN_DECLS

/* 串口配置结构体 */
typedef struct {
    char *port_name;
    int baud_rate;
    int data_bits;
    int parity;          /* 0=None, 1=Odd, 2=Even, 3=Mark, 4=Space */
    int stop_bits;       /* 1 or 2 */
    int flow_control;    /* 0=None, 1=Hardware, 2=Software */
    char *encoding;
    gboolean enable_dtr;
    gboolean enable_rts;
    int read_buffer_size;
    int write_buffer_size;
    int read_timeout;
    int write_timeout;
} SerialConfig;

void show_serial_dialog(GtkWindow *parent);
/* 串口参数模板对话框：只设置默认参数，不连接串口 */
void show_serial_template_dialog(GtkWindow *parent);
SerialConfig *serial_config_new(void);
SerialConfig *serial_config_copy(const SerialConfig *src);
void serial_config_free(SerialConfig *config);

G_END_DECLS

#endif /* MY_TERMINAL_SERIAL_DIALOG_H */
