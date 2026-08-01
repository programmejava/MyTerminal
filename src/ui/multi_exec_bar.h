/*
 * MyTerminal - 串口终端程序
 * multi_exec_bar.h - 多终端同步执行栏
 */

#ifndef MULTI_EXEC_BAR_H
#define MULTI_EXEC_BAR_H

#include <gtk/gtk.h>
#include "tab_manager.h"

G_BEGIN_DECLS

#define MULTI_EXEC_BAR_TYPE (multi_exec_bar_get_type())
G_DECLARE_FINAL_TYPE(MultiExecBar, multi_exec_bar, MULTI_EXEC, BAR, GtkBox)

/* 创建多终端执行栏 */
GtkWidget *multi_exec_bar_new(TabManager *tab_manager);

/* 设置/获取Tab管理器 */
void multi_exec_bar_set_tab_manager(MultiExecBar *self, TabManager *tab_manager);
TabManager *multi_exec_bar_get_tab_manager(MultiExecBar *self);

/* 刷新界面文案 */
void multi_exec_bar_refresh_ui(MultiExecBar *self);

/* 刷新Tab列表 (当Tab有变化时调用) */
void multi_exec_bar_refresh_tabs(MultiExecBar *self);

/* 发送数据到所有选中的Tab */
void multi_exec_bar_send_to_selected(MultiExecBar *self, const guint8 *data, gsize len);

/* 获取选中的Tab列表 */
GPtrArray *multi_exec_bar_get_selected_tabs(MultiExecBar *self);

/* 全选/取消全选 */
void multi_exec_bar_select_all(MultiExecBar *self);
void multi_exec_bar_deselect_all(MultiExecBar *self);

G_END_DECLS

#endif /* MULTI_EXEC_BAR_H */
