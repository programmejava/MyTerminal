/*
 * MyTerminal - 串口终端程序
 * tab_manager.c - Tab页管理器实现 (使用AdwTabView)
 */

#include "tab_manager.h"
#include "../terminal/terminal_tab.h"
#include "../i18n.h"

struct _TabManager {
    GtkBox parent_instance;
    
    AdwTabView *tab_view;
    AdwTabBar *tab_bar;
};

G_DEFINE_TYPE(TabManager, tab_manager, GTK_TYPE_BOX)

static void
on_prev_tab_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    tab_manager_prev_tab(TAB_MANAGER(user_data));
}

static void
on_next_tab_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    tab_manager_next_tab(TAB_MANAGER(user_data));
}

static void
tab_manager_init(TabManager *self)
{
    gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_VERTICAL);
    gtk_widget_add_css_class(GTK_WIDGET(self), "myterminal-tab-manager");

    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_string(provider,
        ".myterminal-tab-manager tabbar {"
        "    min-height: 24px;"
        "    padding-top: 0;"
        "    padding-bottom: 0;"
        "}"
        ".myterminal-tab-manager tabbar tabbox tab {"
        "    min-height: 22px;"
        "    padding-top: 0;"
        "    padding-bottom: 0;"
        "}"
        ".myterminal-tab-manager tabbar button {"
        "    min-height: 18px;"
        "    padding: 0 4px;"
        "}");
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
    
    /* Tab栏 */
    self->tab_bar = ADW_TAB_BAR(adw_tab_bar_new());
    gtk_widget_set_hexpand(GTK_WIDGET(self->tab_bar), TRUE);
    adw_tab_bar_set_autohide(self->tab_bar, FALSE);
    /* 允许标签压缩到可用宽度内，避免多个标签把窗口最小宽度撑死 */
    adw_tab_bar_set_expand_tabs(self->tab_bar, TRUE);

    GtkWidget *prev_btn = gtk_button_new_from_icon_name("go-previous-symbolic");
    gtk_widget_add_css_class(prev_btn, "flat");
    gtk_widget_set_tooltip_text(prev_btn, _("Previous tab"));
    g_signal_connect(prev_btn, "clicked", G_CALLBACK(on_prev_tab_clicked), self);
    adw_tab_bar_set_start_action_widget(self->tab_bar, prev_btn);

    GtkWidget *next_btn = gtk_button_new_from_icon_name("go-next-symbolic");
    gtk_widget_add_css_class(next_btn, "flat");
    gtk_widget_set_tooltip_text(next_btn, _("Next tab"));
    g_signal_connect(next_btn, "clicked", G_CALLBACK(on_next_tab_clicked), self);
    adw_tab_bar_set_end_action_widget(self->tab_bar, next_btn);

    gtk_box_append(GTK_BOX(self), GTK_WIDGET(self->tab_bar));
    
    /* Tab视图 */
    self->tab_view = ADW_TAB_VIEW(adw_tab_view_new());
    gtk_widget_set_vexpand(GTK_WIDGET(self->tab_view), TRUE);
    gtk_widget_set_hexpand(GTK_WIDGET(self->tab_view), TRUE);
    gtk_box_append(GTK_BOX(self), GTK_WIDGET(self->tab_view));
    
    /* 关联Tab栏和Tab视图 */
    adw_tab_bar_set_view(self->tab_bar, self->tab_view);
}

static void
tab_manager_class_init(TabManagerClass *klass G_GNUC_UNUSED)
{
}

GtkWidget *
tab_manager_new(void)
{
    return g_object_new(TAB_MANAGER_TYPE, NULL);
}

void
tab_manager_add_tab(TabManager *self, GtkWidget *content, const char *title, gboolean closeable G_GNUC_UNUSED)
{
    /* Validate inputs to prevent segfault */
    if (!self || !self->tab_view || !content) {
        g_warning("tab_manager_add_tab: Invalid self, tab_view or content (NULL)");
        return;
    }
    if (!GTK_IS_WIDGET(content)) {
        g_warning("tab_manager_add_tab: Content is not a valid GtkWidget");
        return;
    }
    
    AdwTabPage *page = adw_tab_view_append(self->tab_view, content);
    if (!page) {
        g_warning("tab_manager_add_tab: adw_tab_view_append returned NULL");
        return;
    }
    
    adw_tab_page_set_title(page, title ? title : "Tab");
    
    /* 切换到新Tab */
    adw_tab_view_set_selected_page(self->tab_view, page);
}

void
tab_manager_close_current(TabManager *self)
{
    AdwTabPage *page = adw_tab_view_get_selected_page(self->tab_view);
    if (page && adw_tab_view_get_n_pages(self->tab_view) > 1) {
        adw_tab_view_close_page(self->tab_view, page);
    }
}

void
tab_manager_close_tab(TabManager *self, int index)
{
    AdwTabPage *page = adw_tab_view_get_nth_page(self->tab_view, index);
    if (page) {
        adw_tab_view_close_page(self->tab_view, page);
    }
}

void
tab_manager_next_tab(TabManager *self)
{
    int n = adw_tab_view_get_n_pages(self->tab_view);
    if (n <= 1) return;
    
    AdwTabPage *current = adw_tab_view_get_selected_page(self->tab_view);
    if (!current) return;
    
    int pos = adw_tab_view_get_page_position(self->tab_view, current);
    int next = (pos + 1) % n;
    
    AdwTabPage *page = adw_tab_view_get_nth_page(self->tab_view, next);
    if (page) {
        adw_tab_view_set_selected_page(self->tab_view, page);
    }
}

void
tab_manager_prev_tab(TabManager *self)
{
    int n = adw_tab_view_get_n_pages(self->tab_view);
    if (n <= 1) return;
    
    AdwTabPage *current = adw_tab_view_get_selected_page(self->tab_view);
    if (!current) return;
    
    int pos = adw_tab_view_get_page_position(self->tab_view, current);
    int prev = (pos - 1 + n) % n;
    
    AdwTabPage *page = adw_tab_view_get_nth_page(self->tab_view, prev);
    if (page) {
        adw_tab_view_set_selected_page(self->tab_view, page);
    }
}

/* 获取所有 tab 页的内容 widget (GPtrArray of GtkWidget*) */
GPtrArray *
tab_manager_get_all_contents(TabManager *self)
{
    GPtrArray *arr = NULL;
    g_return_val_if_fail(self && self->tab_view, NULL);

    int n = adw_tab_view_get_n_pages(self->tab_view);
    arr = g_ptr_array_new();
    for (int i = 0; i < n; i++) {
        AdwTabPage *page = adw_tab_view_get_nth_page(self->tab_view, i);
        if (page) {
            g_ptr_array_add(arr, adw_tab_page_get_child(page));
        }
    }
    return arr;
}

/* 将当前 tab 的内容替换为指定 widget。
 * AdwTabView 不支持直接替换 page child，因此清空所有页并重建一个新 tab。 */
void
tab_manager_replace_current_content(TabManager *self, GtkWidget *content)
{
    g_return_if_fail(self && self->tab_view && GTK_IS_WIDGET(content));

    /* 关闭所有现有页 */
    while (adw_tab_view_get_n_pages(self->tab_view) > 0) {
        AdwTabPage *page = adw_tab_view_get_nth_page(self->tab_view, 0);
        if (page) adw_tab_view_close_page(self->tab_view, page);
    }

    AdwTabPage *page = adw_tab_view_append(self->tab_view, content);
    if (page) {
        adw_tab_page_set_title(page, _("Tiled"));
        adw_tab_view_set_selected_page(self->tab_view, page);
    }
}

/* 只替换当前页的内容（保留其他页）。content 应为无父 widget。
 * AdwTabView 无法直接替换 child，故关闭当前页再在相同位置插入新页。 */
void
tab_manager_replace_current_page(TabManager *self, GtkWidget *content, const char *title)
{
    g_return_if_fail(self && self->tab_view && GTK_IS_WIDGET(content));

    AdwTabPage *cur = adw_tab_view_get_selected_page(self->tab_view);
    if (!cur) {
        tab_manager_add_tab(self, content, title ? title : "Tab", TRUE);
        return;
    }

    int pos = adw_tab_view_get_page_position(self->tab_view, cur);
    adw_tab_view_close_page(self->tab_view, cur);

    AdwTabPage *page = adw_tab_view_insert(self->tab_view, content, pos);
    if (page) {
        adw_tab_page_set_title(page, title ? title : "Tab");
        adw_tab_view_set_selected_page(self->tab_view, page);
    }
}

/* 关闭包含指定 child 的 tab，成功返回 TRUE */
gboolean
tab_manager_close_tab_with_child(TabManager *self, GtkWidget *child)
{
    g_return_val_if_fail(self && self->tab_view, FALSE);
    if (!child) return FALSE;

    int n = adw_tab_view_get_n_pages(self->tab_view);
    for (int i = 0; i < n; i++) {
        AdwTabPage *page = adw_tab_view_get_nth_page(self->tab_view, i);
        if (page && adw_tab_page_get_child(page) == child) {
            adw_tab_view_close_page(self->tab_view, page);
            return TRUE;
        }
    }
    return FALSE;
}

/* 获取 tab 数量 */
int
tab_manager_get_tab_count(TabManager *self)
{
    g_return_val_if_fail(self && self->tab_view, 0);
    return adw_tab_view_get_n_pages(self->tab_view);
}

AdwTabView *
tab_manager_get_view(TabManager *self)
{
    return self->tab_view;
}

/* 显示/隐藏 Tab 栏 */
void
tab_manager_set_tab_bar_visible(TabManager *self, gboolean visible)
{
    g_return_if_fail(TAB_IS_MANAGER(self));
    if (self->tab_bar) {
        gtk_widget_set_visible(GTK_WIDGET(self->tab_bar), visible);
    }
}

GtkWidget *
tab_manager_get_current_page(TabManager *self)
{
    AdwTabPage *page = adw_tab_view_get_selected_page(self->tab_view);
    if (page) {
        return adw_tab_page_get_child(page);
    }
    return NULL;
}

/* 查找已存在的连接Tab */
GtkWidget *
tab_manager_find_tab_by_connection_id(TabManager *self, const char *conn_id)
{
    if (!self || !self->tab_view || !conn_id) return NULL;
    
    int n = adw_tab_view_get_n_pages(self->tab_view);
    for (int i = 0; i < n; i++) {
        AdwTabPage *page = adw_tab_view_get_nth_page(self->tab_view, i);
        if (!page) continue;
        
        GtkWidget *child = adw_tab_page_get_child(page);
        if (!child) continue;
        
        /* Check if this is a TerminalTab and compare connection ID */
        if (TERMINAL_IS_TAB(child)) {
            const char *tab_conn_id = terminal_tab_get_connection_id(TERMINAL_TAB(child));
            if (tab_conn_id && g_strcmp0(tab_conn_id, conn_id) == 0) {
                return child;
            }
        }
    }
    return NULL;
}

/* 切换到指定Tab */
gboolean
tab_manager_switch_to_tab(TabManager *self, GtkWidget *tab)
{
    if (!self || !self->tab_view || !tab) return FALSE;
    
    int n = adw_tab_view_get_n_pages(self->tab_view);
    for (int i = 0; i < n; i++) {
        AdwTabPage *page = adw_tab_view_get_nth_page(self->tab_view, i);
        if (!page) continue;
        
        GtkWidget *child = adw_tab_page_get_child(page);
        if (child == tab) {
            adw_tab_view_set_selected_page(self->tab_view, page);
            return TRUE;
        }
    }
    return FALSE;
}
