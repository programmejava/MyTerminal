/*
 * MyTerminal - 串口终端程序
 * session_manager.h - 会话管理头文件
 */

#ifndef MY_TERMINAL_SESSION_MANAGER_H
#define MY_TERMINAL_SESSION_MANAGER_H

#include <glib.h>

G_BEGIN_DECLS

typedef struct _SessionManager SessionManager;

SessionManager *session_manager_new(void);
void session_manager_free(SessionManager *manager);

gboolean session_manager_load(SessionManager *manager);
gboolean session_manager_save(SessionManager *manager);

G_END_DECLS

#endif /* MY_TERMINAL_SESSION_MANAGER_H */
