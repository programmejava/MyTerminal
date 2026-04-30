/*
 * MyTerminal - 串口终端程序
 * net_server.h - 网络服务器头文件
 */

#ifndef MY_TERMINAL_NET_SERVER_H
#define MY_TERMINAL_NET_SERVER_H

#include <gio/gio.h>

G_BEGIN_DECLS

typedef struct _NetServer NetServer;

typedef void (*NetServerDataCallback)(NetServer *server, const guint8 *data, gsize len, gpointer sender, gpointer user_data);

NetServer *net_server_new(void);
void net_server_free(NetServer *server);

gboolean net_server_start_tcp(NetServer *server, int port, GError **error);
gboolean net_server_start_udp(NetServer *server, const char *local_ip, int port, gboolean auto_approve, GError **error);
void net_server_stop(NetServer *server);

void net_server_set_data_callback(NetServer *server, NetServerDataCallback callback, gpointer user_data);
void net_server_broadcast(NetServer *server, const guint8 *data, gsize len, gpointer exclude_sender);
int net_server_get_client_count(NetServer *server);
int net_server_get_peer_count(NetServer *server);

G_END_DECLS

#endif /* MY_TERMINAL_NET_SERVER_H */
