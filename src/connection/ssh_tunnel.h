/*
 * MyTerminal - 串口终端程序
 * ssh_tunnel.h - SSH端口转发/隧道管理
 */

#ifndef SSH_TUNNEL_H
#define SSH_TUNNEL_H

#include <glib.h>
#include <gio/gio.h>
#include <libssh/libssh.h>

G_BEGIN_DECLS

/* 隧道类型 */
typedef enum {
    SSH_TUNNEL_LOCAL,      /* 本地转发: -L local:host:remote */
    SSH_TUNNEL_REMOTE,     /* 远程转发: -R remote:host:local */
    SSH_TUNNEL_DYNAMIC     /* 动态转发 (SOCKS5): -D local */
} SshTunnelType;

/* 隧道状态 */
typedef enum {
    SSH_TUNNEL_STATE_STOPPED,
    SSH_TUNNEL_STATE_STARTING,
    SSH_TUNNEL_STATE_RUNNING,
    SSH_TUNNEL_STATE_ERROR
} SshTunnelState;

/* 隧道配置 */
typedef struct {
    SshTunnelType type;
    
    /* 本地端口 (所有类型都需要) */
    int local_port;
    
    /* 远程主机/端口 (非动态隧道) */
    char *remote_host;
    int remote_port;
    
    /* 描述/名称 */
    char *name;
} SshTunnelConfig;

/* 隧道实例 */
typedef struct _SshTunnel SshTunnel;

/* 回调函数 */
typedef void (*SshTunnelStateCallback)(SshTunnel *tunnel, SshTunnelState state, const char *message, gpointer user_data);

/* 创建隧道配置 */
SshTunnelConfig *ssh_tunnel_config_new(void);
void ssh_tunnel_config_free(SshTunnelConfig *config);
SshTunnelConfig *ssh_tunnel_config_copy(const SshTunnelConfig *config);

/* 创建/销毁隧道 */
SshTunnel *ssh_tunnel_new(ssh_session session, const SshTunnelConfig *config);
void ssh_tunnel_free(SshTunnel *tunnel);

/* 启动/停止隧道 */
gboolean ssh_tunnel_start(SshTunnel *tunnel, GError **error);
void ssh_tunnel_stop(SshTunnel *tunnel);

/* 状态查询 */
SshTunnelState ssh_tunnel_get_state(SshTunnel *tunnel);
const char *ssh_tunnel_get_error_message(SshTunnel *tunnel);

/* 设置状态回调 */
void ssh_tunnel_set_state_callback(SshTunnel *tunnel, SshTunnelStateCallback callback, gpointer user_data);

/* 获取配置 */
const SshTunnelConfig *ssh_tunnel_get_config(SshTunnel *tunnel);

/* 隧道管理器 - 管理一个SSH会话的所有隧道 */
typedef struct _SshTunnelManager SshTunnelManager;

SshTunnelManager *ssh_tunnel_manager_new(ssh_session session);
void ssh_tunnel_manager_free(SshTunnelManager *manager);

gboolean ssh_tunnel_manager_add(SshTunnelManager *manager, const SshTunnelConfig *config, GError **error);
gboolean ssh_tunnel_manager_remove(SshTunnelManager *manager, int local_port);
void ssh_tunnel_manager_stop_all(SshTunnelManager *manager);

GPtrArray *ssh_tunnel_manager_get_tunnels(SshTunnelManager *manager);

G_END_DECLS

#endif /* SSH_TUNNEL_H */
