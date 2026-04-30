/*
 * MyTerminal - 串口终端程序
 * serial_terminal.c - 串口终端实现
 */

#include "serial_terminal.h"
#include "../connection/serial_port.h"

struct _SerialTerminal {
    TerminalTab parent_instance;
    
    SerialConfig *config;
    SerialPort *port;
    guint read_source_id;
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
    
    /* 在 widget 从容器移除时立即停止定时器，防止回调访问已销毁的 widget */
    if (self->read_source_id > 0) {
        g_source_remove(self->read_source_id);
        self->read_source_id = 0;
    }
    
    G_OBJECT_CLASS(serial_terminal_parent_class)->dispose(object);
}

static void
serial_terminal_init(SerialTerminal *self)
{
    self->config = NULL;
    self->port = NULL;
    self->read_source_id = 0;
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

static gboolean
on_data_available(gpointer user_data)
{
    SerialTerminal *self = SERIAL_TERMINAL(user_data);
    
    if (!self->port) return G_SOURCE_REMOVE;
    
    guint8 buffer[1024];
    gssize len = serial_port_read(self->port, buffer, sizeof(buffer));
    
    if (len > 0) {
        terminal_tab_append_data(TERMINAL_TAB(self), buffer, len, FALSE);
        
        /* 通知数据接收回调（用于转发等场景）*/
        terminal_tab_notify_data_received(TERMINAL_TAB(self), buffer, len);
    }
    
    return G_SOURCE_CONTINUE;
}

static gboolean
serial_terminal_connect(TerminalTab *tab)
{
    SerialTerminal *self = SERIAL_TERMINAL(tab);
    
    if (self->port) {
        serial_terminal_disconnect(tab);
    }
    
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
    return GTK_WIDGET(self);
}
