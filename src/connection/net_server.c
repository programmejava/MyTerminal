/*
 * MyTerminal - 串口终端程序
 * net_server.c - 网络服务器实现 (TCP + UDP)
 */

#include "net_server.h"
#include <string.h>

typedef struct _NetServer NetServer;

/* TCP客户端信息 */
typedef struct {
    NetServer *server;
    GSocketConnection *connection;
    GInputStream *input;
    GOutputStream *output;
    GCancellable *cancellable;
    guint8 buffer[4096];
} TcpClientInfo;

/* UDP Peer信息 */
typedef struct {
    char *address_str;           /* "ip:port" key */
    GSocketAddress *address;
    gint64 last_seen_ms;
} UdpPeer;

struct _NetServer {
    /* TCP */
    GSocketService *service;
    GList *tcp_clients;
    
    /* UDP */
    GSocket *udp_socket;
    GHashTable *udp_peers;       /* key=address_str, value=UdpPeer* */
    guint udp_read_source_id;
    guint peer_cleanup_timer_id;
    gboolean auto_approve_peers;
    
    /* 通用 */
    NetServerDataCallback data_callback;
    gpointer user_data;
    gboolean running;
    gboolean is_udp;
};

#define UDP_PEER_TIMEOUT_MS 30000  /* 30秒超时 */
#define PEER_CLEANUP_INTERVAL_MS 10000  /* 10秒清理一次 */

static void
udp_peer_free(UdpPeer *peer)
{
    if (peer) {
        g_free(peer->address_str);
        if (peer->address) g_object_unref(peer->address);
        g_free(peer);
    }
}

static void
tcp_client_info_free(TcpClientInfo *info)
{
    if (info) {
        if (info->cancellable) {
            g_cancellable_cancel(info->cancellable);
            g_object_unref(info->cancellable);
        }
        if (info->connection) {
            g_io_stream_close(G_IO_STREAM(info->connection), NULL, NULL);
            g_object_unref(info->connection);
        }
        g_free(info);
    }
}

NetServer *
net_server_new(void)
{
    NetServer *server = g_new0(NetServer, 1);
    server->udp_peers = g_hash_table_new_full(g_str_hash, g_str_equal, 
                                               NULL, (GDestroyNotify)udp_peer_free);
    return server;
}

void
net_server_free(NetServer *server)
{
    if (server) {
        net_server_stop(server);
        if (server->udp_peers) {
            g_hash_table_destroy(server->udp_peers);
        }
        g_free(server);
    }
}

/* ==================== TCP 实现 ==================== */

static void start_tcp_client_read(NetServer *server, TcpClientInfo *info);

#include "../i18n.h"

static void
on_tcp_client_read(GObject *source_object, GAsyncResult *res, gpointer user_data)
{
    TcpClientInfo *info = (TcpClientInfo *)user_data;
    NetServer *server = info->server;
    GError *error = NULL;
    
    gssize len = g_input_stream_read_finish(G_INPUT_STREAM(source_object), res, &error);
    
    if (len > 0) {
        if (server->data_callback) {
            server->data_callback(server, info->buffer, len, info, server->user_data);
        }
        start_tcp_client_read(server, info);
    } else {
        if (error) {
            g_warning("TCP client read error: %s", error->message);
            g_error_free(error);
        }
        /* 移除断开的客户端 */
        server->tcp_clients = g_list_remove(server->tcp_clients, info);
        tcp_client_info_free(info);
    }
}

static void
start_tcp_client_read(NetServer *server G_GNUC_UNUSED, TcpClientInfo *info)
{
    if (!info || !info->input || g_cancellable_is_cancelled(info->cancellable)) return;
    
    g_input_stream_read_async(info->input,
                              info->buffer,
                              sizeof(info->buffer),
                              G_PRIORITY_DEFAULT,
                              info->cancellable,
                              on_tcp_client_read,
                              info);
}

static gboolean
on_incoming_tcp_connection(GSocketService *service G_GNUC_UNUSED,
                           GSocketConnection *connection,
                           GObject *source_object G_GNUC_UNUSED,
                           gpointer user_data)
{
    NetServer *server = (NetServer *)user_data;
    
    TcpClientInfo *info = g_new0(TcpClientInfo, 1);
    info->server = server;
    info->connection = g_object_ref(connection);
    info->input = g_io_stream_get_input_stream(G_IO_STREAM(connection));
    info->output = g_io_stream_get_output_stream(G_IO_STREAM(connection));
    info->cancellable = g_cancellable_new();
    
    server->tcp_clients = g_list_append(server->tcp_clients, info);
    
    g_message("New TCP client connected, current client count: %d", g_list_length(server->tcp_clients));
    
    start_tcp_client_read(server, info);
    
    return TRUE;
}

gboolean
net_server_start_tcp(NetServer *server, int port, GError **error)
{
    if (!server) return FALSE;
    
    net_server_stop(server);
    
    server->service = g_socket_service_new();
    
    if (!g_socket_listener_add_inet_port(G_SOCKET_LISTENER(server->service), 
                                          port, NULL, error)) {
        g_object_unref(server->service);
        server->service = NULL;
        return FALSE;
    }
    
    g_signal_connect(server->service, "incoming", G_CALLBACK(on_incoming_tcp_connection), server);
    g_socket_service_start(server->service);
    server->running = TRUE;
    server->is_udp = FALSE;
    
    g_message("TCP server started, listening on port: %d", port);
    
    return TRUE;
}

/* ==================== UDP 实现 ==================== */

static gboolean
on_udp_data_available(GSocket *socket, GIOCondition condition G_GNUC_UNUSED, gpointer user_data)
{
    NetServer *server = (NetServer *)user_data;
    
    guint8 buffer[4096];
    GSocketAddress *src_addr = NULL;
    GError *error = NULL;
    
    gssize len = g_socket_receive_from(socket, &src_addr, (gchar *)buffer, sizeof(buffer), NULL, &error);
    
    if (len > 0 && src_addr) {
        /* 提取peer地址字符串 */
        GInetSocketAddress *inet_addr = G_INET_SOCKET_ADDRESS(src_addr);
        GInetAddress *ip = g_inet_socket_address_get_address(inet_addr);
        guint16 port = g_inet_socket_address_get_port(inet_addr);
        char *ip_str = g_inet_address_to_string(ip);
        char *peer_key = g_strdup_printf("%s:%d", ip_str, port);
        
        /* 更新或添加peer */
        UdpPeer *peer = g_hash_table_lookup(server->udp_peers, peer_key);
        if (peer) {
            peer->last_seen_ms = g_get_monotonic_time() / 1000;
            g_free(peer_key);
        } else if (server->auto_approve_peers) {
            peer = g_new0(UdpPeer, 1);
            peer->address_str = peer_key;
            peer->address = g_object_ref(src_addr);
            peer->last_seen_ms = g_get_monotonic_time() / 1000;
            g_hash_table_insert(server->udp_peers, peer->address_str, peer);
            g_message("New UDP peer: %s", peer_key);
        } else {
            g_free(peer_key);
        }
        
        g_free(ip_str);
        
        /* 触发数据回调 */
        if (server->data_callback) {
            server->data_callback(server, buffer, len, peer, server->user_data);
        }
    }
    
    if (src_addr) g_object_unref(src_addr);
    if (error) {
        g_warning("UDP receive error: %s", error->message);
        g_error_free(error);
    }
    
    return G_SOURCE_CONTINUE;
}

static gboolean
on_udp_source_ready(gpointer user_data)
{
    NetServer *server = (NetServer *)user_data;

    if (!server || !server->udp_socket) {
        return G_SOURCE_REMOVE;
    }

    return on_udp_data_available(server->udp_socket, G_IO_IN, user_data);
}

static gboolean
cleanup_stale_peers(gpointer user_data)
{
    NetServer *server = (NetServer *)user_data;
    gint64 now_ms = g_get_monotonic_time() / 1000;
    
    GHashTableIter iter;
    gpointer key, value;
    GList *to_remove = NULL;
    
    g_hash_table_iter_init(&iter, server->udp_peers);
    while (g_hash_table_iter_next(&iter, &key, &value)) {
        UdpPeer *peer = (UdpPeer *)value;
        if (now_ms - peer->last_seen_ms > UDP_PEER_TIMEOUT_MS) {
            to_remove = g_list_append(to_remove, key);
        }
    }
    
    for (GList *l = to_remove; l != NULL; l = l->next) {
        g_message("Removing timed out UDP peer: %s", (char *)l->data);
        g_hash_table_remove(server->udp_peers, l->data);
    }
    g_list_free(to_remove);
    
    return G_SOURCE_CONTINUE;
}

gboolean
net_server_start_udp(NetServer *server, const char *local_ip, int port, gboolean auto_approve, GError **error)
{
    if (!server) return FALSE;
    
    net_server_stop(server);
    
    server->auto_approve_peers = auto_approve;
    
    /* 创建UDP socket */
    server->udp_socket = g_socket_new(G_SOCKET_FAMILY_IPV4, G_SOCKET_TYPE_DATAGRAM,
                                       G_SOCKET_PROTOCOL_UDP, error);
    if (!server->udp_socket) return FALSE;
    
    /* 绑定地址 */
    GInetAddress *bind_addr;
    if (local_ip && strlen(local_ip) > 0 && g_strcmp0(local_ip, "0.0.0.0") != 0) {
        bind_addr = g_inet_address_new_from_string(local_ip);
    } else {
        bind_addr = g_inet_address_new_any(G_SOCKET_FAMILY_IPV4);
    }
    
    GSocketAddress *sock_addr = g_inet_socket_address_new(bind_addr, port);
    g_object_unref(bind_addr);
    
    if (!g_socket_bind(server->udp_socket, sock_addr, TRUE, error)) {
        g_object_unref(sock_addr);
        g_object_unref(server->udp_socket);
        server->udp_socket = NULL;
        return FALSE;
    }
    g_object_unref(sock_addr);
    
    /* 设置非阻塞 */
    g_socket_set_blocking(server->udp_socket, FALSE);
    
    /* 创建GSource监听读取 */
    GSource *source = g_socket_create_source(server->udp_socket, G_IO_IN, NULL);
    g_source_set_callback(source, on_udp_source_ready, server, NULL);
    server->udp_read_source_id = g_source_attach(source, NULL);
    g_source_unref(source);
    
    /* 启动peer清理定时器 */
    server->peer_cleanup_timer_id = g_timeout_add(PEER_CLEANUP_INTERVAL_MS, cleanup_stale_peers, server);
    
    server->running = TRUE;
    server->is_udp = TRUE;
    
    g_message("UDP server started, listening on port: %d", port);
    
    return TRUE;
}

/* ==================== 通用实现 ==================== */

void
net_server_stop(NetServer *server)
{
    if (!server) return;
    
    /* 停止TCP */
    if (server->service) {
        g_socket_service_stop(server->service);
        g_object_unref(server->service);
        server->service = NULL;
    }
    
    g_list_free_full(server->tcp_clients, (GDestroyNotify)tcp_client_info_free);
    server->tcp_clients = NULL;
    
    /* 停止UDP */
    if (server->udp_read_source_id > 0) {
        g_source_remove(server->udp_read_source_id);
        server->udp_read_source_id = 0;
    }
    
    if (server->peer_cleanup_timer_id > 0) {
        g_source_remove(server->peer_cleanup_timer_id);
        server->peer_cleanup_timer_id = 0;
    }
    
    if (server->udp_socket) {
        g_socket_close(server->udp_socket, NULL);
        g_object_unref(server->udp_socket);
        server->udp_socket = NULL;
    }
    
    if (server->udp_peers) {
        g_hash_table_remove_all(server->udp_peers);
    }
    
    server->running = FALSE;
}

void
net_server_set_data_callback(NetServer *server, NetServerDataCallback callback, gpointer user_data)
{
    if (server) {
        server->data_callback = callback;
        server->user_data = user_data;
    }
}

void
net_server_broadcast(NetServer *server, const guint8 *data, gsize len, gpointer exclude_sender)
{
    if (!server || !data || len == 0) return;
    
    if (server->is_udp) {
        /* UDP: 发送到所有peers (排除发送者) */
        GHashTableIter iter;
        gpointer key, value;
        int peer_count = g_hash_table_size(server->udp_peers);
        
        if (peer_count > 1) {
            /* 仅当有多个 peer 时才打日志 */
             // g_message("UDP广播: 向 %d 个客户端发送数据", peer_count);
        }
        
        g_hash_table_iter_init(&iter, server->udp_peers);
        while (g_hash_table_iter_next(&iter, &key, &value)) {
            UdpPeer *peer = (UdpPeer *)value;
            
            /* 排除发送者 */
            if (exclude_sender != NULL && exclude_sender == peer) {
                continue;
            }
            
            GError *error = NULL;
            g_socket_send_to(server->udp_socket, peer->address, (const gchar *)data, len, NULL, &error);
            if (error) {
                g_warning("UDP send failed to %s: %s", peer->address_str, error->message);
                g_error_free(error);
            }
        }
    } else {
        /* TCP: 发送到所有clients (排除发送者) */
        GList *iter = server->tcp_clients;
        while (iter) {
            TcpClientInfo *info = (TcpClientInfo *)iter->data;
            GList *next = iter->next;
            
            /* 排除发送者 */
            if (exclude_sender != NULL && exclude_sender == info) {
                iter = next;
                continue;
            }
            
            GError *error = NULL;
            gssize written = g_output_stream_write(info->output, data, len, NULL, &error);
            
            if (written < 0 || error) {
                g_warning("TCP send failed, removing client");
                server->tcp_clients = g_list_remove_link(server->tcp_clients, iter);
                tcp_client_info_free(info);
                g_list_free(iter);
                if (error) g_error_free(error);
            }
            
            iter = next;
        }
    }
}

int
net_server_get_client_count(NetServer *server)
{
    return server ? g_list_length(server->tcp_clients) : 0;
}

int
net_server_get_peer_count(NetServer *server)
{
    return server && server->udp_peers ? g_hash_table_size(server->udp_peers) : 0;
}
