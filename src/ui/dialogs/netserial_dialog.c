/*
 * MyTerminal - 串口终端程序
 * netserial_dialog.c - 网络串口对话框实现
 */

#include "netserial_dialog.h"
#include "dialog_utils.h"
#include <arpa/inet.h>
#include "../../app/window.h"
#include "../../app/application.h"
#include "../../config/app_config.h"
#include "../../i18n.h"

typedef struct {
    GtkWindow *parent;
    GtkWindow *window;
    
    GtkWidget *address_entry;
    GtkWidget *port_entry;
    GtkWidget *protocol_combo;
    GtkWidget *timeout_entry;
    
} NetSerialDialogData;

static void
on_ok_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    NetSerialDialogData *data = (NetSerialDialogData *)user_data;
    
    NetSerialConfig *config = net_serial_config_new();
    char *address = g_strdup(gtk_editable_get_text(GTK_EDITABLE(data->address_entry)));
    g_strstrip(address);
    g_free(config->address);
    config->address = address;
    config->port = atoi(gtk_editable_get_text(GTK_EDITABLE(data->port_entry)));
    config->is_udp = (gtk_drop_down_get_selected(GTK_DROP_DOWN(data->protocol_combo)) == 1);
    config->timeout_ms = atoi(gtk_editable_get_text(GTK_EDITABLE(data->timeout_entry)));
    
    /* 简单验证 */
    if (!config->address || strlen(config->address) == 0) {
        /* 如果是空地址 */
        g_free(config->address);
        config->address = g_strdup("127.0.0.1");
    }
    if (config->port <= 0 || config->port > 65535) {
        config->port = 8080;
    }
    if (config->timeout_ms < 0) {
        config->timeout_ms = 5000;
    }
    
    /* 创建网络终端Tab */
    GtkApplication *app = gtk_window_get_application(data->parent);
    if (app) {
        /* 自动保存网络会话到侧边栏 */
        AppConfig *app_cfg = my_terminal_app_get_config(MY_TERMINAL_APP(app));
        if (app_cfg) {
            char *params_json = g_strdup_printf(
                "{\"host\":\"%s\",\"port\":%d,\"is_udp\":%s}",
                config->address, config->port, config->is_udp ? "true" : "false");
            char *session_name = g_strdup_printf("%s:%d (%s)", config->address, config->port, config->is_udp ? "UDP" : "TCP");
            app_config_add_saved_session(app_cfg, session_name, "network", params_json);
            app_config_save(app_cfg);
            g_free(params_json);
            g_free(session_name);
        }
        
        GtkWindow *win = gtk_application_get_active_window(app);
        if (win && MY_TERMINAL_IS_WINDOW(win)) {
            my_terminal_window_add_net_serial_tab_with_config(MY_TERMINAL_WINDOW(win), config);
            /* 刷新会话侧边栏 */
            my_terminal_window_refresh_session_sidebar(MY_TERMINAL_WINDOW(win));
        }
    }
    
    net_serial_config_free(config);
    
    /* 关闭对话框 */
    gtk_window_destroy(data->window);
}

static void
on_cancel_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    NetSerialDialogData *data = (NetSerialDialogData *)user_data;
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
    g_free(user_data);
}

void
show_netserial_dialog(GtkWindow *parent)
{
    NetSerialDialogData *data = g_new0(NetSerialDialogData, 1);
    data->parent = parent;
    
    /* 创建标准窗口 */
    data->window = GTK_WINDOW(gtk_window_new());
    gtk_window_set_title(data->window, _("Network Serial Connection"));
    gtk_window_set_transient_for(data->window, parent);
    gtk_window_set_modal(data->window, FALSE);
    gtk_window_set_resizable(data->window, TRUE);
    dialog_utils_set_adaptive_default_size(data->window, parent, 400, 320);

    GtkWidget *outer_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_box_append(GTK_BOX(outer_box), scroll);

    GtkWidget *main_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    gtk_widget_set_margin_start(main_box, 16);
    gtk_widget_set_margin_end(main_box, 16);
    gtk_widget_set_margin_top(main_box, 16);
    gtk_widget_set_margin_bottom(main_box, 16);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), main_box);
    
    /* 标题 */
    GtkWidget *title = gtk_label_new(_("Network Connection Settings"));
    gtk_widget_add_css_class(title, "title-2");
    gtk_widget_set_halign(title, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(main_box), title);
    
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    
    /* 地址 */
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new(_("Server Address:")), 0, 0, 1, 1);
    data->address_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(data->address_entry), "127.0.0.1");
    gtk_widget_set_hexpand(data->address_entry, TRUE);
    gtk_grid_attach(GTK_GRID(grid), data->address_entry, 1, 0, 1, 1);
    
    /* 端口 */
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new(_("Port:")), 0, 1, 1, 1);
    data->port_entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(data->port_entry), "8080");
    gtk_widget_set_hexpand(data->port_entry, TRUE);
    gtk_grid_attach(GTK_GRID(grid), data->port_entry, 1, 1, 1, 1);
    
    /* 协议 */
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new(_("Protocol:")), 0, 2, 1, 1);
    const char *protocols[] = {"TCP", "UDP", NULL};
    data->protocol_combo = gtk_drop_down_new_from_strings(protocols);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(data->protocol_combo), 0);
    gtk_widget_set_hexpand(data->protocol_combo, TRUE);
    gtk_grid_attach(GTK_GRID(grid), data->protocol_combo, 1, 2, 1, 1);
    
    /* 超时 */
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new(_("Timeout (ms):")), 0, 3, 1, 1);
    data->timeout_entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(data->timeout_entry), "5000");
    gtk_widget_set_hexpand(data->timeout_entry, TRUE);
    gtk_grid_attach(GTK_GRID(grid), data->timeout_entry, 1, 3, 1, 1);
    
    gtk_box_append(GTK_BOX(main_box), grid);
    
    /* 按钮 */
    GtkWidget *button_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(button_box, GTK_ALIGN_END);
    gtk_widget_set_margin_start(button_box, 16);
    gtk_widget_set_margin_end(button_box, 16);
    gtk_widget_set_margin_bottom(button_box, 16);
    
    GtkWidget *cancel_btn = gtk_button_new_with_label(_("Cancel"));
    g_signal_connect(cancel_btn, "clicked", G_CALLBACK(on_cancel_clicked), data);
    gtk_box_append(GTK_BOX(button_box), cancel_btn);
    
    GtkWidget *ok_btn = gtk_button_new_with_label(_("Connect"));
    gtk_widget_add_css_class(ok_btn, "suggested-action");
    g_signal_connect(ok_btn, "clicked", G_CALLBACK(on_ok_clicked), data);
    gtk_box_append(GTK_BOX(button_box), ok_btn);
    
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
}

NetSerialConfig *
net_serial_config_new(void)
{
    NetSerialConfig *config = g_new0(NetSerialConfig, 1);
    config->port = 8080;
    config->is_udp = FALSE;
    config->timeout_ms = 5000;
    return config;
}

NetSerialConfig *
net_serial_config_copy(const NetSerialConfig *src)
{
    if (!src) return NULL;
    
    NetSerialConfig *config = g_new0(NetSerialConfig, 1);
    config->address = g_strdup(src->address);
    config->port = src->port;
    config->is_udp = src->is_udp;
    config->timeout_ms = src->timeout_ms;
    return config;
}

void
net_serial_config_free(NetSerialConfig *config)
{
    if (config) {
        g_free(config->address);
        g_free(config);
    }
}
