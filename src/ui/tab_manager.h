/*
 * MyTerminal - 串口终端程序
 * tab_manager.h - Tab页管理器头文件
 */

#ifndef MY_TERMINAL_TAB_MANAGER_H
#define MY_TERMINAL_TAB_MANAGER_H

#include <gtk/gtk.h>
#include <adwaita.h>

G_BEGIN_DECLS

#define TAB_MANAGER_TYPE (tab_manager_get_type())

G_DECLARE_FINAL_TYPE(TabManager, tab_manager, TAB, MANAGER, GtkBox)

GtkWidget *tab_manager_new(void);
void tab_manager_add_tab(TabManager *self, GtkWidget *content, const char *title, gboolean closeable);
void tab_manager_close_current(TabManager *self);
void tab_manager_close_tab(TabManager *self, int index);
void tab_manager_next_tab(TabManager *self);
void tab_manager_prev_tab(TabManager *self);
int tab_manager_get_tab_count(TabManager *self);
AdwTabView *tab_manager_get_view(TabManager *self);
GtkWidget *tab_manager_get_current_page(TabManager *self);

/* 显示/隐藏 Tab 栏（平铺时只有一个 tab，可隐藏节省空间） */
void tab_manager_set_tab_bar_visible(TabManager *self, gboolean visible);

/* 网格平铺支持 */
GPtrArray *tab_manager_get_all_contents(TabManager *self);
void tab_manager_replace_current_content(TabManager *self, GtkWidget *content);
gboolean tab_manager_close_tab_with_child(TabManager *self, GtkWidget *child);

/* 只替换当前页的内容（保留其他页） */
void tab_manager_replace_current_page(TabManager *self, GtkWidget *content, const char *title);

/* 查找并切换到已存在的连接 */
GtkWidget *tab_manager_find_tab_by_connection_id(TabManager *self, const char *conn_id);
gboolean tab_manager_switch_to_tab(TabManager *self, GtkWidget *tab);

G_END_DECLS

#endif /* MY_TERMINAL_TAB_MANAGER_H */
