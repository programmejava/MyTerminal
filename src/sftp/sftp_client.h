/*
 * MyTerminal - 串口终端程序
 * sftp_client.h - SFTP客户端API
 */

#ifndef SFTP_CLIENT_H
#define SFTP_CLIENT_H

#include <glib.h>
#include <gio/gio.h>
#include <libssh/libssh.h>
#include <libssh/sftp.h>

G_BEGIN_DECLS

/* 文件信息结构 */
typedef struct {
    char *name;           /* 文件名 */
    char *full_path;      /* 完整路径 */
    gboolean is_dir;      /* 是否是目录 */
    guint64 size;         /* 文件大小 */
    guint32 permissions;  /* 权限 (如 0755) */
    time_t mtime;         /* 修改时间 */
    char *owner;          /* 所有者 */
    char *group;          /* 所属组 */
} SftpFileInfo;

/* 进度回调 */
typedef void (*SftpProgressCallback)(guint64 bytes_transferred, guint64 total_bytes, gpointer user_data);

/* SFTP客户端 */
typedef struct _SftpClient SftpClient;

/* 创建/销毁客户端 */
SftpClient *sftp_client_new(ssh_session session);
void sftp_client_free(SftpClient *client);

/* 连接/断开 */
gboolean sftp_client_connect(SftpClient *client, GError **error);
void sftp_client_disconnect(SftpClient *client);
gboolean sftp_client_is_connected(SftpClient *client);

/* 目录操作 */
GPtrArray *sftp_client_list_dir(SftpClient *client, const char *path, GError **error);
gboolean sftp_client_mkdir(SftpClient *client, const char *path, GError **error);
gboolean sftp_client_rmdir(SftpClient *client, const char *path, GError **error);

/* 文件操作 */
gboolean sftp_client_download(SftpClient *client,
                              const char *remote_path,
                              const char *local_path,
                              SftpProgressCallback progress_cb,
                              gpointer user_data,
                              GCancellable *cancellable,
                              GError **error);

gboolean sftp_client_upload(SftpClient *client,
                            const char *local_path,
                            const char *remote_path,
                            SftpProgressCallback progress_cb,
                            gpointer user_data,
                            GCancellable *cancellable,
                            GError **error);

gboolean sftp_client_remove(SftpClient *client, const char *path, GError **error);
gboolean sftp_client_rename(SftpClient *client, const char *old_path, const char *new_path, GError **error);

/* 获取文件信息 */
SftpFileInfo *sftp_client_stat(SftpClient *client, const char *path, GError **error);

/* 获取当前目录 */
char *sftp_client_get_cwd(SftpClient *client);

/* 文件信息管理 */
void sftp_file_info_free(SftpFileInfo *info);
SftpFileInfo *sftp_file_info_copy(const SftpFileInfo *info);

/* 工具函数 */
char *sftp_format_size(guint64 size);
char *sftp_format_permissions(guint32 permissions);

G_END_DECLS

#endif /* SFTP_CLIENT_H */
