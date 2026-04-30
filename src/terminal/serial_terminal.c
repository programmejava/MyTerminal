/*
 * MyTerminal - 串口终端程序
 * serial_terminal.c - 串口终端实现
 */

#include "serial_terminal.h"
#include "../connection/serial_port.h"

#define RECONNECT_INTERVAL_MS 3000  /* 自动重连间隔 3 秒 */

struct _SerialTerminal {
    TerminalTab parent_instance;
    
    SerialConfig *config;
    SerialPort *port;
    guint read_source_id;
    guint reconnect_source_id;  /* 自动重连定时器 */
    gboolean auto_reconnect;    /* 是否启用自动重连 */

    /* DTR/RTS 控制按钮 */
    GtkWidget *dtr_btn;
    GtkWidget *rts_btn;
};

G_DEFINE_TYPE(SerialTerminal, serial_terminal, TERMINAL_TAB_TYPE)

static gboolean serial_terminal_connect(TerminalTab *tab);
static void serial_terminal_disconnect(TerminalTab *tab);
static void serial_terminal_send_data(TerminalTab *tab, const guint8 *data, gsize len);
static gboolean serial_terminal_is_connected(TerminalTab *tab);

static void
serial_terminal_finalize(GObject *object)
{
    SerialTerminal *self = SERIAL_TERMINAL(object);
    
    serial_terminal_disconnect(TERMINAL_TAB(self));
    
    if (self->config) {
        serial_config_free(self->config);
        self->config = NULL;
    }
    
    G_OBJECT_CLASS(serial_terminal_parent_class)->finalize(object);
}

static void
serial_terminal_dispose(GObject *object)
{
    SerialTerminal *self = SERIAL_TERMINAL(object);
    
    /* 停止所有定时器，防止回调访问已销毁的 widget */
    self->auto_reconnect = FALSE;
    if (self->read_source_id > 0) {
        g_source_remove(self->read_source_id);
        self->read_source_id = 0;
    }
    if (self->reconnect_source_id > 0) {
        g_source_remove(self->reconnect_source_id);
        self->reconnect_source_id = 0;
    }
    
    G_OBJECT_CLASS(serial_terminal_parent_class)->dispose(object);
}

static void
serial_terminal_init(SerialTerminal *self)
{
    self->config = NULL;
    self->port = NULL;
    self->read_source_id = 0;
    self->reconnect_source_id = 0;
    self->auto_reconnect = TRUE;
    self->dtr_btn = NULL;
    self->rts_btn = NULL;
}

static void
on_dtr_toggled(GtkToggleButton *btn, gpointer user_data)
{
    SerialTerminal *self = SERIAL_TERMINAL(user_data);
    gboolean active = gtk_toggle_button_get_active(btn);
    if (self->port) {
        serial_port_set_dtr(self->port, active);
    }
    gtk_widget_set_tooltip_text(GTK_WIDGET(btn),
        active ? "DTR: 高电平 (点击拉低)" : "DTR: 低电平 (点击拉高)");
}

static void
on_rts_toggled(GtkToggleButton *btn, gpointer user_data)
{
    SerialTerminal *self = SERIAL_TERMINAL(user_data);
    gboolean active = gtk_toggle_button_get_active(btn);
    if (self->port) {
        serial_port_set_rts(self->port, active);
    }
    gtk_widget_set_tooltip_text(GTK_WIDGET(btn),
        active ? "RTS: 高电平 (点击拉低)" : "RTS: 低电平 (点击拉高)");
}

static void
serial_terminal_class_init(SerialTerminalClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    TerminalTabClass *tab_class = TERMINAL_TAB_CLASS(klass);
    
    object_class->dispose = serial_terminal_dispose;
    object_class->finalize = serial_terminal_finalize;
    
    tab_class->connect = serial_terminal_connect;
    tab_class->disconnect = serial_terminal_disconnect;
    tab_class->send_data = serial_terminal_send_data;
    tab_class->is_connected = serial_terminal_is_connected;
}

static gboolean do_reconnect(gpointer user_data);

static void
start_reconnect_timer(SerialTerminal *self)
{
    if (!self->auto_reconnect) return;
    if (self->reconnect_source_id > 0) return;
    
    char *msg = g_strdup_printf("\n[自动重连] 将在 %d 秒后重试...\n",
                                RECONNECT_INTERVAL_MS / 1000);
    terminal_tab_append_text(TERMINAL_TAB(self), msg);
    g_free(msg);
    
    self->reconnect_source_id = g_timeout_add(RECONNECT_INTERVAL_MS, do_reconnect, self);
}

static gboolean
on_data_available(gpointer user_data)
{
    SerialTerminal *self = SERIAL_TERMINAL(user_data);
    
    if (!self->port) return G_SOURCE_REMOVE;
    
    guint8 buffer[1024];
    gssize len = serial_port_read(self->port, buffer, sizeof(buffer));
    
    if (len > 0) {
        terminal_tab_append_data(TERMINAL_TAB(self), buffer, len, FALSE);
        terminal_tab_notify_data_received(TERMINAL_TAB(self), buffer, len);
    } else if (len < 0) {
        /* 读取出错，设备可能已断开 */
        self->read_source_id = 0;
        serial_port_close(self->port);
        serial_port_free(self->port);
        self->port = NULL;
        terminal_tab_append_text(TERMINAL_TAB(self), "\n[串口断开]\n");
        start_reconnect_timer(self);
        return G_SOURCE_REMOVE;
    }
    
    return G_SOURCE_CONTINUE;
}

static gboolean
do_reconnect(gpointer user_data)
{
    SerialTerminal *self = SERIAL_TERMINAL(user_data);
    self->reconnect_source_id = 0;
    
    if (!self->auto_reconnect) return G_SOURCE_REMOVE;
    
    terminal_tab_append_text(TERMINAL_TAB(self), "[自动重连] 正在尝试重新连接...\n");
    
    if (!serial_terminal_connect(TERMINAL_TAB(self))) {
        /* 连接失败，继续等待下一轮 */
        start_reconnect_timer(self);
    }
    
    return G_SOURCE_REMOVE;
}

static gboolean
serial_terminal_connect(TerminalTab *tab)
{
    SerialTerminal *self = SERIAL_TERMINAL(tab);
    
    /* 连接前先清理旧连接，但保持 auto_reconnect 状态 */
    if (self->port) {
        if (self->read_source_id > 0) {
            g_source_remove(self->read_source_id);
            self->read_source_id = 0;
        }
        serial_port_close(self->port);
        serial_port_free(self->port);
        self->port = NULL;
    }
    /* 重新启用自动重连（每次主动 connect 都视为用户期望保持连接） */
    self->auto_reconnect = TRUE;
    
    self->port = serial_port_new();
    
    if (!serial_port_open(self->port, self->config)) {
        terminal_tab_append_text(tab, "错误: 无法打开串口\n");
        serial_port_free(self->port);
        self->port = NULL;
        return FALSE;
    }
    
    char *info = g_strdup_printf("已连接: %s @ %d %d%c%d\n",
                                  self->config->port_name,
                                  self->config->baud_rate,
                                  self->config->data_bits,
                                  "NOE"[self->config->parity],
                                  self->config->stop_bits);
    terminal_tab_append_text(tab, info);
    g_free(info);
    
    /* 启动读取定时器 */
    self->read_source_id = g_timeout_add(50, on_data_available, self);
    
    return TRUE;
}

static void
serial_terminal_disconnect(TerminalTab *tab)
{
    SerialTerminal *self = SERIAL_TERMINAL(tab);
    
    /* 手动断开时关闭自动重连 */
    self->auto_reconnect = FALSE;
    
    if (self->reconnect_source_id > 0) {
        g_source_remove(self->reconnect_source_id);
        self->reconnect_source_id = 0;
    }
    
    if (self->read_source_id > 0) {
        g_source_remove(self->read_source_id);
        self->read_source_id = 0;
    }
    
    if (self->port) {
        serial_port_close(self->port);
        serial_port_free(self->port);
        self->port = NULL;
        terminal_tab_append_text(tab, "\n已断开连接\n");
    }
}

static void
serial_terminal_send_data(TerminalTab *tab, const guint8 *data, gsize len)
{
    SerialTerminal *self = SERIAL_TERMINAL(tab);
    
    if (self->port && len > 0) {
        serial_port_write(self->port, data, len);
    }
}

static gboolean
serial_terminal_is_connected(TerminalTab *tab)
{
    SerialTerminal *self = SERIAL_TERMINAL(tab);
    return self->port != NULL;
}

GtkWidget *
serial_terminal_new(const SerialConfig *config)
{
    SerialTerminal *self = g_object_new(SERIAL_TERMINAL_TYPE, NULL);
    self->config = serial_config_copy(config);

    /* 在工具栏末尾添加 DTR/RTS 控制按钮 */
    GtkWidget *toolbar = terminal_tab_get_toolbar(TERMINAL_TAB(self));
    if (toolbar) {
        /* 分隔线 */
        GtkWidget *sep = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
        gtk_widget_set_margin_start(sep, 4);
        gtk_widget_set_margin_end(sep, 4);
        gtk_box_append(GTK_BOX(toolbar), sep);

        self->dtr_btn = gtk_toggle_button_new_with_label("DTR");
        gtk_widget_set_tooltip_text(self->dtr_btn, "DTR: 低电平 (点击拉高)");
        g_signal_connect(self->dtr_btn, "toggled", G_CALLBACK(on_dtr_toggled), self);
        gtk_box_append(GTK_BOX(toolbar), self->dtr_btn);

        self->rts_btn = gtk_toggle_button_new_with_label("RTS");
        gtk_widget_set_tooltip_text(self->rts_btn, "RTS: 低电平 (点击拉高)");
        g_signal_connect(self->rts_btn, "toggled", G_CALLBACK(on_rts_toggled), self);
        gtk_box_append(GTK_BOX(toolbar), self->rts_btn);
    }

    return GTK_WIDGET(self);
}
