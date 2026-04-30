/*
 * MyTerminal - 串口终端程序
 * sftp_panel.h - SFTP文件浏览器面板
 */

#ifndef SFTP_PANEL_H
#define SFTP_PANEL_H

#include <gtk/gtk.h>
#include "../sftp/sftp_client.h"

G_BEGIN_DECLS

#define SFTP_PANEL_TYPE (sftp_panel_get_type())
G_DECLARE_FINAL_TYPE(SftpPanel, sftp_panel, SFTP, PANEL, GtkBox)

/* 创建SFTP面板 */
GtkWidget *sftp_panel_new(void);

/* 使用现有session连接 (已废弃 - 会阻塞终端) */
gboolean sftp_panel_connect(SftpPanel *self, ssh_session session, GError **error);

/* 使用凭据连接 (创建独立SSH连接，推荐) */
gboolean sftp_panel_connect_with_credentials(SftpPanel *self,
                                             const char *host,
                                             int port,
                                             const char *username,
                                             const char *password,
                                             GError **error);

/* 断开连接 */
void sftp_panel_disconnect(SftpPanel *self);

/* 刷新当前目录 */
void sftp_panel_refresh(SftpPanel *self);

/* 获取当前路径 */
const char *sftp_panel_get_current_path(SftpPanel *self);

/* 设置当前路径 */
void sftp_panel_set_current_path(SftpPanel *self, const char *path);

G_END_DECLS

#endif /* SFTP_PANEL_H */

