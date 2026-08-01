/*
 * MyTerminal - 串口终端程序
 * net_terminal.c - 网络终端实现
 */

#include "net_terminal.h"
#include "../connection/net_client.h"
#include "../i18n.h"

struct _NetTerminal {
    TerminalTab parent_instance;
    
    NetSerialConfig *config;
    NetClient *client;
    guint read_source_id;
};

G_DEFINE_TYPE(NetTerminal, net_terminal, TERMINAL_TAB_TYPE)

static gboolean net_terminal_connect(TerminalTab *tab);
static void net_terminal_disconnect(TerminalTab *tab);
static void net_terminal_send_data(TerminalTab *tab, const guint8 *data, gsize len);
static gboolean net_terminal_is_connected(TerminalTab *tab);

static void
net_terminal_finalize(GObject *object)
{
    NetTerminal *self = NET_TERMINAL(object);
    
    net_terminal_disconnect(TERMINAL_TAB(self));
    
    if (self->config) {
        net_serial_config_free(self->config);
        self->config = NULL;
    }
    
    if (self->client) {
        net_client_free(self->client);
        self->client = NULL;
    }
    
    G_OBJECT_CLASS(net_terminal_parent_class)->finalize(object);
}

static void
net_terminal_init(NetTerminal *self)
{
    self->config = NULL;
    self->client = net_client_new();
    self->read_source_id = 0;
    
    /* 远程网络设备（如Shell）通常会回显，所以默认关闭本地回显，防止双重字符 */
    terminal_tab_set_local_echo(TERMINAL_TAB(self), FALSE);
}

static void
net_terminal_class_init(NetTerminalClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    TerminalTabClass *tab_class = TERMINAL_TAB_CLASS(klass);
    
    object_class->finalize = net_terminal_finalize;
    
    tab_class->connect = net_terminal_connect;
    tab_class->disconnect = net_terminal_disconnect;
    tab_class->send_data = net_terminal_send_data;
    tab_class->is_connected = net_terminal_is_connected;
}

static gboolean
on_data_available(gpointer user_data)
{
    NetTerminal *self = NET_TERMINAL(user_data);
    
    if (!self->client || !net_client_is_connected(self->client)) {
        self->read_source_id = 0;
        terminal_tab_append_text(TERMINAL_TAB(self), _("\nConnection closed (EOF)\n"));
        return G_SOURCE_REMOVE;
    }
    
    guint8 buffer[4096];
    gssize len = net_client_read(self->client, buffer, sizeof(buffer));
    
    if (len > 0) {
        terminal_tab_append_data(TERMINAL_TAB(self), buffer, len, FALSE);
    } else if (len == -1) {
        /* 如果是UDP，可能暂时没数据，不一定断开 */
        /* TCP非阻塞返回-1且errno为EAGAIN表示暂无数据 */
        /* 简单起见，这里假设 -1 且非阻塞模式意味着没数据，不一定出错 */
    }
    
    return G_SOURCE_CONTINUE;
}

static gboolean
net_terminal_connect(TerminalTab *tab)
{
    NetTerminal *self = NET_TERMINAL(tab);
    GError *error = NULL;
    gboolean success = FALSE;
    
    terminal_tab_append_text(tab, _("Connecting to network server...\n"));
    
    if (self->config->is_udp) {
        success = net_client_connect_udp(self->client, self->config->address, self->config->port, &error);
    } else {
        success = net_client_connect_tcp(self->client, self->config->address, self->config->port, &error);
    }
    
    if (!success) {
        char *err_msg = g_strdup_printf(_("Connection failed: %s\n"), error ? error->message : _("Unknown error"));
        terminal_tab_append_text(tab, err_msg);
        g_free(err_msg);
        if (error) g_error_free(error);
        return FALSE;
    }
    
    char *info = g_strdup_printf(_("Connected to %s:%d (%s)\n"),
                                  self->config->address,
                                  self->config->port,
                                  self->config->is_udp ? "UDP" : "TCP");
    terminal_tab_append_text(tab, info);
    g_free(info);
    
    if (self->read_source_id > 0) g_source_remove(self->read_source_id);
    self->read_source_id = g_timeout_add(50, on_data_available, self);
    
    return TRUE;
}

static void
net_terminal_disconnect(TerminalTab *tab)
{
    NetTerminal *self = NET_TERMINAL(tab);
    
    if (self->read_source_id > 0) {
        g_source_remove(self->read_source_id);
        self->read_source_id = 0;
    }
    
    if (self->client && net_client_is_connected(self->client)) {
        net_client_disconnect(self->client);
        terminal_tab_append_text(tab, _("\nDisconnected\n"));
    }
}

static void
net_terminal_send_data(TerminalTab *tab, const guint8 *data, gsize len)
{
    NetTerminal *self = NET_TERMINAL(tab);
    
    if (self->client && net_client_is_connected(self->client)) {
        net_client_write(self->client, data, len);
    }
}

static gboolean
net_terminal_is_connected(TerminalTab *tab)
{
    NetTerminal *self = NET_TERMINAL(tab);
    return self->client && net_client_is_connected(self->client);
}

GtkWidget *
net_terminal_new(const NetSerialConfig *config)
{
    NetTerminal *self = g_object_new(NET_TERMINAL_TYPE, NULL);
    self->config = net_serial_config_copy(config);
    return GTK_WIDGET(self);
}
