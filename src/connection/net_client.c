/*
 * MyTerminal - 串口终端程序
 * net_client.c - 网络客户端实现
 */

#include "net_client.h"

struct _NetClient {
    GSocketConnection *connection;
    GSocket *socket;
    GInputStream *input;
    GOutputStream *output;
    gboolean connected;
    gboolean is_udp;
};

NetClient *
net_client_new(void)
{
    NetClient *client = g_new0(NetClient, 1);
    return client;
}

void
net_client_free(NetClient *client)
{
    if (client) {
        net_client_disconnect(client);
        g_free(client);
    }
}

gboolean
net_client_connect_tcp(NetClient *client, const char *host, int port, GError **error)
{
    if (!client) return FALSE;
    
    net_client_disconnect(client);
    
    GSocketClient *socket_client = g_socket_client_new();
    
    /* Set timeout to 5 seconds to avoid indefinite blocking */
    g_socket_client_set_timeout(socket_client, 5);
    
    client->connection = g_socket_client_connect_to_host(socket_client, host, port, NULL, error);
    g_object_unref(socket_client);
    
    if (!client->connection) {
        return FALSE;
    }
    
    /* Set socket to non-blocking mode */
    GSocket *socket = g_socket_connection_get_socket(client->connection);
    if (socket) {
        g_socket_set_blocking(socket, FALSE);
    }
    
    client->input = g_io_stream_get_input_stream(G_IO_STREAM(client->connection));
    client->output = g_io_stream_get_output_stream(G_IO_STREAM(client->connection));
    client->connected = TRUE;
    client->is_udp = FALSE;
    
    return TRUE;
}

gboolean
net_client_connect_udp(NetClient *client, const char *host, int port, GError **error)
{
    if (!client) return FALSE;
    
    net_client_disconnect(client);
    
    GInetAddress *addr = g_inet_address_new_from_string(host);
    if (!addr) {
        GResolver *resolver = g_resolver_get_default();
        GList *addresses = g_resolver_lookup_by_name(resolver, host, NULL, error);
        if (addresses) {
            addr = G_INET_ADDRESS(g_object_ref(addresses->data));
            g_resolver_free_addresses(addresses);
        }
        g_object_unref(resolver);
    }
    
    if (!addr) return FALSE;
    
    GSocketAddress *sock_addr = g_inet_socket_address_new(addr, port);
    g_object_unref(addr);
    
    client->socket = g_socket_new(G_SOCKET_FAMILY_IPV4, G_SOCKET_TYPE_DATAGRAM, 
                                   G_SOCKET_PROTOCOL_UDP, error);
    if (!client->socket) {
        g_object_unref(sock_addr);
        return FALSE;
    }
    
    if (!g_socket_connect(client->socket, sock_addr, NULL, error)) {
        g_object_unref(sock_addr);
        g_object_unref(client->socket);
        client->socket = NULL;
        return FALSE;
    }
    
    g_object_unref(sock_addr);
    client->connected = TRUE;
    client->is_udp = TRUE;
    
    return TRUE;
}

void
net_client_disconnect(NetClient *client)
{
    if (!client) return;
    
    if (client->connection) {
        g_io_stream_close(G_IO_STREAM(client->connection), NULL, NULL);
        g_object_unref(client->connection);
        client->connection = NULL;
    }
    
    if (client->socket) {
        g_socket_close(client->socket, NULL);
        g_object_unref(client->socket);
        client->socket = NULL;
    }
    
    client->input = NULL;
    client->output = NULL;
    client->connected = FALSE;
}

gssize
net_client_read(NetClient *client, guint8 *buffer, gsize size)
{
    if (!client || !client->connected) return -1;
    
    if (client->is_udp && client->socket) {
        g_socket_set_blocking(client->socket, FALSE);
        return g_socket_receive(client->socket, (char *)buffer, size, NULL, NULL);
    } else if (client->input) {
        if (G_IS_POLLABLE_INPUT_STREAM(client->input)) {
            return g_pollable_input_stream_read_nonblocking(
                G_POLLABLE_INPUT_STREAM(client->input),
                buffer, size, NULL, NULL);
        } else {
             /* Fallback to blocking read if not pollable (should not happen for network) */
            return g_input_stream_read(client->input, buffer, size, NULL, NULL);
        }
    }
    
    return -1;
}

gssize
net_client_write(NetClient *client, const guint8 *buffer, gsize size)
{
    if (!client || !client->connected) return -1;
    
    if (client->is_udp && client->socket) {
        return g_socket_send(client->socket, (const char *)buffer, size, NULL, NULL);
    } else if (client->output) {
        if (G_IS_POLLABLE_OUTPUT_STREAM(client->output)) {
             return g_pollable_output_stream_write_nonblocking(
                G_POLLABLE_OUTPUT_STREAM(client->output),
                buffer, size, NULL, NULL);
        } else {
            return g_output_stream_write(client->output, buffer, size, NULL, NULL);
        }
    }
    
    return -1;
}

gboolean
net_client_is_connected(NetClient *client)
{
    return client && client->connected;
}
