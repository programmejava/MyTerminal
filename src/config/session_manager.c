/*
 * MyTerminal - 串口终端程序
 * session_manager.c - 会话管理实现
 */

#include "session_manager.h"

struct _SessionManager {
    GList *sessions;
};

SessionManager *
session_manager_new(void)
{
    SessionManager *manager = g_new0(SessionManager, 1);
    return manager;
}

void
session_manager_free(SessionManager *manager)
{
    if (manager) {
        g_list_free(manager->sessions);
        g_free(manager);
    }
}

gboolean
session_manager_load(SessionManager *manager G_GNUC_UNUSED)
{
    /* TODO: 实现会话加载 */
    return TRUE;
}

gboolean
session_manager_save(SessionManager *manager G_GNUC_UNUSED)
{
    /* TODO: 实现会话保存 */
    return TRUE;
}
