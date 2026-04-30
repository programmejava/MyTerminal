/*
 * MyTerminal - 串口终端程序
 * ssh_tunnel.c - SSH端口转发/隧道管理实现
 */

#include "ssh_tunnel.h"
#include <libssh/callbacks.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>

/* 隧道实例结构体 */
struct _SshTunnel {
    ssh_session session;
    SshTunnelConfig *config;
    SshTunnelState state;
    char *error_message;
    
    /* 回调 */
    SshTunnelStateCallback state_callback;
    gpointer callback_user_data;
    
    /* 本地监听Socket */
    int listen_fd;
    GIOChannel *listen_channel;
    guint listen_source_id;
    
    /* 活动连接列表 */
    GPtrArray *connections;
    
    /* 取消标志 */
    GCancellable *cancellable;
};

/* 连接结构体 (一个转发连接) */
typedef struct {
    SshTunnel *tunnel;
    int client_fd;
    ssh_channel channel;
    GIOChannel *client_channel;
    guint client_source_id;
    guint channel_source_id;
} TunnelConnection;

/* 隧道管理器 */
struct _SshTunnelManager {
    ssh_session session;
    GPtrArray *tunnels;  /* Array of SshTunnel* */
};

/* Forward declarations */
static gboolean on_client_connect(GIOChannel *source, GIOCondition condition, gpointer data);
static void tunnel_connection_free(TunnelConnection *conn);
static void set_tunnel_state(SshTunnel *tunnel, SshTunnelState state, const char *message);

/* ============== 配置管理 ============== */

SshTunnelConfig *
ssh_tunnel_config_new(void)
{
    SshTunnelConfig *config = g_new0(SshTunnelConfig, 1);
    config->type = SSH_TUNNEL_LOCAL;
    config->local_port = 0;
    config->remote_host = NULL;
    config->remote_port = 0;
    config->name = NULL;
    return config;
}

void
ssh_tunnel_config_free(SshTunnelConfig *config)
{
    if (!config) return;
    g_free(config->remote_host);
    g_free(config->name);
    g_free(config);
}

SshTunnelConfig *
ssh_tunnel_config_copy(const SshTunnelConfig *config)
{
    if (!config) return NULL;
    SshTunnelConfig *copy = g_new0(SshTunnelConfig, 1);
    copy->type = config->type;
    copy->local_port = config->local_port;
    copy->remote_host = g_strdup(config->remote_host);
    copy->remote_port = config->remote_port;
    copy->name = g_strdup(config->name);
    return copy;
}

/* ============== 隧道实例 ============== */

SshTunnel *
ssh_tunnel_new(ssh_session session, const SshTunnelConfig *config)
{
    g_return_val_if_fail(session != NULL, NULL);
    g_return_val_if_fail(config != NULL, NULL);
    
    SshTunnel *tunnel = g_new0(SshTunnel, 1);
    tunnel->session = session;
    tunnel->config = ssh_tunnel_config_copy(config);
    tunnel->state = SSH_TUNNEL_STATE_STOPPED;
    tunnel->error_message = NULL;
    tunnel->listen_fd = -1;
    tunnel->connections = g_ptr_array_new_with_free_func((GDestroyNotify)tunnel_connection_free);
    tunnel->cancellable = g_cancellable_new();
    
    return tunnel;
}

void
ssh_tunnel_free(SshTunnel *tunnel)
{
    if (!tunnel) return;
    
    ssh_tunnel_stop(tunnel);
    
    g_cancellable_cancel(tunnel->cancellable);
    g_object_unref(tunnel->cancellable);
    
    g_ptr_array_unref(tunnel->connections);
    ssh_tunnel_config_free(tunnel->config);
    g_free(tunnel->error_message);
    g_free(tunnel);
}

static void
set_tunnel_state(SshTunnel *tunnel, SshTunnelState state, const char *message)
{
    tunnel->state = state;
    g_free(tunnel->error_message);
    tunnel->error_message = message ? g_strdup(message) : NULL;
    
    if (tunnel->state_callback) {
        tunnel->state_callback(tunnel, state, message, tunnel->callback_user_data);
    }
}

/* 连接清理 */
static void
tunnel_connection_free(TunnelConnection *conn)
{
    if (!conn) return;
    
    if (conn->client_source_id > 0) {
        g_source_remove(conn->client_source_id);
    }
    if (conn->channel_source_id > 0) {
        g_source_remove(conn->channel_source_id);
    }
    if (conn->client_channel) {
        g_io_channel_shutdown(conn->client_channel, FALSE, NULL);
        g_io_channel_unref(conn->client_channel);
    }
    if (conn->channel) {
        ssh_channel_close(conn->channel);
        ssh_channel_free(conn->channel);
    }
    if (conn->client_fd >= 0) {
        close(conn->client_fd);
    }
    
    g_free(conn);
}

/* 客户端数据处理 - 从本地客户端读取并发送到SSH channel */
static gboolean
on_client_data(GIOChannel *source G_GNUC_UNUSED, GIOCondition condition, gpointer data)
{
    TunnelConnection *conn = (TunnelConnection *)data;
    
    if (condition & (G_IO_HUP | G_IO_ERR | G_IO_NVAL)) {
        /* 连接关闭或错误 */
        g_ptr_array_remove(conn->tunnel->connections, conn);
        return G_SOURCE_REMOVE;
    }
    
    if (condition & G_IO_IN) {
        char buffer[4096];
        ssize_t n = read(conn->client_fd, buffer, sizeof(buffer));
        
        if (n <= 0) {
            g_ptr_array_remove(conn->tunnel->connections, conn);
            return G_SOURCE_REMOVE;
        }
        
        /* 发送到SSH channel */
        int written = ssh_channel_write(conn->channel, buffer, n);
        if (written < 0) {
            g_warning("SSH channel write error");
            g_ptr_array_remove(conn->tunnel->connections, conn);
            return G_SOURCE_REMOVE;
        }
    }
    
    return G_SOURCE_CONTINUE;
}

/* SSH channel数据处理 - 从channel读取并发送到本地客户端 */
static gboolean
poll_ssh_channel(gpointer data)
{
    TunnelConnection *conn = (TunnelConnection *)data;
    
    if (!conn->channel || !ssh_channel_is_open(conn->channel)) {
        g_ptr_array_remove(conn->tunnel->connections, conn);
        return G_SOURCE_REMOVE;
    }
    
    /* 检查是否有数据可读 */
    int available = ssh_channel_poll(conn->channel, 0);
    if (available > 0) {
        char buffer[4096];
        int n = ssh_channel_read_nonblocking(conn->channel, buffer, 
                                             MIN(available, (int)sizeof(buffer)), 0);
        if (n > 0) {
            /* 发送到本地客户端 */
            ssize_t written = write(conn->client_fd, buffer, n);
            if (written < 0) {
                g_warning("Client write error: %s", strerror(errno));
            }
        }
    } else if (available < 0) {
        g_ptr_array_remove(conn->tunnel->connections, conn);
        return G_SOURCE_REMOVE;
    }
    
    /* 检查channel是否已关闭 */
    if (ssh_channel_is_eof(conn->channel)) {
        g_ptr_array_remove(conn->tunnel->connections, conn);
        return G_SOURCE_REMOVE;
    }
    
    return G_SOURCE_CONTINUE;
}

/* 处理新的客户端连接 */
static gboolean
on_client_connect(GIOChannel *source G_GNUC_UNUSED, GIOCondition condition, gpointer data)
{
    SshTunnel *tunnel = (SshTunnel *)data;
    
    if (condition & (G_IO_HUP | G_IO_ERR | G_IO_NVAL)) {
        set_tunnel_state(tunnel, SSH_TUNNEL_STATE_ERROR, "Listen socket error");
        return G_SOURCE_REMOVE;
    }
    
    if (condition & G_IO_IN) {
        struct sockaddr_in addr;
        socklen_t addr_len = sizeof(addr);
        
        int client_fd = accept(tunnel->listen_fd, (struct sockaddr *)&addr, &addr_len);
        if (client_fd < 0) {
            g_warning("Accept failed: %s", strerror(errno));
            return G_SOURCE_CONTINUE;
        }
        
        /* 设置非阻塞 */
        fcntl(client_fd, F_SETFL, O_NONBLOCK);
        
        /* 打开SSH channel */
        ssh_channel channel = ssh_channel_new(tunnel->session);
        if (!channel) {
            g_warning("Failed to create SSH channel");
            close(client_fd);
            return G_SOURCE_CONTINUE;
        }
        
        int rc = ssh_channel_open_forward(channel,
                                          tunnel->config->remote_host,
                                          tunnel->config->remote_port,
                                          "localhost",
                                          tunnel->config->local_port);
        if (rc != SSH_OK) {
            g_warning("Failed to open forward channel: %s", ssh_get_error(tunnel->session));
            ssh_channel_free(channel);
            close(client_fd);
            return G_SOURCE_CONTINUE;
        }
        
        /* 创建连接记录 */
        TunnelConnection *conn = g_new0(TunnelConnection, 1);
        conn->tunnel = tunnel;
        conn->client_fd = client_fd;
        conn->channel = channel;
        
        /* 设置客户端IO监听 */
        conn->client_channel = g_io_channel_unix_new(client_fd);
        g_io_channel_set_encoding(conn->client_channel, NULL, NULL);
        conn->client_source_id = g_io_add_watch(conn->client_channel,
                                                G_IO_IN | G_IO_HUP | G_IO_ERR,
                                                on_client_data, conn);
        
        /* 设置SSH channel轮询 */
        conn->channel_source_id = g_timeout_add(50, poll_ssh_channel, conn);
        
        g_ptr_array_add(tunnel->connections, conn);
        
        g_message("Tunnel connection established: localhost:%d -> %s:%d",
                  tunnel->config->local_port,
                  tunnel->config->remote_host,
                  tunnel->config->remote_port);
    }
    
    return G_SOURCE_CONTINUE;
}

/* 启动隧道 */
gboolean
ssh_tunnel_start(SshTunnel *tunnel, GError **error)
{
    g_return_val_if_fail(tunnel != NULL, FALSE);
    
    if (tunnel->state == SSH_TUNNEL_STATE_RUNNING) {
        return TRUE;
    }
    
    set_tunnel_state(tunnel, SSH_TUNNEL_STATE_STARTING, NULL);
    
    if (tunnel->config->type == SSH_TUNNEL_LOCAL) {
        /* 本地转发 - 监听本地端口 */
        tunnel->listen_fd = socket(AF_INET, SOCK_STREAM, 0);
        if (tunnel->listen_fd < 0) {
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                        "Failed to create socket: %s", strerror(errno));
            set_tunnel_state(tunnel, SSH_TUNNEL_STATE_ERROR, strerror(errno));
            return FALSE;
        }
        
        /* 允许端口复用 */
        int opt = 1;
        setsockopt(tunnel->listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
        
        struct sockaddr_in addr = {0};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = htons(tunnel->config->local_port);
        
        if (bind(tunnel->listen_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                        "Failed to bind port %d: %s", tunnel->config->local_port, strerror(errno));
            set_tunnel_state(tunnel, SSH_TUNNEL_STATE_ERROR, strerror(errno));
            close(tunnel->listen_fd);
            tunnel->listen_fd = -1;
            return FALSE;
        }
        
        if (listen(tunnel->listen_fd, 5) < 0) {
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                        "Failed to listen: %s", strerror(errno));
            set_tunnel_state(tunnel, SSH_TUNNEL_STATE_ERROR, strerror(errno));
            close(tunnel->listen_fd);
            tunnel->listen_fd = -1;
            return FALSE;
        }
        
        /* 设置非阻塞 */
        fcntl(tunnel->listen_fd, F_SETFL, O_NONBLOCK);
        
        /* 设置IO监听 */
        tunnel->listen_channel = g_io_channel_unix_new(tunnel->listen_fd);
        tunnel->listen_source_id = g_io_add_watch(tunnel->listen_channel,
                                                  G_IO_IN | G_IO_HUP | G_IO_ERR,
                                                  on_client_connect, tunnel);
        
        g_message("SSH tunnel started: localhost:%d -> %s:%d",
                  tunnel->config->local_port,
                  tunnel->config->remote_host,
                  tunnel->config->remote_port);
        
        set_tunnel_state(tunnel, SSH_TUNNEL_STATE_RUNNING, NULL);
        return TRUE;
    }
    
    /* TODO: 实现远程转发和动态转发 */
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
                "Tunnel type not yet implemented");
    set_tunnel_state(tunnel, SSH_TUNNEL_STATE_ERROR, "Not implemented");
    return FALSE;
}

void
ssh_tunnel_stop(SshTunnel *tunnel)
{
    if (!tunnel) return;
    
    /* 停止监听 */
    if (tunnel->listen_source_id > 0) {
        g_source_remove(tunnel->listen_source_id);
        tunnel->listen_source_id = 0;
    }
    if (tunnel->listen_channel) {
        g_io_channel_shutdown(tunnel->listen_channel, FALSE, NULL);
        g_io_channel_unref(tunnel->listen_channel);
        tunnel->listen_channel = NULL;
    }
    if (tunnel->listen_fd >= 0) {
        close(tunnel->listen_fd);
        tunnel->listen_fd = -1;
    }
    
    /* 关闭所有连接 */
    g_ptr_array_set_size(tunnel->connections, 0);
    
    set_tunnel_state(tunnel, SSH_TUNNEL_STATE_STOPPED, NULL);
}

SshTunnelState
ssh_tunnel_get_state(SshTunnel *tunnel)
{
    g_return_val_if_fail(tunnel != NULL, SSH_TUNNEL_STATE_STOPPED);
    return tunnel->state;
}

const char *
ssh_tunnel_get_error_message(SshTunnel *tunnel)
{
    g_return_val_if_fail(tunnel != NULL, NULL);
    return tunnel->error_message;
}

void
ssh_tunnel_set_state_callback(SshTunnel *tunnel, SshTunnelStateCallback callback, gpointer user_data)
{
    g_return_if_fail(tunnel != NULL);
    tunnel->state_callback = callback;
    tunnel->callback_user_data = user_data;
}

const SshTunnelConfig *
ssh_tunnel_get_config(SshTunnel *tunnel)
{
    g_return_val_if_fail(tunnel != NULL, NULL);
    return tunnel->config;
}

/* ============== 隧道管理器 ============== */

SshTunnelManager *
ssh_tunnel_manager_new(ssh_session session)
{
    g_return_val_if_fail(session != NULL, NULL);
    
    SshTunnelManager *manager = g_new0(SshTunnelManager, 1);
    manager->session = session;
    manager->tunnels = g_ptr_array_new_with_free_func((GDestroyNotify)ssh_tunnel_free);
    
    return manager;
}

void
ssh_tunnel_manager_free(SshTunnelManager *manager)
{
    if (!manager) return;
    
    ssh_tunnel_manager_stop_all(manager);
    g_ptr_array_unref(manager->tunnels);
    g_free(manager);
}

gboolean
ssh_tunnel_manager_add(SshTunnelManager *manager, const SshTunnelConfig *config, GError **error)
{
    g_return_val_if_fail(manager != NULL, FALSE);
    g_return_val_if_fail(config != NULL, FALSE);
    
    SshTunnel *tunnel = ssh_tunnel_new(manager->session, config);
    if (!ssh_tunnel_start(tunnel, error)) {
        ssh_tunnel_free(tunnel);
        return FALSE;
    }
    
    g_ptr_array_add(manager->tunnels, tunnel);
    return TRUE;
}

gboolean
ssh_tunnel_manager_remove(SshTunnelManager *manager, int local_port)
{
    g_return_val_if_fail(manager != NULL, FALSE);
    
    for (guint i = 0; i < manager->tunnels->len; i++) {
        SshTunnel *tunnel = g_ptr_array_index(manager->tunnels, i);
        if (tunnel->config->local_port == local_port) {
            g_ptr_array_remove_index(manager->tunnels, i);
            return TRUE;
        }
    }
    
    return FALSE;
}

void
ssh_tunnel_manager_stop_all(SshTunnelManager *manager)
{
    if (!manager) return;
    g_ptr_array_set_size(manager->tunnels, 0);
}

GPtrArray *
ssh_tunnel_manager_get_tunnels(SshTunnelManager *manager)
{
    g_return_val_if_fail(manager != NULL, NULL);
    return manager->tunnels;
}
