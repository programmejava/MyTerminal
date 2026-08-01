/*
 * MyTerminal - 串口终端程序
 * server_terminal.c - 串口转发服务器终端实现 (TCP/UDP)
 */

#include "server_terminal.h"
#include "../connection/net_server.h"
#include "../i18n.h"

struct _ServerTerminal {
    TerminalTab parent_instance;
    
    ForwardConfig *config;
    NetServer *server;
    gboolean show_log;
};

G_DEFINE_TYPE(ServerTerminal, server_terminal, TERMINAL_TAB_TYPE)

static gboolean server_terminal_connect(TerminalTab *tab);
static void server_terminal_disconnect(TerminalTab *tab);
static void server_terminal_send_data(TerminalTab *tab, const guint8 *data, gsize len);
static gboolean server_terminal_is_connected(TerminalTab *tab);

static void
server_terminal_finalize(GObject *object)
{
    ServerTerminal *self = SERVER_TERMINAL(object);
    
    server_terminal_disconnect(TERMINAL_TAB(self));
    
    if (self->config) {
        forward_config_free(self->config);
        self->config = NULL;
    }
    
    if (self->server) {
        net_server_free(self->server);
        self->server = NULL;
    }
    
    G_OBJECT_CLASS(server_terminal_parent_class)->finalize(object);
}

static void
server_terminal_init(ServerTerminal *self)
{
    self->config = NULL;
    self->server = net_server_new();
    self->show_log = TRUE;
}

static void
server_terminal_class_init(ServerTerminalClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    TerminalTabClass *tab_class = TERMINAL_TAB_CLASS(klass);
    
    object_class->finalize = server_terminal_finalize;
    
    tab_class->connect = server_terminal_connect;
    tab_class->disconnect = server_terminal_disconnect;
    tab_class->send_data = server_terminal_send_data;
    tab_class->is_connected = server_terminal_is_connected;
}

/* 网络客户端数据回调 - 转发到源串口 */
static void
on_net_server_data(NetServer *server G_GNUC_UNUSED, const guint8 *data, gsize len, gpointer sender, gpointer user_data)
{
    ServerTerminal *self = SERVER_TERMINAL(user_data);
    
    if (self->config->allow_write_back && self->config->source_terminal) {
        /* 发送到源串口 */
        terminal_tab_send_data(self->config->source_terminal, data, len);
        
        /* 智能回显 & 过滤逻辑 */
        gboolean is_heartbeat = FALSE;
        if (len > 0) {
            char *data_str = g_strndup((const char *)data, len);
            /* 过滤 HEARTBEAT 和 HELLO (初始握手包) */
            if (strstr(data_str, "HEARTBEAT") || strstr(data_str, "HELLO")) {
                is_heartbeat = TRUE;
            }
            g_free(data_str);
        }
        
        if (!is_heartbeat) {
            /* 1. 显示到串口窗口 (用户界面) */
            terminal_tab_append_data(self->config->source_terminal, data, len, FALSE);
            
            /* 2. [新功能] 共享终端模式：将一个客户端的数据转发给所有其他客户端 */
            /* 这样 Client A 的输入，Client B 也能看到 */
            /* 注意：这会导致发送者也收到回显（如果UDP不管源），但这符合"共享终端"的表现 */
            /* 修复：使用 exclude_sender 防止发送者收到自己的数据 (避免双重回显) */
            net_server_broadcast(self->server, data, len, sender);
        }
        
        if (self->show_log) {
            /* 只有非心跳包才记录日志，或者完全隐藏心跳包日志以避免干扰 */
            if (!is_heartbeat) {
                char log_msg[64];
                snprintf(log_msg, sizeof(log_msg), _("[Net -> Serial %ld bytes]\n"), len);
                terminal_tab_append_text(TERMINAL_TAB(self), log_msg);
            }
        }
    }
}

/* 源串口数据回调 - 转发到网络客户端 */
static void
on_source_serial_data(TerminalTab *tab G_GNUC_UNUSED, const guint8 *data, gsize len, gpointer user_data)
{
    ServerTerminal *self = SERVER_TERMINAL(user_data);
    
    if (self->server) {
        /* 广播到所有连接的网络客户端 */
        net_server_broadcast(self->server, data, len, NULL);
        
        if (self->show_log) {
            char log_msg[64];
            snprintf(log_msg, sizeof(log_msg), _("[Serial -> Net %ld bytes]\n"), len);
            terminal_tab_append_text(TERMINAL_TAB(self), log_msg);
        }
    }
}

/* 源串口销毁回调 */
static void
on_source_destroyed(GtkWidget *source G_GNUC_UNUSED, gpointer user_data)
{
    ServerTerminal *self = SERVER_TERMINAL(user_data);
    if (self->config) {
        self->config->source_terminal = NULL; /* 指针无效化 */
    }
    
    /* 自动停止服务 */
    if (self->server) {
        server_terminal_disconnect(TERMINAL_TAB(self));
    }
}

/* 源串口用户输入回调 - 转发到网络客户端 */
static void
on_source_user_input(TerminalTab *tab G_GNUC_UNUSED, const guint8 *data, gsize len, gpointer user_data)
{
    ServerTerminal *self = SERVER_TERMINAL(user_data);
    
    if (self->server) {
        /* 手动发送的数据也广播到网络客户端 */
        net_server_broadcast(self->server, data, len, NULL);
        
        if (self->show_log) {
            char log_msg[64];
            snprintf(log_msg, sizeof(log_msg), _("[Serial Input -> Net %ld bytes]\n"), len);
            terminal_tab_append_text(TERMINAL_TAB(self), log_msg);
        }
    }
}

static gboolean
server_terminal_connect(TerminalTab *tab)
{
    ServerTerminal *self = SERVER_TERMINAL(tab);
    GError *error = NULL;
    gboolean success = FALSE;
    
    if (!self->config || !self->config->source_terminal) {
        terminal_tab_append_text(tab, _("Error: source serial port is not configured\n"));
        return FALSE;
    }
    
    /* 检查源串口是否仍然连接 */
    if (!terminal_tab_is_connected(self->config->source_terminal)) {
        terminal_tab_append_text(tab, _("Error: source serial port is disconnected\n"));
        return FALSE;
    }
    
    /* 监听源串口销毁信号，防止崩溃 */
    g_signal_connect(self->config->source_terminal, "destroy", G_CALLBACK(on_source_destroyed), self);
    
    const char *proto = self->config->protocol == 0 ? "TCP" : "UDP";
    char *info = g_strdup_printf(_("Starting %s forwarding service...\n"), proto);
    terminal_tab_append_text(tab, info);
    g_free(info);
    
    /* 设置数据回调 */
    net_server_set_data_callback(self->server, on_net_server_data, self);
    
    /* 启动服务器 */
    if (self->config->protocol == 0) {
        /* TCP */
        success = net_server_start_tcp(self->server, self->config->local_port, &error);
    } else {
        /* UDP */
        success = net_server_start_udp(self->server, self->config->local_ip, 
                                        self->config->local_port, 
                                        self->config->udp_auto_approve, &error);
    }
    
    if (!success) {
        /* 启动失败，断开信号连接 */
        g_signal_handlers_disconnect_by_func(self->config->source_terminal, on_source_destroyed, self);
        
        char *err_msg = g_strdup_printf(_("Unable to start server (port %d): %s\n"),
                        self->config->local_port, error ? error->message : _("Unknown error"));
        terminal_tab_append_text(tab, err_msg);
        g_free(err_msg);
        if (error) g_error_free(error);
        return FALSE;
    }
    
    const char *conn_id = terminal_tab_get_connection_id(self->config->source_terminal);
        info = g_strdup_printf(_("Service started!\n"
                                                         "Source serial: %s\n"
                                                         "Protocol: %s\n"
                                                         "Listening on: %s:%d\n"
                                                         "Waiting for connections...\n"),
                                                     conn_id ? conn_id : _("Unknown"),
                           proto,
                           self->config->local_ip,
                           self->config->local_port);
    terminal_tab_append_text(tab, info);
    g_free(info);
    
    self->show_log = self->config->show_log;
    
    /* 订阅源串口数据（RX），转发到网络 */
    terminal_tab_set_data_callback(self->config->source_terminal, on_source_serial_data, self);
    
    /* 订阅源串口用户输入（TX），转发到网络 */
    terminal_tab_set_user_input_callback(self->config->source_terminal, on_source_user_input, self);
    
    return TRUE;
}

static void
server_terminal_disconnect(TerminalTab *tab)
{
    ServerTerminal *self = SERVER_TERMINAL(tab);
    
    /* 取消订阅源串口数据 */
    if (self->config && self->config->source_terminal) {
        /* 断开销毁信号监听 */
        g_signal_handlers_disconnect_by_func(self->config->source_terminal, on_source_destroyed, self);
        
        terminal_tab_remove_data_callback(self->config->source_terminal);
        terminal_tab_remove_user_input_callback(self->config->source_terminal);
    }
    
    if (self->server) {
        net_server_stop(self->server);
    }
    
    terminal_tab_append_text(tab, _("\nService stopped\n"));
}

static void
server_terminal_send_data(TerminalTab *tab, const guint8 *data, gsize len)
{
    /* 手动输入的数据广播到网络客户端 */
    ServerTerminal *self = SERVER_TERMINAL(tab);
    net_server_broadcast(self->server, data, len, NULL);
}

static gboolean
server_terminal_is_connected(TerminalTab *tab)
{
    ServerTerminal *self = SERVER_TERMINAL(tab);
    return self->server != NULL;
}

GtkWidget *
server_terminal_new(const ForwardConfig *config)
{
    ServerTerminal *self = g_object_new(SERVER_TERMINAL_TYPE, NULL);
    self->config = forward_config_copy(config);
    return GTK_WIDGET(self);
}
