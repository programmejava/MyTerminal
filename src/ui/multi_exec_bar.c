/*
 * MyTerminal - 串口终端程序
 * multi_exec_bar.c - 多终端同步执行栏实现
 */

#include "multi_exec_bar.h"
#include "../terminal/terminal_tab.h"
#include "tile_container.h"
#include <adwaita.h>
#include "../i18n.h"

struct _MultiExecBar {
    GtkBox parent_instance;
    
    TabManager *tab_manager;
    
    /* UI组件 */
    GtkWidget *enable_toggle;    /* 启用/禁用开关 */
    GtkWidget *input_entry;      /* 命令输入框 */
    GtkWidget *send_btn;         /* 发送按钮 */
    GtkWidget *tab_list_box;     /* Tab选择列表 */
    GtkWidget *select_all_btn;   /* 全选按钮 */
    
    /* 状态 */
    gboolean enabled;
    GPtrArray *tab_checks;       /* GtkCheckButton数组 */
};

G_DEFINE_TYPE(MultiExecBar, multi_exec_bar, GTK_TYPE_BOX)

/* Forward declarations */
static void rebuild_tab_list(MultiExecBar *self);
static void on_send_clicked(GtkButton *btn, gpointer user_data);
static void on_entry_activated(GtkEntry *entry, gpointer user_data);
static void on_enable_toggled(GtkToggleButton *toggle, gpointer user_data);
static void on_select_all_clicked(GtkButton *btn, gpointer user_data);

static void
multi_exec_bar_dispose(GObject *object)
{
    MultiExecBar *self = MULTI_EXEC_BAR(object);
    
    if (self->tab_checks) {
        g_ptr_array_unref(self->tab_checks);
        self->tab_checks = NULL;
    }
    
    G_OBJECT_CLASS(multi_exec_bar_parent_class)->dispose(object);
}

static void
multi_exec_bar_class_init(MultiExecBarClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->dispose = multi_exec_bar_dispose;
}

static void
multi_exec_bar_init(MultiExecBar *self)
{
    self->tab_manager = NULL;
    self->enabled = FALSE;
    self->tab_checks = g_ptr_array_new();
    
    gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_VERTICAL);
    gtk_widget_set_margin_start(GTK_WIDGET(self), 8);
    gtk_widget_set_margin_end(GTK_WIDGET(self), 8);
    gtk_widget_set_margin_top(GTK_WIDGET(self), 4);
    gtk_widget_set_margin_bottom(GTK_WIDGET(self), 4);
    gtk_box_set_spacing(GTK_BOX(self), 8);
    
    /* 顶部控制栏 */
    GtkWidget *control_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    
    /* 启用开关 */
    self->enable_toggle = gtk_toggle_button_new_with_label(_("Enable Multi-Terminal Execution"));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(self->enable_toggle), FALSE);
    g_signal_connect(self->enable_toggle, "toggled", G_CALLBACK(on_enable_toggled), self);
    gtk_box_append(GTK_BOX(control_box), self->enable_toggle);
    
    /* 全选按钮 */
    self->select_all_btn = gtk_button_new_with_label(_("Select All"));
    g_signal_connect(self->select_all_btn, "clicked", G_CALLBACK(on_select_all_clicked), self);
    gtk_widget_set_sensitive(self->select_all_btn, FALSE);
    gtk_box_append(GTK_BOX(control_box), self->select_all_btn);
    
    gtk_box_append(GTK_BOX(self), control_box);
    
    /* Tab选择区域 (水平滚动) */
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
    gtk_widget_set_size_request(scroll, -1, 40);
    
    self->tab_list_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), self->tab_list_box);
    gtk_box_append(GTK_BOX(self), scroll);
    
    /* 输入区域 */
    GtkWidget *input_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    
    self->input_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(self->input_entry), _("Enter a command and press Enter to send it to all selected terminals..."));
    gtk_widget_set_hexpand(self->input_entry, TRUE);
    gtk_widget_set_sensitive(self->input_entry, FALSE);
    g_signal_connect(self->input_entry, "activate", G_CALLBACK(on_entry_activated), self);
    gtk_box_append(GTK_BOX(input_box), self->input_entry);
    
    self->send_btn = gtk_button_new_with_label(_("Send"));
    gtk_widget_set_sensitive(self->send_btn, FALSE);
    g_signal_connect(self->send_btn, "clicked", G_CALLBACK(on_send_clicked), self);
    gtk_box_append(GTK_BOX(input_box), self->send_btn);
    
    gtk_box_append(GTK_BOX(self), input_box);
}

/* 启用/禁用切换 */
static void
on_enable_toggled(GtkToggleButton *toggle, gpointer user_data)
{
    MultiExecBar *self = MULTI_EXEC_BAR(user_data);
    self->enabled = gtk_toggle_button_get_active(toggle);
    
    gtk_widget_set_sensitive(self->input_entry, self->enabled);
    gtk_widget_set_sensitive(self->send_btn, self->enabled);
    gtk_widget_set_sensitive(self->select_all_btn, self->enabled);
    
    if (self->enabled) {
        rebuild_tab_list(self);
    }
}

/* 全选按钮 */
static void
on_select_all_clicked(GtkButton *btn G_GNUC_UNUSED, gpointer user_data)
{
    MultiExecBar *self = MULTI_EXEC_BAR(user_data);
    
    /* 检查当前是否全选 */
    gboolean all_selected = TRUE;
    for (guint i = 0; i < self->tab_checks->len; i++) {
        GtkCheckButton *check = g_ptr_array_index(self->tab_checks, i);
        if (!gtk_check_button_get_active(check)) {
            all_selected = FALSE;
            break;
        }
    }
    
    /* 切换状态 */
    for (guint i = 0; i < self->tab_checks->len; i++) {
        GtkCheckButton *check = g_ptr_array_index(self->tab_checks, i);
        gtk_check_button_set_active(check, !all_selected);
    }
}

/* 发送按钮点击 */
static void
on_send_clicked(GtkButton *btn G_GNUC_UNUSED, gpointer user_data)
{
    MultiExecBar *self = MULTI_EXEC_BAR(user_data);
    
    const char *text = gtk_editable_get_text(GTK_EDITABLE(self->input_entry));
    if (!text || strlen(text) == 0) return;
    
    /* 添加换行符 */
    gchar *cmd = g_strdup_printf("%s\n", text);
    
    multi_exec_bar_send_to_selected(self, (const guint8 *)cmd, strlen(cmd));
    
    /* 清空输入 */
    gtk_editable_set_text(GTK_EDITABLE(self->input_entry), "");
    
    g_free(cmd);
}

/* Entry回车 */
static void
on_entry_activated(GtkEntry *entry G_GNUC_UNUSED, gpointer user_data)
{
    MultiExecBar *self = MULTI_EXEC_BAR(user_data);
    on_send_clicked(NULL, self);
}

/* 重建Tab选择列表 */
static void
rebuild_tab_list(MultiExecBar *self)
{
    /* 清空现有 */
    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(self->tab_list_box)) != NULL) {
        gtk_box_remove(GTK_BOX(self->tab_list_box), child);
    }
    g_ptr_array_set_size(self->tab_checks, 0);
    
    if (!self->tab_manager) return;
    
    /* 获取所有Tab */
    AdwTabView *view = tab_manager_get_view(self->tab_manager);
    if (!view) return;
    
    int n_pages = adw_tab_view_get_n_pages(view);
    
    for (int i = 0; i < n_pages; i++) {
        AdwTabPage *page = adw_tab_view_get_nth_page(view, i);
        const char *title = adw_tab_page_get_title(page);
        GtkWidget *content = adw_tab_page_get_child(page);
        
        if (MY_IS_TILE_CONTAINER(content)) {
            /* 平铺容器：展开其中的每个终端，各建一个复选框 */
            GPtrArray *terms = tile_container_get_terminals(MY_TILE_CONTAINER(content));
            if (terms) {
                for (guint j = 0; j < terms->len; j++) {
                    GtkWidget *term = g_ptr_array_index(terms, j);
                    if (!term || !TERMINAL_IS_TAB(term)) continue;
                    const char *conn_id = terminal_tab_get_connection_id(TERMINAL_TAB(term));
                    const char *label = conn_id && *conn_id ? conn_id : title;
                    GtkWidget *check = gtk_check_button_new_with_label(label);
                    gtk_check_button_set_active(GTK_CHECK_BUTTON(check), TRUE); /* 默认选中 */
                    g_object_set_data(G_OBJECT(check), "tab-content", term);
                    gtk_box_append(GTK_BOX(self->tab_list_box), check);
                    g_ptr_array_add(self->tab_checks, check);
                }
                g_ptr_array_free(terms, TRUE);
            }
            continue;
        }
        
        /* 创建复选框 */
        GtkWidget *check = gtk_check_button_new_with_label(title);
        gtk_check_button_set_active(GTK_CHECK_BUTTON(check), TRUE); /* 默认选中 */
        
        /* 存储关联的Tab */
        g_object_set_data(G_OBJECT(check), "tab-content", content);
        
        gtk_box_append(GTK_BOX(self->tab_list_box), check);
        g_ptr_array_add(self->tab_checks, check);
    }
}

/* 公共 API */
GtkWidget *
multi_exec_bar_new(TabManager *tab_manager)
{
    MultiExecBar *bar = g_object_new(MULTI_EXEC_BAR_TYPE, NULL);
    bar->tab_manager = tab_manager;
    return GTK_WIDGET(bar);
}

void
multi_exec_bar_refresh_ui(MultiExecBar *self)
{
    g_return_if_fail(MULTI_EXEC_IS_BAR(self));

    if (self->enable_toggle) {
        gtk_button_set_label(GTK_BUTTON(self->enable_toggle), _("Enable Multi-Terminal Execution"));
    }

    if (self->select_all_btn) {
        gtk_button_set_label(GTK_BUTTON(self->select_all_btn), _("Select All"));
    }

    if (self->input_entry) {
        gtk_entry_set_placeholder_text(GTK_ENTRY(self->input_entry), _("Enter a command and press Enter to send it to all selected terminals..."));
    }

    if (self->send_btn) {
        gtk_button_set_label(GTK_BUTTON(self->send_btn), _("Send"));
    }
}

void
multi_exec_bar_set_tab_manager(MultiExecBar *self, TabManager *tab_manager)
{
    g_return_if_fail(MULTI_EXEC_IS_BAR(self));
    self->tab_manager = tab_manager;
    if (self->enabled) {
        rebuild_tab_list(self);
    }
}

TabManager *
multi_exec_bar_get_tab_manager(MultiExecBar *self)
{
    g_return_val_if_fail(MULTI_EXEC_IS_BAR(self), NULL);
    return self->tab_manager;
}

void
multi_exec_bar_refresh_tabs(MultiExecBar *self)
{
    g_return_if_fail(MULTI_EXEC_IS_BAR(self));
    if (self->enabled) {
        rebuild_tab_list(self);
    }
}

void
multi_exec_bar_send_to_selected(MultiExecBar *self, const guint8 *data, gsize len)
{
    g_return_if_fail(MULTI_EXEC_IS_BAR(self));
    
    for (guint i = 0; i < self->tab_checks->len; i++) {
        GtkCheckButton *check = g_ptr_array_index(self->tab_checks, i);
        
        if (gtk_check_button_get_active(check)) {
            GtkWidget *tab = g_object_get_data(G_OBJECT(check), "tab-content");
            
            if (tab && TERMINAL_IS_TAB(tab)) {
                terminal_tab_send_data(TERMINAL_TAB(tab), data, len);
            }
        }
    }
}

GPtrArray *
multi_exec_bar_get_selected_tabs(MultiExecBar *self)
{
    g_return_val_if_fail(MULTI_EXEC_IS_BAR(self), NULL);
    
    GPtrArray *selected = g_ptr_array_new();
    
    for (guint i = 0; i < self->tab_checks->len; i++) {
        GtkCheckButton *check = g_ptr_array_index(self->tab_checks, i);
        
        if (gtk_check_button_get_active(check)) {
            GtkWidget *tab = g_object_get_data(G_OBJECT(check), "tab-content");
            if (tab) {
                g_ptr_array_add(selected, tab);
            }
        }
    }
    
    return selected;
}

void
multi_exec_bar_select_all(MultiExecBar *self)
{
    g_return_if_fail(MULTI_EXEC_IS_BAR(self));
    
    for (guint i = 0; i < self->tab_checks->len; i++) {
        GtkCheckButton *check = g_ptr_array_index(self->tab_checks, i);
        gtk_check_button_set_active(check, TRUE);
    }
}

void
multi_exec_bar_deselect_all(MultiExecBar *self)
{
    g_return_if_fail(MULTI_EXEC_IS_BAR(self));
    
    for (guint i = 0; i < self->tab_checks->len; i++) {
        GtkCheckButton *check = g_ptr_array_index(self->tab_checks, i);
        gtk_check_button_set_active(check, FALSE);
    }
}
