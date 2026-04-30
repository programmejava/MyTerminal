/*
 * MyTerminal - 串口终端程序
 * sftp_client.c - SFTP客户端实现
 */

#include "sftp_client.h"
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#define SFTP_BUFFER_SIZE 32768

struct _SftpClient {
    ssh_session ssh;
    sftp_session sftp;
    char *cwd;
};

/* ============== 文件信息管理 ============== */

void
sftp_file_info_free(SftpFileInfo *info)
{
    if (!info) return;
    g_free(info->name);
    g_free(info->full_path);
    g_free(info->owner);
    g_free(info->group);
    g_free(info);
}

SftpFileInfo *
sftp_file_info_copy(const SftpFileInfo *info)
{
    if (!info) return NULL;
    SftpFileInfo *copy = g_new0(SftpFileInfo, 1);
    copy->name = g_strdup(info->name);
    copy->full_path = g_strdup(info->full_path);
    copy->is_dir = info->is_dir;
    copy->size = info->size;
    copy->permissions = info->permissions;
    copy->mtime = info->mtime;
    copy->owner = g_strdup(info->owner);
    copy->group = g_strdup(info->group);
    return copy;
}

/* ============== 客户端管理 ============== */

SftpClient *
sftp_client_new(ssh_session session)
{
    g_return_val_if_fail(session != NULL, NULL);
    
    SftpClient *client = g_new0(SftpClient, 1);
    client->ssh = session;
    client->sftp = NULL;
    client->cwd = g_strdup("/");
    
    return client;
}

void
sftp_client_free(SftpClient *client)
{
    if (!client) return;
    
    sftp_client_disconnect(client);
    g_free(client->cwd);
    g_free(client);
}

gboolean
sftp_client_connect(SftpClient *client, GError **error)
{
    g_return_val_if_fail(client != NULL, FALSE);
    
    if (client->sftp) {
        return TRUE; /* Already connected */
    }
    
    /* SFTP requires blocking mode during initialization */
    /* Save current blocking state and set to blocking */
    ssh_set_blocking(client->ssh, 1);
    
    client->sftp = sftp_new(client->ssh);
    if (!client->sftp) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Failed to create SFTP session: %s", ssh_get_error(client->ssh));
        /* Restore non-blocking mode */
        ssh_set_blocking(client->ssh, 0);
        return FALSE;
    }
    
    int rc = sftp_init(client->sftp);
    if (rc != SSH_OK) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Failed to initialize SFTP: %s (code=%d)", ssh_get_error(client->ssh), sftp_get_error(client->sftp));
        sftp_free(client->sftp);
        client->sftp = NULL;
        /* Restore non-blocking mode */
        ssh_set_blocking(client->ssh, 0);
        return FALSE;
    }
    
    /* Restore non-blocking mode */
    ssh_set_blocking(client->ssh, 0);
    
    g_message("SFTP session connected successfully");
    return TRUE;
}

void
sftp_client_disconnect(SftpClient *client)
{
    if (!client || !client->sftp) return;
    
    sftp_free(client->sftp);
    client->sftp = NULL;
}

gboolean
sftp_client_is_connected(SftpClient *client)
{
    return client && client->sftp;
}

/* ============== 目录操作 ============== */

GPtrArray *
sftp_client_list_dir(SftpClient *client, const char *path, GError **error)
{
    g_return_val_if_fail(client != NULL && client->sftp != NULL, NULL);
    g_return_val_if_fail(path != NULL, NULL);
    
    /* Set blocking mode for SFTP operation */
    ssh_set_blocking(client->ssh, 1);
    
    sftp_dir dir = sftp_opendir(client->sftp, path);
    if (!dir) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Failed to open directory '%s': %s", path, ssh_get_error(client->ssh));
        ssh_set_blocking(client->ssh, 0);
        return NULL;
    }
    
    GPtrArray *files = g_ptr_array_new_with_free_func((GDestroyNotify)sftp_file_info_free);
    
    sftp_attributes attrs;
    while ((attrs = sftp_readdir(client->sftp, dir)) != NULL) {
        /* Skip . and .. */
        if (g_strcmp0(attrs->name, ".") == 0 || g_strcmp0(attrs->name, "..") == 0) {
            sftp_attributes_free(attrs);
            continue;
        }
        
        SftpFileInfo *info = g_new0(SftpFileInfo, 1);
        info->name = g_strdup(attrs->name);
        info->full_path = g_build_filename(path, attrs->name, NULL);
        info->is_dir = (attrs->type == SSH_FILEXFER_TYPE_DIRECTORY);
        info->size = attrs->size;
        info->permissions = attrs->permissions;
        info->mtime = attrs->mtime;
        info->owner = g_strdup_printf("%u", attrs->uid);
        info->group = g_strdup_printf("%u", attrs->gid);
        
        g_ptr_array_add(files, info);
        sftp_attributes_free(attrs);
    }
    
    sftp_closedir(dir);
    
    /* Restore non-blocking mode */
    ssh_set_blocking(client->ssh, 0);
    
    return files;
}

gboolean
sftp_client_mkdir(SftpClient *client, const char *path, GError **error)
{
    g_return_val_if_fail(client != NULL && client->sftp != NULL, FALSE);
    g_return_val_if_fail(path != NULL, FALSE);
    
    int rc = sftp_mkdir(client->sftp, path, S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH);
    if (rc != SSH_OK) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Failed to create directory '%s': %s", path, ssh_get_error(client->ssh));
        return FALSE;
    }
    return TRUE;
}

gboolean
sftp_client_rmdir(SftpClient *client, const char *path, GError **error)
{
    g_return_val_if_fail(client != NULL && client->sftp != NULL, FALSE);
    g_return_val_if_fail(path != NULL, FALSE);
    
    int rc = sftp_rmdir(client->sftp, path);
    if (rc != SSH_OK) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Failed to remove directory '%s': %s", path, ssh_get_error(client->ssh));
        return FALSE;
    }
    return TRUE;
}

/* ============== 文件操作 ============== */

gboolean
sftp_client_download(SftpClient *client,
                     const char *remote_path,
                     const char *local_path,
                     SftpProgressCallback progress_cb,
                     gpointer user_data,
                     GCancellable *cancellable,
                     GError **error)
{
    g_return_val_if_fail(client != NULL && client->sftp != NULL, FALSE);
    g_return_val_if_fail(remote_path != NULL && local_path != NULL, FALSE);
    
    /* Set blocking mode for file transfer */
    ssh_set_blocking(client->ssh, 1);
    
    /* Open remote file */
    sftp_file remote = sftp_open(client->sftp, remote_path, O_RDONLY, 0);
    if (!remote) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Failed to open remote file '%s': %s", remote_path, ssh_get_error(client->ssh));
        return FALSE;
    }
    
    /* Get file size */
    sftp_attributes attrs = sftp_fstat(remote);
    guint64 total_size = attrs ? attrs->size : 0;
    sftp_attributes_free(attrs);
    
    /* Open local file */
    int local_fd = open(local_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (local_fd < 0) {
        g_set_error(error, G_IO_ERROR, g_io_error_from_errno(errno),
                    "Failed to create local file '%s': %s", local_path, strerror(errno));
        sftp_close(remote);
        return FALSE;
    }
    
    /* Transfer */
    guint8 buffer[SFTP_BUFFER_SIZE];
    guint64 bytes_read_total = 0;
    ssize_t bytes_read;
    
    while ((bytes_read = sftp_read(remote, buffer, sizeof(buffer))) > 0) {
        if (cancellable && g_cancellable_is_cancelled(cancellable)) {
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_CANCELLED, "Download cancelled");
            close(local_fd);
            sftp_close(remote);
            unlink(local_path);
            return FALSE;
        }
        
        ssize_t written = write(local_fd, buffer, bytes_read);
        if (written != bytes_read) {
            g_set_error(error, G_IO_ERROR, g_io_error_from_errno(errno),
                        "Failed to write local file: %s", strerror(errno));
            close(local_fd);
            sftp_close(remote);
            return FALSE;
        }
        
        bytes_read_total += bytes_read;
        
        if (progress_cb) {
            progress_cb(bytes_read_total, total_size, user_data);
        }
    }
    
    if (bytes_read < 0) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Error reading remote file: %s", ssh_get_error(client->ssh));
        close(local_fd);
        sftp_close(remote);
        return FALSE;
    }
    
    close(local_fd);
    sftp_close(remote);
    
    /* Restore non-blocking mode */
    ssh_set_blocking(client->ssh, 0);
    
    g_message("Downloaded %s -> %s (%lu bytes)", remote_path, local_path, bytes_read_total);
    return TRUE;
}

gboolean
sftp_client_upload(SftpClient *client,
                   const char *local_path,
                   const char *remote_path,
                   SftpProgressCallback progress_cb,
                   gpointer user_data,
                   GCancellable *cancellable,
                   GError **error)
{
    g_return_val_if_fail(client != NULL && client->sftp != NULL, FALSE);
    g_return_val_if_fail(local_path != NULL && remote_path != NULL, FALSE);
    
    /* Set blocking mode for file transfer */
    ssh_set_blocking(client->ssh, 1);
    
    /* Get local file size */
    struct stat st;
    if (stat(local_path, &st) < 0) {
        g_set_error(error, G_IO_ERROR, g_io_error_from_errno(errno),
                    "Failed to stat local file '%s': %s", local_path, strerror(errno));
        return FALSE;
    }
    guint64 total_size = st.st_size;
    
    /* Open local file */
    int local_fd = open(local_path, O_RDONLY);
    if (local_fd < 0) {
        g_set_error(error, G_IO_ERROR, g_io_error_from_errno(errno),
                    "Failed to open local file '%s': %s", local_path, strerror(errno));
        return FALSE;
    }
    
    /* Open remote file */
    sftp_file remote = sftp_open(client->sftp, remote_path,
                                 O_WRONLY | O_CREAT | O_TRUNC,
                                 S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH);
    if (!remote) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Failed to create remote file '%s': %s", remote_path, ssh_get_error(client->ssh));
        close(local_fd);
        return FALSE;
    }
    
    /* Transfer */
    guint8 buffer[SFTP_BUFFER_SIZE];
    guint64 bytes_written_total = 0;
    ssize_t bytes_read;
    
    while ((bytes_read = read(local_fd, buffer, sizeof(buffer))) > 0) {
        if (cancellable && g_cancellable_is_cancelled(cancellable)) {
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_CANCELLED, "Upload cancelled");
            close(local_fd);
            sftp_close(remote);
            return FALSE;
        }
        
        ssize_t written = sftp_write(remote, buffer, bytes_read);
        if (written != bytes_read) {
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                        "Failed to write remote file: %s", ssh_get_error(client->ssh));
            close(local_fd);
            sftp_close(remote);
            return FALSE;
        }
        
        bytes_written_total += written;
        
        if (progress_cb) {
            progress_cb(bytes_written_total, total_size, user_data);
        }
    }
    
    if (bytes_read < 0) {
        g_set_error(error, G_IO_ERROR, g_io_error_from_errno(errno),
                    "Error reading local file: %s", strerror(errno));
        close(local_fd);
        sftp_close(remote);
        return FALSE;
    }
    
    close(local_fd);
    sftp_close(remote);
    
    /* Restore non-blocking mode */
    ssh_set_blocking(client->ssh, 0);
    
    g_message("Uploaded %s -> %s (%lu bytes)", local_path, remote_path, bytes_written_total);
    return TRUE;
}

gboolean
sftp_client_remove(SftpClient *client, const char *path, GError **error)
{
    g_return_val_if_fail(client != NULL && client->sftp != NULL, FALSE);
    g_return_val_if_fail(path != NULL, FALSE);
    
    int rc = sftp_unlink(client->sftp, path);
    if (rc != SSH_OK) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Failed to remove file '%s': %s", path, ssh_get_error(client->ssh));
        return FALSE;
    }
    return TRUE;
}

gboolean
sftp_client_rename(SftpClient *client, const char *old_path, const char *new_path, GError **error)
{
    g_return_val_if_fail(client != NULL && client->sftp != NULL, FALSE);
    g_return_val_if_fail(old_path != NULL && new_path != NULL, FALSE);
    
    int rc = sftp_rename(client->sftp, old_path, new_path);
    if (rc != SSH_OK) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Failed to rename '%s' to '%s': %s", old_path, new_path, ssh_get_error(client->ssh));
        return FALSE;
    }
    return TRUE;
}

SftpFileInfo *
sftp_client_stat(SftpClient *client, const char *path, GError **error)
{
    g_return_val_if_fail(client != NULL && client->sftp != NULL, NULL);
    g_return_val_if_fail(path != NULL, NULL);
    
    sftp_attributes attrs = sftp_stat(client->sftp, path);
    if (!attrs) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Failed to stat '%s': %s", path, ssh_get_error(client->ssh));
        return NULL;
    }
    
    SftpFileInfo *info = g_new0(SftpFileInfo, 1);
    info->name = g_path_get_basename(path);
    info->full_path = g_strdup(path);
    info->is_dir = (attrs->type == SSH_FILEXFER_TYPE_DIRECTORY);
    info->size = attrs->size;
    info->permissions = attrs->permissions;
    info->mtime = attrs->mtime;
    info->owner = g_strdup_printf("%u", attrs->uid);
    info->group = g_strdup_printf("%u", attrs->gid);
    
    sftp_attributes_free(attrs);
    return info;
}

char *
sftp_client_get_cwd(SftpClient *client)
{
    g_return_val_if_fail(client != NULL, NULL);
    return g_strdup(client->cwd);
}

/* ============== 工具函数 ============== */

char *
sftp_format_size(guint64 size)
{
    if (size < 1024) {
        return g_strdup_printf("%lu B", size);
    } else if (size < 1024 * 1024) {
        return g_strdup_printf("%.1f KB", size / 1024.0);
    } else if (size < 1024 * 1024 * 1024) {
        return g_strdup_printf("%.1f MB", size / (1024.0 * 1024));
    } else {
        return g_strdup_printf("%.1f GB", size / (1024.0 * 1024 * 1024));
    }
}

char *
sftp_format_permissions(guint32 permissions)
{
    char *str = g_new(char, 11);
    str[0] = (permissions & S_IFDIR) ? 'd' : '-';
    str[1] = (permissions & S_IRUSR) ? 'r' : '-';
    str[2] = (permissions & S_IWUSR) ? 'w' : '-';
    str[3] = (permissions & S_IXUSR) ? 'x' : '-';
    str[4] = (permissions & S_IRGRP) ? 'r' : '-';
    str[5] = (permissions & S_IWGRP) ? 'w' : '-';
    str[6] = (permissions & S_IXGRP) ? 'x' : '-';
    str[7] = (permissions & S_IROTH) ? 'r' : '-';
    str[8] = (permissions & S_IWOTH) ? 'w' : '-';
    str[9] = (permissions & S_IXOTH) ? 'x' : '-';
    str[10] = '\0';
    return str;
}
