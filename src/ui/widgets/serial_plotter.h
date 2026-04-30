/*
 * MyTerminal - 串口终端程序
 * serial_plotter.h - 串口示波器控件
 */

#ifndef SERIAL_PLOTTER_H
#define SERIAL_PLOTTER_H

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define TYPE_SERIAL_PLOTTER (serial_plotter_get_type())
G_DECLARE_FINAL_TYPE(SerialPlotter, serial_plotter, MY, SERIAL_PLOTTER, GtkWidget)

GtkWidget *serial_plotter_new(void);

/* 添加一组数据点 (对应多个通道) */
void serial_plotter_add_values(SerialPlotter *self, const double *values, int count);

/* 设置最大存储点数 */
void serial_plotter_set_history_size(SerialPlotter *self, int size);

/* 清除数据 */
void serial_plotter_clear(SerialPlotter *self);

/* 设置是否自动滚动 */
void serial_plotter_set_auto_scroll(SerialPlotter *self, gboolean auto_scroll);

G_END_DECLS

#endif /* SERIAL_PLOTTER_H */
