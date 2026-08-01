/*
 * MyTerminal - 串口终端程序
 * forward_dialog.c - 串口转发设置对话框实现 (选择已打开串口)
 */

#include "forward_dialog.h"
#include "dialog_utils.h"
#include "../../app/window.h"
#include "../../terminal/serial_terminal.h"
#include <adwaita.h>
#include <ifaddrs.h>
#include <arpa/inet.h>
#include "../../i18n.h"

typedef struct {
    GtkWindow *parent;
    GtkWindow *window;
    
    GtkWidget *serial_combo;        /* 已打开串口下拉 */
    GtkWidget *protocol_combo;      /* TCP/UDP */
    GtkWidget *local_ip_combo;      /* 本地IP下拉 */
    GtkWidget *local_port_entry;
    
    GtkWidget *allow_write_check;
    GtkWidget *auto_approve_check;
    GtkWidget *show_log_check;
    
    GPtrArray *serial_tabs;         /* 存储串口Tab指针 */
} ForwardDialogData;

ForwardConfig *
forward_config_new(void)
{
    ForwardConfig *config = g_new0(ForwardConfig, 1);
    config->source_terminal = NULL;
    config->protocol = 0;  /* TCP */
    config->local_ip = g_strdup("0.0.0.0");
    config->local_port = 8080;
    config->allow_write_back = TRUE;
    config->udp_auto_approve = TRUE;
    config->show_log = TRUE;
    return config;
}

ForwardConfig *
forward_config_copy(const ForwardConfig *src)
{
    if (!src) return NULL;
    ForwardConfig *config = g_new0(ForwardConfig, 1);
    config->source_terminal = src->source_terminal;
    config->protocol = src->protocol;
    config->local_ip = g_strdup(src->local_ip);
    config->local_port = src->local_port;
    config->allow_write_back = src->allow_write_back;
    config->udp_auto_approve = src->udp_auto_approve;
    config->show_log = src->show_log;
    return config;
}

void
forward_config_free(ForwardConfig *config)
{
    if (config) {
        g_free(config->local_ip);
        g_free(config);
    }
}

/* 获取本机所有IP地址 */
static GPtrArray *
get_local_ips(void)
{
    GPtrArray *ips = g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(ips, g_strdup("0.0.0.0"));
    
    struct ifaddrs *ifaddr, *ifa;
    if (getifaddrs(&ifaddr) == 0) {
        for (ifa = ifaddr; ifa != NULL; ifa = ifa->ifa_next) {
            if (ifa->ifa_addr && ifa->ifa_addr->sa_family == AF_INET) {
                struct sockaddr_in *addr = (struct sockaddr_in *)ifa->ifa_addr;
                char ip_str[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &addr->sin_addr, ip_str, sizeof(ip_str));
                g_ptr_array_add(ips, g_strdup(ip_str));
            }
        }
        freeifaddrs(ifaddr);
    }
    
    return ips;
}

static void
on_ok_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    ForwardDialogData *data = (ForwardDialogData *)user_data;
    
    guint serial_idx = gtk_drop_down_get_selected(GTK_DROP_DOWN(data->serial_combo));
    if (serial_idx >= data->serial_tabs->len) {
        gtk_window_destroy(data->window);
        return;
    }
    
    ForwardConfig *config = forward_config_new();
    config->source_terminal = g_ptr_array_index(data->serial_tabs, serial_idx);
    config->protocol = gtk_drop_down_get_selected(GTK_DROP_DOWN(data->protocol_combo));
    
    /* 获取本地IP */
    GtkStringObject *ip_obj = GTK_STRING_OBJECT(
        g_list_model_get_item(gtk_drop_down_get_model(GTK_DROP_DOWN(data->local_ip_combo)),
                              gtk_drop_down_get_selected(GTK_DROP_DOWN(data->local_ip_combo))));
    if (ip_obj) {
        g_free(config->local_ip);
        config->local_ip = g_strdup(gtk_string_object_get_string(ip_obj));
        g_object_unref(ip_obj);
    }
    
    config->local_port = atoi(gtk_editable_get_text(GTK_EDITABLE(data->local_port_entry)));
    if (config->local_port <= 0 || config->local_port > 65535) {
        config->local_port = 8080;
    }
    if (!config->local_ip || config->local_ip[0] == '\0') {
        g_free(config->local_ip);
        config->local_ip = g_strdup("0.0.0.0");
    }
    config->allow_write_back = gtk_check_button_get_active(GTK_CHECK_BUTTON(data->allow_write_check));
    config->udp_auto_approve = gtk_check_button_get_active(GTK_CHECK_BUTTON(data->auto_approve_check));
    config->show_log = gtk_check_button_get_active(GTK_CHECK_BUTTON(data->show_log_check));
    
    /* 创建转发服务器Tab */
    GtkApplication *app = gtk_window_get_application(data->parent);
    if (app) {
        GtkWindow *win = gtk_application_get_active_window(app);
        if (win && MY_TERMINAL_IS_WINDOW(win)) {
            my_terminal_window_add_server_tab(MY_TERMINAL_WINDOW(win), config);
        }
    }
    
    forward_config_free(config);
    gtk_window_destroy(data->window);
}

static void
on_cancel_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    ForwardDialogData *data = (ForwardDialogData *)user_data;
    gtk_window_destroy(data->window);
}

/* 按键处理回调 */
static gboolean
on_key_pressed(GtkEventControllerKey *controller G_GNUC_UNUSED,
               guint                  keyval,
               guint                  keycode G_GNUC_UNUSED,
               GdkModifierType        state G_GNUC_UNUSED,
               gpointer               user_data)
{
    if (keyval == GDK_KEY_Escape) {
        on_cancel_clicked(NULL, user_data);
        return TRUE;
    }
    return FALSE;
}

static void
on_window_destroy(GtkWidget *widget G_GNUC_UNUSED, gpointer user_data)
{
    ForwardDialogData *data = (ForwardDialogData *)user_data;
    if (data->serial_tabs) g_ptr_array_free(data->serial_tabs, TRUE);
    g_free(data);
}

static void
on_protocol_changed(GtkDropDown *dropdown, GParamSpec *pspec G_GNUC_UNUSED, gpointer user_data)
{
    ForwardDialogData *data = (ForwardDialogData *)user_data;
    gboolean is_udp = (gtk_drop_down_get_selected(dropdown) == 1);
    
    /* UDP模式显示自动批准选项 */
    gtk_widget_set_sensitive(data->auto_approve_check, is_udp);
}

void
show_forward_dialog(GtkWindow *parent)
{
    ForwardDialogData *data = g_new0(ForwardDialogData, 1);
    data->parent = parent;
    data->serial_tabs = g_ptr_array_new();
    
    /* 获取已打开的串口终端Tab */
    GtkStringList *serial_list = gtk_string_list_new(NULL);
    
    if (MY_TERMINAL_IS_WINDOW(parent)) {
        TabManager *tab_mgr = my_terminal_window_get_tab_manager(MY_TERMINAL_WINDOW(parent));
        AdwTabView *tab_view = tab_manager_get_view(tab_mgr);
        
        int n_pages = adw_tab_view_get_n_pages(tab_view);
        for (int i = 0; i < n_pages; i++) {
            AdwTabPage *page = adw_tab_view_get_nth_page(tab_view, i);
            GtkWidget *child = adw_tab_page_get_child(page);
            
            /* 只添加串口终端 */
            if (SERIAL_IS_TERMINAL(child) && terminal_tab_is_connected(TERMINAL_TAB(child))) {
                const char *conn_id = terminal_tab_get_connection_id(TERMINAL_TAB(child));
                if (conn_id) {
                    gtk_string_list_append(serial_list, conn_id);
                    g_ptr_array_add(data->serial_tabs, child);
                }
            }
        }
    }
    
    /* 检查是否有可用串口 */
    if (data->serial_tabs->len == 0) {
        AdwDialog *msg = adw_alert_dialog_new(_("Notice"), _("No connected serial terminal is available.\nOpen a serial connection first."));
        adw_alert_dialog_add_response(ADW_ALERT_DIALOG(msg), "ok", _("OK"));
        adw_dialog_present(msg, GTK_WIDGET(parent));
        g_ptr_array_free(data->serial_tabs, TRUE);
        g_free(data);
        g_object_unref(serial_list);
        return;
    }
    
    /* 创建标准窗口 */
    data->window = GTK_WINDOW(gtk_window_new());
    gtk_window_set_title(data->window, _("Start Serial Forwarding"));
    gtk_window_set_transient_for(data->window, parent);
    gtk_window_set_modal(data->window, FALSE);
    gtk_window_set_resizable(data->window, TRUE);
    dialog_utils_set_adaptive_default_size(data->window, parent, 450, 420);

    GtkWidget *outer_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_box_append(GTK_BOX(outer_box), scroll);

    GtkWidget *main_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_start(main_box, 16);
    gtk_widget_set_margin_end(main_box, 16);
    gtk_widget_set_margin_top(main_box, 16);
    gtk_widget_set_margin_bottom(main_box, 16);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), main_box);
    
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    
    int row = 0;
    
    /* 串口选择 */
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new(_("Serial Port:")), 0, row, 1, 1);
    data->serial_combo = gtk_drop_down_new(G_LIST_MODEL(serial_list), NULL);
    gtk_widget_set_hexpand(data->serial_combo, TRUE);
    gtk_grid_attach(GTK_GRID(grid), data->serial_combo, 1, row++, 1, 1);
    
    /* 协议选择 */
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new(_("Protocol:")), 0, row, 1, 1);
    const char *protocols[] = {"TCP", "UDP", NULL};
    data->protocol_combo = gtk_drop_down_new_from_strings(protocols);
    g_signal_connect(data->protocol_combo, "notify::selected", G_CALLBACK(on_protocol_changed), data);
    gtk_grid_attach(GTK_GRID(grid), data->protocol_combo, 1, row++, 1, 1);
    
    /* 本地IP */
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new(_("Local IP:")), 0, row, 1, 1);
    GPtrArray *ips = get_local_ips();
    GtkStringList *ip_list = gtk_string_list_new(NULL);
    for (guint i = 0; i < ips->len; i++) {
        gtk_string_list_append(ip_list, g_ptr_array_index(ips, i));
    }
    g_ptr_array_free(ips, TRUE);
    data->local_ip_combo = gtk_drop_down_new(G_LIST_MODEL(ip_list), NULL);
    gtk_grid_attach(GTK_GRID(grid), data->local_ip_combo, 1, row++, 1, 1);
    
    /* 本地端口 */
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new(_("Local Port:")), 0, row, 1, 1);
    data->local_port_entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(data->local_port_entry), "8080");
    gtk_grid_attach(GTK_GRID(grid), data->local_port_entry, 1, row++, 1, 1);
    
    gtk_box_append(GTK_BOX(main_box), grid);
    
    /* 分隔线 */
    gtk_box_append(GTK_BOX(main_box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    
    /* 选项 */
    GtkWidget *options_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    
    data->allow_write_check = gtk_check_button_new_with_label(_("Allow network data to write back to the serial port"));
    gtk_check_button_set_active(GTK_CHECK_BUTTON(data->allow_write_check), TRUE);
    gtk_box_append(GTK_BOX(options_box), data->allow_write_check);
    
    data->auto_approve_check = gtk_check_button_new_with_label(_("UDP: automatically approve peers"));
    gtk_check_button_set_active(GTK_CHECK_BUTTON(data->auto_approve_check), TRUE);
    gtk_widget_set_sensitive(data->auto_approve_check, FALSE);  /* 默认TCP，禁用 */
    gtk_box_append(GTK_BOX(options_box), data->auto_approve_check);
    
    data->show_log_check = gtk_check_button_new_with_label(_("Show log"));
    gtk_check_button_set_active(GTK_CHECK_BUTTON(data->show_log_check), TRUE);
    gtk_box_append(GTK_BOX(options_box), data->show_log_check);
    
    gtk_box_append(GTK_BOX(main_box), options_box);
    
    /* 按钮 */
    GtkWidget *button_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(button_box, GTK_ALIGN_END);
    gtk_widget_set_margin_top(button_box, 12);
    gtk_widget_set_margin_start(button_box, 16);
    gtk_widget_set_margin_end(button_box, 16);
    gtk_widget_set_margin_bottom(button_box, 16);
    
    GtkWidget *ok_btn = gtk_button_new_with_label(_("Start"));
    gtk_widget_add_css_class(ok_btn, "suggested-action");
    g_signal_connect(ok_btn, "clicked", G_CALLBACK(on_ok_clicked), data);
    gtk_box_append(GTK_BOX(button_box), ok_btn);
    
    GtkWidget *cancel_btn = gtk_button_new_with_label(_("Cancel"));
    g_signal_connect(cancel_btn, "clicked", G_CALLBACK(on_cancel_clicked), data);
    gtk_box_append(GTK_BOX(button_box), cancel_btn);
    
    gtk_box_append(GTK_BOX(outer_box), button_box);
    
    gtk_window_set_child(data->window, outer_box);
    g_signal_connect(data->window, "destroy", G_CALLBACK(on_window_destroy), data);
    
    /* 设置默认按钮 (响应回车键) */
    gtk_window_set_default_widget(data->window, ok_btn);
    
    /* 添加按键监听 (响应ESC键) */
    GtkEventController *controller = gtk_event_controller_key_new();
    g_signal_connect(controller, "key-pressed", G_CALLBACK(on_key_pressed), data);
    gtk_widget_add_controller(GTK_WIDGET(data->window), controller);
    
    gtk_window_present(data->window);
    
    gtk_window_present(data->window);
}
