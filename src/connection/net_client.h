/*
 * MyTerminal - 串口终端程序
 * net_client.h - 网络客户端头文件
 */

#ifndef MY_TERMINAL_NET_CLIENT_H
#define MY_TERMINAL_NET_CLIENT_H

#include <gio/gio.h>

G_BEGIN_DECLS

typedef struct _NetClient NetClient;

NetClient *net_client_new(void);
void net_client_free(NetClient *client);

gboolean net_client_connect_tcp(NetClient *client, const char *host, int port, GError **error);
gboolean net_client_connect_udp(NetClient *client, const char *host, int port, GError **error);
void net_client_disconnect(NetClient *client);

gssize net_client_read(NetClient *client, guint8 *buffer, gsize size);
gssize net_client_write(NetClient *client, const guint8 *buffer, gsize size);
gboolean net_client_is_connected(NetClient *client);

G_END_DECLS

#endif /* MY_TERMINAL_NET_CLIENT_H */
