/*
 * MyTerminal - 串口终端程序
 * terminal_tab.h - 终端Tab基类头文件
 */

#ifndef MY_TERMINAL_TERMINAL_TAB_H
#define MY_TERMINAL_TERMINAL_TAB_H

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define TERMINAL_TAB_TYPE (terminal_tab_get_type())

G_DECLARE_DERIVABLE_TYPE(TerminalTab, terminal_tab, TERMINAL, TAB, GtkBox)

struct _TerminalTabClass {
    GtkBoxClass parent_class;
    
    /* 虚函数 */
    gboolean (*connect)(TerminalTab *self);
    void (*disconnect)(TerminalTab *self);
    void (*send_data)(TerminalTab *self, const guint8 *data, gsize len);
    gboolean (*is_connected)(TerminalTab *self);
};

/* 公共方法 */
gboolean terminal_tab_connect(TerminalTab *self);
void terminal_tab_disconnect(TerminalTab *self);
void terminal_tab_send_data(TerminalTab *self, const guint8 *data, gsize len);
void terminal_tab_send_text(TerminalTab *self, const char *text);
void terminal_tab_send_hex(TerminalTab *self, const char *hex_str);
gboolean terminal_tab_is_connected(TerminalTab *self);

/* 显示相关 */
void terminal_tab_append_text(TerminalTab *self, const char *text);
void terminal_tab_append_data(TerminalTab *self, const guint8 *data, gsize len, gboolean is_hex);
void terminal_tab_clear(TerminalTab *self);

/* 设置 */
void terminal_tab_set_hex_mode(TerminalTab *self, gboolean hex_mode);
gboolean terminal_tab_get_hex_mode(TerminalTab *self);
void terminal_tab_set_font(TerminalTab *self, const char *font_desc);
void terminal_tab_set_scrollback(TerminalTab *self, int lines);

/* VTE外观设置 */
void terminal_tab_set_colors(TerminalTab *self, const char *bg_color, const char *fg_color, 
                             const char *cursor_color, const char *selection_color);
void terminal_tab_set_cursor_shape(TerminalTab *self, int shape);
void terminal_tab_set_cursor_blink(TerminalTab *self, gboolean blink);
GtkWidget *terminal_tab_get_vte(TerminalTab *self);

/* 连接ID用于保存配置 */
const char *terminal_tab_get_connection_id(TerminalTab *self);
void terminal_tab_set_connection_id(TerminalTab *self, const char *id);

/* 本地回显设置 (控制 VTE 输入是否回显) */
void terminal_tab_set_local_echo(TerminalTab *self, gboolean enabled);
gboolean terminal_tab_get_local_echo(TerminalTab *self);

/* 搜索功能 */
void terminal_tab_toggle_search(TerminalTab *self);

/* 文件传送状态 */
void terminal_tab_set_file_transfer_state(TerminalTab *self, gpointer state);
gpointer terminal_tab_get_file_transfer_state(TerminalTab *self);

/* 数据接收回调 - 当终端收到数据时调用（用于转发等场景）*/
typedef void (*TerminalTabDataCallback)(TerminalTab *tab, const guint8 *data, gsize len, gpointer user_data);

void terminal_tab_set_data_callback(TerminalTab *self, TerminalTabDataCallback callback, gpointer user_data);
void terminal_tab_remove_data_callback(TerminalTab *self);
void terminal_tab_notify_data_received(TerminalTab *self, const guint8 *data, gsize len);

/* 用户输入回调 - 当用户在UI手动发送数据时调用（用于转发等场景）*/
typedef void (*TerminalTabUserInputCallback)(TerminalTab *tab, const guint8 *data, gsize len, gpointer user_data);

void terminal_tab_set_user_input_callback(TerminalTab *self, TerminalTabUserInputCallback callback, gpointer user_data);
void terminal_tab_remove_user_input_callback(TerminalTab *self);
void terminal_tab_notify_user_input(TerminalTab *self, const guint8 *data, gsize len);

/* 工具栏访问 - 供子类添加自定义按钮 */
GtkWidget *terminal_tab_get_toolbar(TerminalTab *self);

/* 发送栏访问 - 由窗口全局挂载 */
GtkWidget *terminal_tab_get_send_box(TerminalTab *self);

/* 快速命令栏访问 - 由窗口全局挂载 */
GtkWidget *terminal_tab_get_quick_bar(TerminalTab *self);

/* 平铺模式：TRUE 时显示标题栏、隐藏自身工具栏/发送栏（由窗口全局接管）；
 * FALSE 时恢复自带工具栏/发送栏。 */
void terminal_tab_set_tiled_mode(TerminalTab *self, gboolean tiled);

/* 更新标题栏内容（连接名 + 连接状态） */
void terminal_tab_update_title(TerminalTab *self);

/* 设置标题栏关闭按钮回调（平铺模式下点击关闭按钮时调用） */
void terminal_tab_set_title_close_callback(TerminalTab *self,
                                           void (*cb)(TerminalTab *, gpointer),
                                           gpointer user_data);

/* 设置编码 */
void terminal_tab_set_encoding(TerminalTab *self, const char *encoding);
const char *terminal_tab_get_encoding(TerminalTab *self);

/* 收发字节统计 */
guint64 terminal_tab_get_rx_bytes(TerminalTab *self);
guint64 terminal_tab_get_tx_bytes(TerminalTab *self);
void terminal_tab_reset_bytes(TerminalTab *self);

G_END_DECLS

#endif /* MY_TERMINAL_TERMINAL_TAB_H */
