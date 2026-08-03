/*
 * MyTerminal - 串口终端程序
 * window.c - 主窗口类实现
 */

#include "window.h"
#include "../ui/menubar.h"
#include "../ui/tab_manager.h"
#include "../ui/statusbar.h"
#include "../ui/welcome_page.h"
#include "../ui/dialogs/serial_dialog.h"
#include "../ui/dialogs/ssh_dialog.h"
#include "../ui/dialogs/netserial_dialog.h"
#include "../ui/dialogs/forward_dialog.h"
#include "../ui/dialogs/settings_dialog.h"
#include "../ui/session_sidebar.h"
#include "../connection/serial_port.h"
#include "../terminal/serial_terminal.h"
#include "../terminal/ssh_terminal.h"
#include "../terminal/net_terminal.h"
#include "../terminal/server_terminal.h"
#include "../utils/file_transfer.h"
#include "../ui/dialogs/keyword_dialog.h"
#include "../ui/dialogs/alert_log_dialog.h"
#include "../ui/split_container.h"
#include "../ui/tile_container.h"
#include "../ui/multi_exec_bar.h"
#include "../ui/sftp_panel.h"
#include "../ui/dialogs/tunnel_dialog.h"
#include "../i18n.h"

#include <glib/gstdio.h>

/* 辅助函数：显示单按钮提示框 */
static void
show_info_dialog(GtkWidget *parent, const char *heading, const char *body)
{
    AdwDialog *dlg = adw_alert_dialog_new(heading, body);
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "ok", _("OK"));
    adw_dialog_present(dlg, parent);
}

static void
show_error_dialog(GtkWidget *parent, const char *heading, const char *body)
{
    AdwDialog *dlg = adw_alert_dialog_new(heading, body);
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dlg), "ok", _("OK"));
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(dlg), "ok");
    adw_dialog_present(dlg, parent);
}

struct _MyTerminalWindow {
    AdwApplicationWindow parent_instance;
    
    /* UI组件 */
    GtkWidget *header_bar;
    GtkWidget *sidebar_toggle;  /* 侧边栏切换按钮 */
    GtkWidget *main_box;
    GtkWidget *toast_overlay;   /* Toast 通知覆盖层 */
    GtkWidget *paned;          /* 侧边栏分割窗格 */
    GtkWidget *session_sidebar; /* 会话侧边栏 */
    GtkWidget *content_box;
    GtkWidget *tab_manager;
    GtkWidget *statusbar;
    GtkWidget *multi_exec_bar; /* 多终端执行栏 */
    GtkWidget *sftp_panel;     /* SFTP文件浏览器 */
    GtkWidget *global_toolbar_box;  /* 全局顶部工具栏容器 */
    GtkWidget *global_sendbox_box;  /* 全局底部发送栏容器 */
    GtkWidget *global_quickbar_box; /* 全局快速命令栏容器 */
    GWeakRef controls_terminal_ref; /* 当前控制栏绑定的终端（弱引用） */
    gboolean controls_ref_init;     /* 弱引用是否已初始化 */
    
    /* 菜单 */
    GMenuModel *menubar_model;

    /* 状态栏字节计数定时器 */
    guint stats_timer_id;

    /* 串口自动打开 */
    guint serial_scan_timer_id;
    GHashTable *known_serial_ports;
};

G_DEFINE_TYPE(MyTerminalWindow, my_terminal_window, ADW_TYPE_APPLICATION_WINDOW)

#define SERIAL_SCAN_INTERVAL_MS 2000

static gboolean on_serial_scan_timer(gpointer user_data);
static int get_monitor_width_for_window(GtkWindow *window);
static int get_monitor_height_for_window(GtkWindow *window);
static gboolean on_stats_timer(gpointer user_data);
static void on_tab_selected_changed(GObject *view, GParamSpec *pspec, gpointer user_data);
static void refresh_statusbar_for_current_tab(MyTerminalWindow *self);
static void do_split_current(MyTerminalWindow *self, int rows, int cols);
static void do_tile_terminals(MyTerminalWindow *self, int rows, int cols);
static void do_untile(MyTerminalWindow *self);
static TileContainer *get_current_tile_container(MyTerminalWindow *self);
static gboolean try_add_terminal_to_current_tile(MyTerminalWindow *self, GtkWidget *terminal);
static gboolean window_should_use_compact_sidebar(MyTerminalWindow *self);
static gboolean window_should_use_compact_ui(MyTerminalWindow *self);
static TerminalTab *get_focused_terminal(MyTerminalWindow *self);
static void update_global_controls(MyTerminalWindow *self);
static void on_tile_focused_changed(TileContainer *tile, GtkWidget *focused, gpointer user_data);
static void on_tile_terminal_close(TerminalTab *term, gpointer user_data);

static int
get_monitor_width_for_window(GtkWindow *window)
{
    GdkDisplay *display = gtk_widget_get_display(GTK_WIDGET(window));
    GdkMonitor *monitor = NULL;
    gboolean owns_monitor_ref = FALSE;

    if (display && GTK_IS_NATIVE(window)) {
        GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(window));
        if (surface) {
            monitor = gdk_display_get_monitor_at_surface(display, surface);
        }
    }

    if (!monitor && display) {
        GListModel *monitors = gdk_display_get_monitors(display);
        if (monitors && g_list_model_get_n_items(monitors) > 0) {
            monitor = GDK_MONITOR(g_list_model_get_item(monitors, 0));
            owns_monitor_ref = (monitor != NULL);
        }
    }

    if (!GDK_IS_MONITOR(monitor)) return 1024;

    GdkRectangle geometry;
    gdk_monitor_get_geometry(monitor, &geometry);

    if (owns_monitor_ref) {
        g_object_unref(monitor);
    }

    return geometry.width;
}

static int
get_monitor_height_for_window(GtkWindow *window)
{
    GdkDisplay *display = gtk_widget_get_display(GTK_WIDGET(window));
    GdkMonitor *monitor = NULL;
    gboolean owns_monitor_ref = FALSE;

    if (display && GTK_IS_NATIVE(window)) {
        GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(window));
        if (surface) {
            monitor = gdk_display_get_monitor_at_surface(display, surface);
        }
    }

    if (!monitor && display) {
        GListModel *monitors = gdk_display_get_monitors(display);
        if (monitors && g_list_model_get_n_items(monitors) > 0) {
            monitor = GDK_MONITOR(g_list_model_get_item(monitors, 0));
            owns_monitor_ref = (monitor != NULL);
        }
    }

    if (!GDK_IS_MONITOR(monitor)) return 768;

    GdkRectangle geometry;
    gdk_monitor_get_geometry(monitor, &geometry);

    if (owns_monitor_ref) {
        g_object_unref(monitor);
    }

    return geometry.height;
}

static gboolean
window_should_use_compact_sidebar(MyTerminalWindow *self)
{
    return get_monitor_width_for_window(GTK_WINDOW(self)) <= 800;
}

static gboolean
window_should_use_compact_ui(MyTerminalWindow *self)
{
    int width = get_monitor_width_for_window(GTK_WINDOW(self));
    int height = get_monitor_height_for_window(GTK_WINDOW(self));

    return width < 800 || height < 600;
}

static gboolean
serial_port_should_auto_open(const char *port_name)
{
    if (!port_name) return FALSE;

    return g_str_has_prefix(port_name, "/dev/ttyUSB") ||
           g_str_has_prefix(port_name, "/dev/ttyACM") ||
           g_str_has_prefix(port_name, "/dev/ttyAMA") ||
           g_str_has_prefix(port_name, "/dev/ttyTHS");
}

static gboolean
serial_port_has_rw_access(const char *port_name)
{
    if (!port_name) return FALSE;
    return g_access(port_name, R_OK | W_OK) == 0;
}

static SerialConfig *
serial_config_from_template(AppConfig *app_cfg, const char *port_name)
{
    if (!app_cfg || !port_name) return NULL;

    SerialTemplate *tmpl = app_config_get_serial_template(app_cfg);
    if (!tmpl) return NULL;

    SerialConfig *config = serial_config_new();
    config->port_name = g_strdup(port_name);
    config->baud_rate = tmpl->baud_rate;
    config->data_bits = tmpl->data_bits;
    config->parity = tmpl->parity;
    config->stop_bits = tmpl->stop_bits;
    config->flow_control = tmpl->flow_control;
    g_free(config->encoding);
    config->encoding = g_strdup(tmpl->encoding);
    config->enable_dtr = tmpl->enable_dtr;
    config->enable_rts = tmpl->enable_rts;
    config->read_buffer_size = tmpl->read_buffer;
    config->write_buffer_size = tmpl->write_buffer;
    config->read_timeout = tmpl->read_timeout;
    config->write_timeout = tmpl->write_timeout;

    return config;
}

static void
auto_open_serial_port(MyTerminalWindow *self, const char *port_name, gboolean announce)
{
    if (!self || !port_name) return;

    TabManager *tm = TAB_MANAGER(self->tab_manager);
    if (tab_manager_find_tab_by_connection_id(tm, port_name)) {
        return;
    }

    if (!serial_port_has_rw_access(port_name)) {
        char *msg = g_strdup_printf(_("Detected serial port %s, but the current user does not have read/write permission"), port_name);
        my_terminal_window_show_toast(self, msg);
        g_free(msg);
        return;
    }

    GtkApplication *app = gtk_window_get_application(GTK_WINDOW(self));
    if (!app || !MY_TERMINAL_IS_APP(app)) return;

    AppConfig *app_cfg = my_terminal_app_get_config(MY_TERMINAL_APP(app));
    SerialConfig *config = serial_config_from_template(app_cfg, port_name);
    if (!config) return;

    my_terminal_window_add_serial_tab(self, config);

    /* 自动将新连接保存到历史会话列表，并刷新侧边栏 */
    char *params_json = g_strdup_printf(
        "{\"port\":\"%s\",\"baud_rate\":%d,\"data_bits\":%d,\"parity\":%d,\"stop_bits\":%d}",
        config->port_name, config->baud_rate, config->data_bits, config->parity, config->stop_bits);
    char *session_name = g_strdup_printf("%s (%d)", config->port_name, config->baud_rate);
    app_config_add_saved_session(app_cfg, session_name, "serial", params_json);
    app_config_save(app_cfg);
    my_terminal_window_refresh_session_sidebar(self);
    g_free(params_json);
    g_free(session_name);

    if (announce) {
        char *msg = g_strdup_printf(_("Detected new serial port %s and opened it using saved parameters"), port_name);
        my_terminal_window_show_toast(self, msg);
        g_free(msg);
    }

    serial_config_free(config);
}

static void
sync_serial_ports(MyTerminalWindow *self, gboolean announce_new_ports)
{
    if (!self || !self->known_serial_ports) return;

    char **ports = serial_port_list();
    GHashTable *current_ports = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);

    if (ports) {
        for (int i = 0; ports[i] != NULL; i++) {
            const char *port_name = ports[i];

            if (!serial_port_should_auto_open(port_name)) {
                continue;
            }

            g_hash_table_add(current_ports, g_strdup(port_name));

            if (!g_hash_table_contains(self->known_serial_ports, port_name)) {
                auto_open_serial_port(self, port_name, announce_new_ports);
            }
        }

        g_strfreev(ports);
    }

    g_hash_table_destroy(self->known_serial_ports);
    self->known_serial_ports = current_ports;
}

static gboolean
on_serial_scan_timer(gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    sync_serial_ports(self, TRUE);
    return G_SOURCE_CONTINUE;
}

void
my_terminal_window_refresh_ui(MyTerminalWindow *self)
{
    if (!self) return;

    if (self->header_bar) {
        GtkWidget *title_widget = adw_header_bar_get_title_widget(ADW_HEADER_BAR(self->header_bar));
        if (title_widget) {
            GtkWidget *new_title = adw_window_title_new(_("MyTerminal"), NULL);
            adw_header_bar_set_title_widget(ADW_HEADER_BAR(self->header_bar), new_title);
            gtk_widget_set_visible(new_title, TRUE);
        }
    }

    if (self->menubar_model) {
        g_clear_object(&self->menubar_model);
    }

    self->menubar_model = menubar_create_model();
    GtkWidget *menubar = gtk_popover_menu_bar_new_from_model(self->menubar_model);
    if (self->main_box) {
        GtkWidget *existing_menubar = NULL;
        GtkWidget *child = gtk_widget_get_first_child(self->main_box);
        while (child) {
            if (GTK_IS_POPOVER_MENU_BAR(child)) {
                existing_menubar = child;
                break;
            }
            child = gtk_widget_get_next_sibling(child);
        }

        if (existing_menubar) {
            gtk_box_remove(GTK_BOX(self->main_box), existing_menubar);
        }

        gtk_box_insert_child_after(GTK_BOX(self->main_box), menubar, self->header_bar);
    }
    gtk_widget_set_visible(menubar, TRUE);

    if (self->sidebar_toggle) {
        GtkWidget *btn_content = adw_button_content_new();
        adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(btn_content), "sidebar-show-symbolic");
        adw_button_content_set_label(ADW_BUTTON_CONTENT(btn_content), _("Sessions"));
        gtk_button_set_child(GTK_BUTTON(self->sidebar_toggle), btn_content);
    }

    if (self->session_sidebar) {
        session_sidebar_refresh_ui(SESSION_SIDEBAR(self->session_sidebar));
    }

    if (self->statusbar) {
        statusbar_refresh_texts(MY_TERMINAL_STATUSBAR(self->statusbar));
    }

    if (self->multi_exec_bar) {
        multi_exec_bar_refresh_ui(MULTI_EXEC_BAR(self->multi_exec_bar));
    }

    if (self->tab_manager) {
        TabManager *tm = TAB_MANAGER(self->tab_manager);
        AdwTabView *view = tab_manager_get_view(tm);
        if (view) {
            int n_pages = adw_tab_view_get_n_pages(view);
            for (int i = 0; i < n_pages; i++) {
                AdwTabPage *page = adw_tab_view_get_nth_page(view, i);
                if (!page) {
                    continue;
                }

                GtkWidget *child = adw_tab_page_get_child(page);
                if (child && g_object_get_data(G_OBJECT(child), "myterminal-welcome-page")) {
                    welcome_page_refresh_ui(child);
                    adw_tab_page_set_title(page, _("Welcome"));
                    break;
                }
            }
        }
    }
}

/* 侧边栏切换按钮回调 */
static void
on_sidebar_toggle_clicked(GtkToggleButton *button, gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    gboolean active = gtk_toggle_button_get_active(button);
    gtk_widget_set_visible(self->session_sidebar, active);

    if (active) {
        int sidebar_width = 140;
        gtk_widget_get_size_request(self->session_sidebar, &sidebar_width, NULL);
        gtk_paned_set_position(GTK_PANED(self->paned), sidebar_width + 8);
    } else {
        gtk_paned_set_position(GTK_PANED(self->paned), 0);
    }
}

/* 动作回调 - 新建串口连接 */
static void
new_serial_activated(GSimpleAction *action G_GNUC_UNUSED,
                     GVariant *parameter G_GNUC_UNUSED,
                     gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    show_serial_dialog(GTK_WINDOW(self));
}

/* 动作回调 - 新建SSH连接 */
static void
new_ssh_activated(GSimpleAction *action G_GNUC_UNUSED,
                  GVariant *parameter G_GNUC_UNUSED,
                  gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    show_ssh_dialog(GTK_WINDOW(self));
}

/* 动作回调 - 网络串口转发 */
static void
net_serial_activated(GSimpleAction *action G_GNUC_UNUSED,
                     GVariant *parameter G_GNUC_UNUSED,
                     gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    show_netserial_dialog(GTK_WINDOW(self));
}

/* 动作回调 - 启动串口网络转发 */
static void
start_forward_activated(GSimpleAction *action G_GNUC_UNUSED,
                        GVariant *parameter G_GNUC_UNUSED,
                        gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    show_forward_dialog(GTK_WINDOW(self));
}

/* 动作回调 - 关闭当前Tab */
static void
close_tab_activated(GSimpleAction *action G_GNUC_UNUSED,
                    GVariant *parameter G_GNUC_UNUSED,
                    gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    tab_manager_close_current(TAB_MANAGER(self->tab_manager));
}

/* 动作回调 - 下一个Tab */
static void
next_tab_activated(GSimpleAction *action G_GNUC_UNUSED,
                   GVariant *parameter G_GNUC_UNUSED,
                   gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    tab_manager_next_tab(TAB_MANAGER(self->tab_manager));
}

/* 动作回调 - 上一个Tab */
static void
prev_tab_activated(GSimpleAction *action G_GNUC_UNUSED,
                   GVariant *parameter G_GNUC_UNUSED,
                   gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    tab_manager_prev_tab(TAB_MANAGER(self->tab_manager));
}

/* 动作回调 - 外观设置 */
static void
settings_activated(GSimpleAction *action G_GNUC_UNUSED,
                   GVariant *parameter G_GNUC_UNUSED,
                   gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    show_settings_dialog(GTK_WINDOW(self));
}

/* 动作回调 - 串口参数模板 */
static void
serial_templates_activated(GSimpleAction *action G_GNUC_UNUSED,
                           GVariant *parameter G_GNUC_UNUSED,
                           gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    show_serial_dialog(GTK_WINDOW(self));
}



/* 动作回调 - 关键词告警 */
static void
keyword_alerts_activated(GSimpleAction *action G_GNUC_UNUSED,
                         GVariant *parameter G_GNUC_UNUSED,
                         gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    show_keyword_dialog(GTK_WINDOW(self));
}

/* 动作回调 - 警报记录 */
static void
alert_log_activated(GSimpleAction *action G_GNUC_UNUSED,
                    GVariant *parameter G_GNUC_UNUSED,
                    gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    show_alert_log_dialog(GTK_WINDOW(self));
}

/* 原始数据发送适配器 */
static void
send_data_adapter(const guint8 *data, gsize len, gpointer user_data)
{
    TerminalTab *tab = TERMINAL_TAB(user_data);
    terminal_tab_send_data(tab, data, len);
}

/* 文件选择回调 */
static void
on_send_file_open_cb(GObject *source, GAsyncResult *result, gpointer user_data)
{
    GtkFileDialog *dialog = GTK_FILE_DIALOG(source);
    TerminalTab *tab = TERMINAL_TAB(user_data);
    GError *error = NULL;
    
    GFile *file = gtk_file_dialog_open_finish(dialog, result, &error);
    if (!file) {
        if (!g_error_matches(error, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_DISMISSED))
            g_warning("File selection error: %s", error ? error->message : "Unknown");
        g_clear_error(&error);
        g_object_unref(tab);
        return;
    }
    
    char *filepath = g_file_get_path(file);
    g_object_unref(file);
    
    g_message("Starting file transfer (ZMODEM): %s", filepath);
    
    FileTransferState *state = file_transfer_start_send_zmodem(filepath, send_data_adapter, tab, &error);
    if (!state) {
        char *body = g_strdup_printf(_("Send failed: %s"), error ? error->message : _("Unknown error"));
        show_error_dialog(GTK_WIDGET(tab), _("Error"), body);
        g_free(body);
        g_clear_error(&error);
    } else {
        terminal_tab_set_file_transfer_state(tab, state);
        show_info_dialog(GTK_WIDGET(tab), _("Notice"), _("ZMODEM transfer started. Please wait for it to finish."));
    }
    
    g_free(filepath);
    g_object_unref(tab);
}

/* 动作回调 - 发送文件 */
static void
send_file_activated(GSimpleAction *action G_GNUC_UNUSED,
                    GVariant *parameter G_GNUC_UNUSED,
                    gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    GtkWidget *tab = tab_manager_get_current_page(TAB_MANAGER(self->tab_manager));
    
    if (!tab || !TERMINAL_IS_TAB(tab)) {
        show_info_dialog(GTK_WIDGET(self), _("Notice"), _("Please select a terminal tab first."));
        return;
    }
    
    /* 使用 GtkFileDialog (GTK 4.10+) */
    GtkFileDialog *chooser = gtk_file_dialog_new();
    gtk_file_dialog_set_title(chooser, _("Select a File to Send"));
    gtk_file_dialog_set_modal(chooser, TRUE);
    gtk_file_dialog_open(chooser, GTK_WINDOW(self), NULL, on_send_file_open_cb, g_object_ref(tab));
    g_object_unref(chooser);
}

/* 动作回调 - 水平分屏（分隔线水平 → 上下两个窗格） */
static void
split_horizontal_activated(GSimpleAction *action G_GNUC_UNUSED,
                           GVariant *parameter G_GNUC_UNUSED,
                           gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    /* 2 行平铺（上下） */
    do_split_current(self, 2, 1);
}

/* 动作回调 - 垂直分屏（分隔线垂直 → 左右两个窗格） */
static void
split_vertical_activated(GSimpleAction *action G_GNUC_UNUSED,
                         GVariant *parameter G_GNUC_UNUSED,
                         gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    /* 2 列平铺（左右） */
    do_split_current(self, 1, 2);
}

/* 动作回调 - 取消分屏 */
static void
unsplit_activated(GSimpleAction *action G_GNUC_UNUSED,
                  GVariant *parameter G_GNUC_UNUSED,
                  gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    do_untile(self);
}

/* 网格平铺动作 (2x2, 2x3, 3x2, 3x3) */
static void
tile_2x2_activated(GSimpleAction *action G_GNUC_UNUSED,
                   GVariant *parameter G_GNUC_UNUSED,
                   gpointer user_data)
{
    do_tile_terminals(MY_TERMINAL_WINDOW(user_data), 2, 2);
}

static void
tile_2x3_activated(GSimpleAction *action G_GNUC_UNUSED,
                   GVariant *parameter G_GNUC_UNUSED,
                   gpointer user_data)
{
    do_tile_terminals(MY_TERMINAL_WINDOW(user_data), 2, 3);
}

static void
tile_3x2_activated(GSimpleAction *action G_GNUC_UNUSED,
                   GVariant *parameter G_GNUC_UNUSED,
                   gpointer user_data)
{
    do_tile_terminals(MY_TERMINAL_WINDOW(user_data), 3, 2);
}

static void
tile_3x3_activated(GSimpleAction *action G_GNUC_UNUSED,
                   GVariant *parameter G_GNUC_UNUSED,
                   gpointer user_data)
{
    do_tile_terminals(MY_TERMINAL_WINDOW(user_data), 3, 3);
}

/* 动作回调 - 切换多终端执行栏 */
static void
toggle_multi_exec_activated(GSimpleAction *action G_GNUC_UNUSED,
                            GVariant *parameter G_GNUC_UNUSED,
                            gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    
    if (!self->multi_exec_bar) return;
    
    gboolean visible = gtk_widget_get_visible(self->multi_exec_bar);
    gtk_widget_set_visible(self->multi_exec_bar, !visible);
    
    if (!visible) {
        /* Refresh tab list when showing */
        multi_exec_bar_refresh_tabs(MULTI_EXEC_BAR(self->multi_exec_bar));
    }
}

/* 动作回调 - 切换SFTP面板 */
static void
toggle_sftp_activated(GSimpleAction *action G_GNUC_UNUSED,
                      GVariant *parameter G_GNUC_UNUSED,
                      gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    
    /* 获取当前SSH终端的session */
    GtkWidget *current_page = tab_manager_get_current_page(TAB_MANAGER(self->tab_manager));
    if (!current_page || !SSH_IS_TERMINAL(current_page)) {
        show_info_dialog(GTK_WIDGET(self), _("Notice"), _("Connect to an SSH server before using SFTP."));
        return;
    }
    
    /* 获取SSH配置 */
    const SSHConfig *config = ssh_terminal_get_config(SSH_TERMINAL(current_page));
    if (!config) {
        g_warning("No SSH config available");
        return;
    }
    
    /* 创建/切换SFTP面板 */
    if (!self->sftp_panel) {
        self->sftp_panel = sftp_panel_new();
        gtk_box_append(GTK_BOX(self->content_box), self->sftp_panel);
    }
    
    gboolean visible = gtk_widget_get_visible(self->sftp_panel);
    
    if (!visible) {
        /* 连接SFTP (使用独立连接) */
        GError *error = NULL;
        /* 注意: 这里假设是Password认证，如果使用了PrivateKey或Passphrase需要额外处理 */
        /* 目前只支持Password认证的独立连接 */
        const char *password = config->password ? config->password : "";
        
        if (!sftp_panel_connect_with_credentials(SFTP_PANEL(self->sftp_panel), 
                                                 config->hostname,
                                                 config->port,
                                                 config->username,
                                                 password,
                                                 &error)) {
            g_warning("SFTP connect failed: %s", error ? error->message : "Unknown");
            
            /* 显示错误对话框 */
            char *err_body = g_strdup_printf(_("SFTP connection failed: %s"), error ? error->message : _("Unknown error"));
            show_error_dialog(GTK_WIDGET(self), _("Error"), err_body);
            g_free(err_body);
            g_clear_error(&error);
            return;
        }
    }
    
    gtk_widget_set_visible(self->sftp_panel, !visible);
}

/* 动作回调 - SSH端口转发 */
static void
ssh_tunnel_activated(GSimpleAction *action G_GNUC_UNUSED,
                     GVariant *parameter G_GNUC_UNUSED,
                     gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    
    /* 获取当前SSH终端的session */
    GtkWidget *current_page = tab_manager_get_current_page(TAB_MANAGER(self->tab_manager));
    if (!current_page || !SSH_IS_TERMINAL(current_page)) {
        show_info_dialog(GTK_WIDGET(self), _("Notice"), _("Connect to an SSH server before using port forwarding."));
        return;
    }
    
    ssh_session session = ssh_terminal_get_session(SSH_TERMINAL(current_page));
    if (!session) {
        g_warning("No SSH session available");
        return;
    }
    
    show_tunnel_dialog(GTK_WINDOW(self), session);
}

/* 动作回调 - 设置日志路径 */
static void
log_settings_finish(GObject *source_object, GAsyncResult *res, gpointer user_data)
{
    GtkFileDialog *dialog = GTK_FILE_DIALOG(source_object);
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    GError *error = NULL;
    
    GFile *folder = gtk_file_dialog_select_folder_finish(dialog, res, &error);
    if (folder) {
        char *path = g_file_get_path(folder);
        
        GtkApplication *app = gtk_window_get_application(GTK_WINDOW(self));
        AppConfig *config = my_terminal_app_get_config(MY_TERMINAL_APP(app));
        if (config) {
            app_config_set_log_save_path(config, path);
            app_config_save(config);
            my_terminal_window_show_toast(self, _("Log save path updated"));
        }
        
        g_free(path);
        g_object_unref(folder);
    } else {
        if (error) {
            /* Cancelled or error */
            if (error) g_error_free(error);
        }
    }

    g_object_unref(self);
}

static void
log_settings_activated(GSimpleAction *action G_GNUC_UNUSED,
                       GVariant *parameter G_GNUC_UNUSED,
                       gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    
    GtkFileDialog *dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, _("Select Log Directory"));
    
    /* 尝试显示当前路径 */
    /* 由于GtkFileDialog API限制，无法直接预设路径为GFile without custom handling, keeping it simple for now */
    
    gtk_file_dialog_select_folder(dialog, GTK_WINDOW(self), NULL, log_settings_finish, g_object_ref(self));
    g_object_unref(dialog);
}

static void
my_terminal_window_init(MyTerminalWindow *self)
{
    self->stats_timer_id = 0;
    self->serial_scan_timer_id = 0;
    self->known_serial_ports = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);

    /* 设置窗口属性 */
    gtk_window_set_title(GTK_WINDOW(self), _("MyTerminal"));
    gtk_window_set_default_size(GTK_WINDOW(self), 1024, 768);
    gtk_window_set_resizable(GTK_WINDOW(self), TRUE);
    
    /* 注册窗口动作 */
    static const GActionEntry win_entries[] = {
        {"new-serial", new_serial_activated, NULL, NULL, NULL, {0}},
        {"new-ssh", new_ssh_activated, NULL, NULL, NULL, {0}},
        {"net-serial", net_serial_activated, NULL, NULL, NULL, {0}},
        {"start-forward", start_forward_activated, NULL, NULL, NULL, {0}},
        {"send-file", send_file_activated, NULL, NULL, NULL, {0}},
        {"close-tab", close_tab_activated, NULL, NULL, NULL, {0}},
        {"next-tab", next_tab_activated, NULL, NULL, NULL, {0}},
        {"prev-tab", prev_tab_activated, NULL, NULL, NULL, {0}},
        {"settings", settings_activated, NULL, NULL, NULL, {0}},
        {"log-settings", log_settings_activated, NULL, NULL, NULL, {0}},
        {"serial-templates", serial_templates_activated, NULL, NULL, NULL, {0}},
        {"keyword-alerts", keyword_alerts_activated, NULL, NULL, NULL, {0}},
        {"alert-log", alert_log_activated, NULL, NULL, NULL, {0}},
        {"split-horizontal", split_horizontal_activated, NULL, NULL, NULL, {0}},
        {"split-vertical", split_vertical_activated, NULL, NULL, NULL, {0}},
        {"unsplit", unsplit_activated, NULL, NULL, NULL, {0}},
        {"tile-2x2", tile_2x2_activated, NULL, NULL, NULL, {0}},
        {"tile-2x3", tile_2x3_activated, NULL, NULL, NULL, {0}},
        {"tile-3x2", tile_3x2_activated, NULL, NULL, NULL, {0}},
        {"tile-3x3", tile_3x3_activated, NULL, NULL, NULL, {0}},
        {"toggle-multi-exec", toggle_multi_exec_activated, NULL, NULL, NULL, {0}},
        {"toggle-sftp", toggle_sftp_activated, NULL, NULL, NULL, {0}},
        {"ssh-tunnel", ssh_tunnel_activated, NULL, NULL, NULL, {0}},
    };
    
    g_action_map_add_action_entries(G_ACTION_MAP(self),
                                    win_entries,
                                    G_N_ELEMENTS(win_entries),
                                    self);
    
    /* 主布局Box */
    self->main_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(self->main_box, "myterminal-mainbox");

    GtkCssProvider *window_css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(window_css,
        ".myterminal-mainbox headerbar {"
        "    min-height: 24px;"
        "    padding-top: 0;"
        "    padding-bottom: 0;"
        "}"
        ".myterminal-mainbox headerbar button {"
        "    min-height: 18px;"
        "    padding: 0 4px;"
        "}"
        ".myterminal-mainbox headerbar .title {"
        "    font-size: 0.9em;"
        "}"
        ".myterminal-mainbox popovermenubar {"
        "    min-height: 28px;"
        "}"
        ".myterminal-mainbox.myterminal-compact-ui headerbar {"
        "    min-height: 22px;"
        "}"
        ".myterminal-mainbox.myterminal-compact-ui headerbar button {"
        "    min-height: 16px;"
        "    padding: 0 3px;"
        "}"
        ".myterminal-mainbox .global-terminal-toolbar {"
        "    min-height: 30px;"
        "    padding: 2px 4px;"
        "    border-bottom: 1px solid alpha(@theme_fg_color, 0.08);"
        "}"
        ".myterminal-mainbox .global-terminal-quickbar {"
        "    min-height: 28px;"
        "    padding: 2px 4px;"
        "    border-top: 1px solid alpha(@theme_fg_color, 0.08);"
        "}"
        ".myterminal-mainbox .global-terminal-sendbox {"
        "    min-height: 32px;"
        "    padding: 3px 4px;"
        "    border-top: 1px solid alpha(@theme_fg_color, 0.08);"
        "}");
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(),
        GTK_STYLE_PROVIDER(window_css),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(window_css);

    if (window_should_use_compact_ui(self)) {
        gtk_widget_add_css_class(self->main_box, "myterminal-compact-ui");
    }
    
    /* 标题栏 - 使用AdwHeaderBar */
    self->header_bar = adw_header_bar_new();
    adw_header_bar_set_show_title(ADW_HEADER_BAR(self->header_bar), TRUE);
    
    /* 标题 */
    GtkWidget *title_widget = adw_window_title_new(_("MyTerminal"), NULL);
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(self->header_bar), title_widget);
    
    /* 侧边栏切换按钮 */
    self->sidebar_toggle = gtk_toggle_button_new();
    
    GtkWidget *btn_content = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(btn_content), "sidebar-show-symbolic");
    adw_button_content_set_label(ADW_BUTTON_CONTENT(btn_content), _("Sessions"));
    gtk_button_set_child(GTK_BUTTON(self->sidebar_toggle), btn_content);
    
    gtk_widget_set_tooltip_text(self->sidebar_toggle, _("Show or hide the session sidebar"));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(self->sidebar_toggle), TRUE);
    g_signal_connect(self->sidebar_toggle, "toggled", G_CALLBACK(on_sidebar_toggle_clicked), self);
    adw_header_bar_pack_start(ADW_HEADER_BAR(self->header_bar), self->sidebar_toggle);
    
    /* 网格平铺按钮 (工具栏入口) */
    GMenu *tile_menu = g_menu_new();
    g_menu_append(tile_menu, _("2×2 Grid"), "win.tile-2x2");
    g_menu_append(tile_menu, _("2×3 Grid"), "win.tile-2x3");
    g_menu_append(tile_menu, _("3×2 Grid"), "win.tile-3x2");
    g_menu_append(tile_menu, _("3×3 Grid"), "win.tile-3x3");
    
    GtkWidget *tile_button = gtk_menu_button_new();
    gtk_widget_set_tooltip_text(tile_button, _("Tile terminals in a grid"));
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(tile_button), "view-grid-symbolic");
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(tile_button), G_MENU_MODEL(tile_menu));
    adw_header_bar_pack_start(ADW_HEADER_BAR(self->header_bar), tile_button);
    g_object_unref(tile_menu);
    
    gtk_box_append(GTK_BOX(self->main_box), self->header_bar);
    
    /* 菜单栏 */
    self->menubar_model = menubar_create_model();
    GtkWidget *menubar = gtk_popover_menu_bar_new_from_model(self->menubar_model);
    gtk_box_append(GTK_BOX(self->main_box), menubar);
    
    /* GtkPaned 分割布局 (侧边栏 | 内容区域) */
    self->paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_set_vexpand(self->paned, TRUE);
    gtk_widget_set_hexpand(self->paned, TRUE);
    gtk_box_append(GTK_BOX(self->main_box), self->paned);
    
    /* 会话侧边栏 (左侧) */
    self->session_sidebar = session_sidebar_new(GTK_WINDOW(self));
    gtk_paned_set_start_child(GTK_PANED(self->paned), self->session_sidebar);
    gtk_paned_set_shrink_start_child(GTK_PANED(self->paned), TRUE);
    gtk_paned_set_resize_start_child(GTK_PANED(self->paned), FALSE);
    
    int sidebar_width = 180;
    gtk_widget_get_size_request(self->session_sidebar, &sidebar_width, NULL);
    gtk_paned_set_position(GTK_PANED(self->paned), sidebar_width + 8);

    if (window_should_use_compact_sidebar(self)) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(self->sidebar_toggle), FALSE);
    }
    
    /* 内容区域 (右侧) */
    self->content_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(self->content_box, TRUE);
    gtk_widget_set_hexpand(self->content_box, TRUE);
    gtk_paned_set_end_child(GTK_PANED(self->paned), self->content_box);
    gtk_paned_set_shrink_end_child(GTK_PANED(self->paned), TRUE);
    gtk_paned_set_resize_end_child(GTK_PANED(self->paned), TRUE);
    
    /* Tab管理器 */
    self->tab_manager = tab_manager_new();
    gtk_widget_set_vexpand(self->tab_manager, TRUE);
    gtk_widget_set_hexpand(self->tab_manager, TRUE);

    /* 切换 tab 时刷新状态栏（连接信息/连接状态随当前 tab 变化） */
    AdwTabView *tab_view = tab_manager_get_view(TAB_MANAGER(self->tab_manager));
    g_signal_connect(tab_view, "notify::selected-page",
                     G_CALLBACK(on_tab_selected_changed), self);
    
    /* 全局顶部工具栏容器（显示当前聚焦终端的工具栏） */
    self->global_toolbar_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_add_css_class(self->global_toolbar_box, "global-terminal-toolbar");
    gtk_widget_set_hexpand(self->global_toolbar_box, TRUE);
    gtk_box_append(GTK_BOX(self->content_box), self->global_toolbar_box);
    
    /* 多终端执行栏 (默认隐藏) */
    self->multi_exec_bar = multi_exec_bar_new(TAB_MANAGER(self->tab_manager));
    gtk_widget_set_visible(self->multi_exec_bar, FALSE);
    gtk_box_append(GTK_BOX(self->content_box), self->multi_exec_bar);
    
    gtk_box_append(GTK_BOX(self->content_box), self->tab_manager);
    
    /* 全局快速命令栏容器（显示当前聚焦终端的快速命令） */
    self->global_quickbar_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_add_css_class(self->global_quickbar_box, "global-terminal-quickbar");
    gtk_widget_set_hexpand(self->global_quickbar_box, TRUE);
    gtk_box_append(GTK_BOX(self->content_box), self->global_quickbar_box);
    
    /* 全局底部发送栏容器（显示当前聚焦终端的发送栏） */
    self->global_sendbox_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_add_css_class(self->global_sendbox_box, "global-terminal-sendbox");
    gtk_widget_set_hexpand(self->global_sendbox_box, TRUE);
    gtk_box_append(GTK_BOX(self->content_box), self->global_sendbox_box);

    /* 状态栏放在主布局底部，避免在低分辨率下被内容区挤出可视区域 */
    self->statusbar = statusbar_new();
    gtk_box_append(GTK_BOX(self->main_box), self->statusbar);
    
    /* 设置窗口内容 - 使用 ToastOverlay 包裹以支持 Toast 通知 */
    self->toast_overlay = adw_toast_overlay_new();
    adw_toast_overlay_set_child(ADW_TOAST_OVERLAY(self->toast_overlay), self->main_box);
    adw_application_window_set_content(ADW_APPLICATION_WINDOW(self), self->toast_overlay);
    
    /* 添加欢迎页面 */
    GtkWidget *welcome = welcome_page_new();
    tab_manager_add_tab(TAB_MANAGER(self->tab_manager), welcome, _("Welcome"), FALSE);

    /* 初始化全局控制栏（欢迎页时隐藏） */
    self->controls_ref_init = FALSE;
    gtk_widget_set_visible(self->global_toolbar_box, FALSE);
    gtk_widget_set_visible(self->global_sendbox_box, FALSE);
    gtk_widget_set_visible(self->global_quickbar_box, FALSE);

    /* 状态栏字节计数定时器 (每 500ms 刷新一次) */
    self->stats_timer_id = g_timeout_add(500, on_stats_timer, self);

    /* 启动时自动打开当前已存在的串口，随后持续监测新插入串口 */
    sync_serial_ports(self, FALSE);
    self->serial_scan_timer_id = g_timeout_add(SERIAL_SCAN_INTERVAL_MS, on_serial_scan_timer, self);

}

static gboolean
on_stats_timer(gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    GtkWidget *tab = tab_manager_get_current_page(TAB_MANAGER(self->tab_manager));
    if (tab && TERMINAL_IS_TAB(tab)) {
        guint64 rx = terminal_tab_get_rx_bytes(TERMINAL_TAB(tab));
        guint64 tx = terminal_tab_get_tx_bytes(TERMINAL_TAB(tab));
        statusbar_set_rx_count(MY_TERMINAL_STATUSBAR(self->statusbar), rx);
        statusbar_set_tx_count(MY_TERMINAL_STATUSBAR(self->statusbar), tx);
    }

    /* 定时刷新平铺子窗口标题栏的连接状态 */
    TileContainer *tile = get_current_tile_container(self);
    if (tile) {
        GPtrArray *terms = tile_container_get_terminals(tile);
        for (guint i = 0; terms && i < terms->len; i++) {
            GtkWidget *term = g_ptr_array_index(terms, i);
            if (term && TERMINAL_IS_TAB(term)) {
                terminal_tab_update_title(TERMINAL_TAB(term));
            }
        }
        if (terms) g_ptr_array_free(terms, TRUE);
    }
    return G_SOURCE_CONTINUE;
}

/* 根据当前选中的 tab 刷新状态栏的连接信息与连接状态 */
static void
refresh_statusbar_for_current_tab(MyTerminalWindow *self)
{
    if (!self) return;

    GtkWidget *tab = tab_manager_get_current_page(TAB_MANAGER(self->tab_manager));
    Statusbar *bar = MY_TERMINAL_STATUSBAR(self->statusbar);

    if (!tab || !TERMINAL_IS_TAB(tab)) {
        /* 非终端页面（如欢迎页）：恢复默认状态 */
        statusbar_set_connection_info(bar, "---");
        statusbar_set_status(bar, STATUSBAR_STATUS_DISCONNECTED);
        return;
    }

    const char *conn_id = terminal_tab_get_connection_id(TERMINAL_TAB(tab));
    gboolean connected = terminal_tab_is_connected(TERMINAL_TAB(tab));

    if (conn_id && *conn_id) {
        statusbar_set_connection_info(bar, conn_id);
    } else {
        statusbar_set_connection_info(bar, "---");
    }

    statusbar_set_status(bar, connected ? STATUSBAR_STATUS_CONNECTED : STATUSBAR_STATUS_DISCONNECTED);
}

static void
on_tab_selected_changed(GObject *view G_GNUC_UNUSED,
                        GParamSpec *pspec G_GNUC_UNUSED,
                        gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    refresh_statusbar_for_current_tab(self);
    update_global_controls(self);
}

/* 平铺格子聚焦变化：刷新全局控制栏 */
static void
on_tile_focused_changed(TileContainer *tile G_GNUC_UNUSED,
                        GtkWidget *focused G_GNUC_UNUSED,
                        gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    update_global_controls(self);
}

/* 获取当前聚焦的终端：
 * - 当前 tab 是普通终端 → 返回它
 * - 当前 tab 是平铺容器 → 返回容器中聚焦的终端
 * - 其他（欢迎页等）→ NULL */
static TerminalTab *
get_focused_terminal(MyTerminalWindow *self)
{
    if (!self || !self->tab_manager) return NULL;
    GtkWidget *cur = tab_manager_get_current_page(TAB_MANAGER(self->tab_manager));
    if (!cur) return NULL;

    if (MY_IS_TILE_CONTAINER(cur)) {
        GtkWidget *focused = tile_container_get_focused(MY_TILE_CONTAINER(cur));
        if (focused && TERMINAL_IS_TAB(focused)) {
            return TERMINAL_TAB(focused);
        }
        /* 平铺容器无聚焦终端：用第一个 */
        GPtrArray *terms = tile_container_get_terminals(MY_TILE_CONTAINER(cur));
        TerminalTab *ret = NULL;
        if (terms && terms->len > 0) {
            GtkWidget *first = g_ptr_array_index(terms, 0);
            if (first && TERMINAL_IS_TAB(first)) ret = TERMINAL_TAB(first);
        }
        if (terms) g_ptr_array_free(terms, TRUE);
        return ret;
    }

    if (TERMINAL_IS_TAB(cur)) {
        return TERMINAL_TAB(cur);
    }
    return NULL;
}

/* 把聚焦终端的工具栏/发送栏挂载到全局容器；若终端变化则先卸载旧的 */
static void
update_global_controls(MyTerminalWindow *self)
{
    if (!self) return;

    TerminalTab *focus = get_focused_terminal(self);
    TerminalTab *old = NULL;

    /* 取出旧的弱引用（若对象已销毁则自动为 NULL） */
    if (self->controls_ref_init) {
        old = g_weak_ref_get(&self->controls_terminal_ref);
    }

    if (old == focus) {
        if (old) g_object_unref(old);
        return;
    }

    /* 卸载旧终端控制栏 */
    if (old) {
        GtkWidget *old_tb = terminal_tab_get_toolbar(old);
        GtkWidget *old_sb = terminal_tab_get_send_box(old);
        GtkWidget *old_qb = terminal_tab_get_quick_bar(old);
        if (old_tb && GTK_IS_WIDGET(old_tb) &&
            gtk_widget_get_parent(old_tb) == self->global_toolbar_box) {
            gtk_box_remove(GTK_BOX(self->global_toolbar_box), old_tb);
        }
        if (old_sb && GTK_IS_WIDGET(old_sb) &&
            gtk_widget_get_parent(old_sb) == self->global_sendbox_box) {
            gtk_box_remove(GTK_BOX(self->global_sendbox_box), old_sb);
        }
        if (old_qb && GTK_IS_WIDGET(old_qb) &&
            gtk_widget_get_parent(old_qb) == self->global_quickbar_box) {
            gtk_box_remove(GTK_BOX(self->global_quickbar_box), old_qb);
        }
        g_object_unref(old);
    }

    /* 挂载新终端控制栏 */
    if (focus && GTK_IS_WIDGET(focus)) {
        GtkWidget *tb = terminal_tab_get_toolbar(focus);
        GtkWidget *sb = terminal_tab_get_send_box(focus);
        GtkWidget *qb = terminal_tab_get_quick_bar(focus);
        if (tb && GTK_IS_WIDGET(tb) && gtk_widget_get_parent(tb) == NULL) {
            gtk_widget_set_visible(tb, TRUE);
            gtk_box_append(GTK_BOX(self->global_toolbar_box), tb);
        }
        if (sb && GTK_IS_WIDGET(sb) && gtk_widget_get_parent(sb) == NULL) {
            gtk_widget_set_visible(sb, TRUE);
            gtk_box_append(GTK_BOX(self->global_sendbox_box), sb);
        }
        if (qb && GTK_IS_WIDGET(qb) && gtk_widget_get_parent(qb) == NULL) {
            gtk_widget_set_visible(qb, TRUE);
            gtk_box_append(GTK_BOX(self->global_quickbar_box), qb);
        }
        gtk_widget_set_visible(self->global_toolbar_box, TRUE);
        gtk_widget_set_visible(self->global_sendbox_box, TRUE);
        gtk_widget_set_visible(self->global_quickbar_box, TRUE);
    } else {
        gtk_widget_set_visible(self->global_toolbar_box, FALSE);
        gtk_widget_set_visible(self->global_sendbox_box, FALSE);
        gtk_widget_set_visible(self->global_quickbar_box, FALSE);
    }

    /* 更新弱引用 */
    if (focus) {
        if (!self->controls_ref_init) {
            g_weak_ref_init(&self->controls_terminal_ref, focus);
            self->controls_ref_init = TRUE;
        } else {
            g_weak_ref_set(&self->controls_terminal_ref, focus);
        }
    } else if (self->controls_ref_init) {
        g_weak_ref_set(&self->controls_terminal_ref, NULL);
    }
}

/* 获取当前 tab 中的平铺容器（若当前 tab 内容已是 TileContainer） */
static TileContainer *
get_current_tile_container(MyTerminalWindow *self)
{
    if (!self || !self->tab_manager) return NULL;
    GtkWidget *cur = tab_manager_get_current_page(TAB_MANAGER(self->tab_manager));
    if (cur && MY_IS_TILE_CONTAINER(cur)) {
        return MY_TILE_CONTAINER(cur);
    }
    return NULL;
}

/* 延后填充平铺网格的 idle 回调数据 */
typedef struct {
    GPtrArray *contents;
    GtkWidget *tile;
    MyTerminalWindow *window;
} TileFillData;

static gboolean
tile_fill_idle(TileFillData *fd)
{
    if (!fd || !fd->tile || !MY_IS_TILE_CONTAINER(fd->tile)) return G_SOURCE_REMOVE;

    for (guint i = 0; fd->contents && i < fd->contents->len; i++) {
        GtkWidget *term = g_ptr_array_index(fd->contents, i);
        if (!GTK_IS_WIDGET(term)) continue;
        if (!TERMINAL_IS_TAB(term)) continue;
        tile_container_add_terminal(MY_TILE_CONTAINER(fd->tile), term);
        /* 平铺模式：显示标题栏，隐藏自带控制栏（由全局接管） */
        terminal_tab_set_tiled_mode(TERMINAL_TAB(term), TRUE);
        terminal_tab_update_title(TERMINAL_TAB(term));
        terminal_tab_set_title_close_callback(TERMINAL_TAB(term),
                                              on_tile_terminal_close, fd->window);
        /* 释放 do_tile_terminals 中的保护引用；置 NULL 标记已处理，
         * destroy 不再释放，避免双重 unref */
        g_object_unref(term);
        fd->contents->pdata[i] = NULL;
    }
    /* 平铺后刷新全局控制栏（聚焦网格第一个终端） */
    if (fd->window) update_global_controls(fd->window);
    return G_SOURCE_REMOVE;
}

static void
tile_fill_destroy(TileFillData *fd)
{
    if (!fd) return;
    if (fd->contents) {
        /* 释放未处理终端（idle 未运行的项）的保护引用 */
        for (guint i = 0; i < fd->contents->len; i++) {
            GtkWidget *term = g_ptr_array_index(fd->contents, i);
            if (term && TERMINAL_IS_TAB(term)) g_object_unref(term);
        }
        g_ptr_array_free(fd->contents, TRUE);
    }
    g_free(fd);
}

/* 分屏（Split）：只对当前 tab 操作。
 * - 若当前已是平铺容器：调整预设行列（扩展对应方向的分割）
 * - 否则：把当前终端包装进 R×C 网格（空余格子等待新连接填充）
 * 与网格平铺（Grid）不同，Split 不收集其他 tab。 */
static void
do_split_current(MyTerminalWindow *self, int rows, int cols)
{
    if (!self || !self->tab_manager) return;

    TabManager *tm = TAB_MANAGER(self->tab_manager);
    GtkWidget *cur = tab_manager_get_current_page(tm);
    if (!cur) return;

    /* 如果当前已经是平铺容器，仅调整预设 */
    if (MY_IS_TILE_CONTAINER(cur)) {
        tile_container_set_preset(MY_TILE_CONTAINER(cur), rows, cols);
        return;
    }

    /* 非终端内容（如欢迎页）不参与分屏 */
    if (!TERMINAL_IS_TAB(cur)) return;

    GtkWidget *tile = tile_container_new();
    tile_container_set_preset(MY_TILE_CONTAINER(tile), rows, cols);
    /* 先把当前终端从页取出并临时持有引用，再替换当前页为空 tile，
     * 确保关闭旧页时终端不被销毁，且其他 tab 保留 */
    g_object_ref(cur);
    gtk_widget_unparent(cur);
    tab_manager_replace_current_page(tm, tile, _("Tiled"));
    gtk_widget_set_visible(tile, TRUE);
    /* 格子聚焦变化时刷新全局控制栏 */
    g_signal_connect(tile, TILE_CONTAINER_SIGNAL_FOCUSED_CHANGED,
                     G_CALLBACK(on_tile_focused_changed), self);
    tile_container_add_terminal(MY_TILE_CONTAINER(tile), cur);
    g_object_unref(cur);
    /* 平铺模式：显示标题栏 */
    terminal_tab_set_tiled_mode(TERMINAL_TAB(cur), TRUE);
    terminal_tab_update_title(TERMINAL_TAB(cur));
    terminal_tab_set_title_close_callback(TERMINAL_TAB(cur),
                                          on_tile_terminal_close, self);
    update_global_controls(self);
}

/* 网格平铺：把当前所有 tab 的终端内容搬进当前 tab 的平铺容器，并关闭其他 tab */
static void
do_tile_terminals(MyTerminalWindow *self, int rows, int cols)
{
    if (!self || !self->tab_manager) return;

    TabManager *tm = TAB_MANAGER(self->tab_manager);
    AdwTabView *view = tab_manager_get_view(tm);
    if (!view) return;

    int n = adw_tab_view_get_n_pages(view);
    if (n <= 1) {
        /* 只有 1 个 tab：把当前 tab 内容包装进 TileContainer */
        GtkWidget *cur = tab_manager_get_current_page(tm);
        if (!cur) return;

        /* 如果当前已经是平铺容器，仅调整预设 */
        if (MY_IS_TILE_CONTAINER(cur)) {
            tile_container_set_preset(MY_TILE_CONTAINER(cur), rows, cols);
            return;
        }

        /* 非终端内容（如欢迎页）不参与平铺 */
        if (!TERMINAL_IS_TAB(cur)) return;

        GtkWidget *tile = tile_container_new();
        tile_container_set_preset(MY_TILE_CONTAINER(tile), rows, cols);
        /* 先挂载空 tile，再搬入当前内容，确保终端 attach 时网格已显示 */
        tab_manager_replace_current_content(tm, tile);
        gtk_widget_set_visible(tile, TRUE);
        /* 格子聚焦变化时刷新全局控制栏 */
        g_signal_connect(tile, TILE_CONTAINER_SIGNAL_FOCUSED_CHANGED,
                         G_CALLBACK(on_tile_focused_changed), self);
        g_object_ref(cur);
        gtk_widget_unparent(cur);
        tile_container_add_terminal(MY_TILE_CONTAINER(tile), cur);
        g_object_unref(cur);
        /* 平铺模式：显示标题栏 */
        terminal_tab_set_tiled_mode(TERMINAL_TAB(cur), TRUE);
        terminal_tab_update_title(TERMINAL_TAB(cur));
        terminal_tab_set_title_close_callback(TERMINAL_TAB(cur),
                                              on_tile_terminal_close, self);
        update_global_controls(self);
        return;
    }

    /* 收集所有 tab 的终端内容（递归展开平铺容器，排除欢迎页等非终端） */
    GPtrArray *all = tab_manager_get_all_contents(tm);
    GPtrArray *contents = NULL;
    if (all) {
        contents = g_ptr_array_new();
        for (guint i = 0; i < all->len; i++) {
            GtkWidget *page_child = g_ptr_array_index(all, i);
            if (!page_child) continue;

            if (MY_IS_TILE_CONTAINER(page_child)) {
                /* 展开平铺容器内的终端 */
                GPtrArray *tile_terms = tile_container_get_terminals(MY_TILE_CONTAINER(page_child));
                if (tile_terms) {
                    for (guint j = 0; j < tile_terms->len; j++) {
                        GtkWidget *term = g_ptr_array_index(tile_terms, j);
                        if (term && TERMINAL_IS_TAB(term)) {
                            g_ptr_array_add(contents, term);
                        }
                    }
                    g_ptr_array_free(tile_terms, TRUE);
                }
            } else if (TERMINAL_IS_TAB(page_child)) {
                g_ptr_array_add(contents, page_child);
            }
        }
        g_ptr_array_free(all, TRUE);
    }
    if (!contents || contents->len == 0) {
        if (contents) g_ptr_array_free(contents, TRUE);
        return;
    }

    /* 先把所有终端临时持有引用，防止移除过程中被销毁 */
    for (guint i = 0; i < contents->len; i++) {
        GtkWidget *term = g_ptr_array_index(contents, i);
        if (term) g_object_ref(term);
    }

    /* 把所有终端从旧页/旧网格取出（移除页引用/网格+数组引用） */
    for (guint i = 0; i < contents->len; i++) {
        GtkWidget *term = g_ptr_array_index(contents, i);
        if (!term) continue;
        /* 若在平铺容器内，用 remove_terminal 移除（释放数组+grid 引用）；
         * 若在 tab 页内，直接 unparent（释放页引用） */
        GtkWidget *parent = gtk_widget_get_parent(term);
        if (parent && MY_IS_TILE_CONTAINER(parent)) {
            tile_container_remove_terminal(MY_TILE_CONTAINER(parent), term);
        } else if (parent) {
            gtk_widget_unparent(term);
        }
    }

    /* 新建并挂载平铺容器（先挂载，保证后续 attach 时网格已显示） */
    GtkWidget *tile = tile_container_new();
    tile_container_set_preset(MY_TILE_CONTAINER(tile), rows, cols);
    tab_manager_replace_current_content(tm, tile);
    gtk_widget_set_visible(tile, TRUE);
    /* 格子聚焦变化时刷新全局控制栏 */
    g_signal_connect(tile, TILE_CONTAINER_SIGNAL_FOCUSED_CHANGED,
                     G_CALLBACK(on_tile_focused_changed), self);

    /* 终端加入网格，需要延后一帧执行：tile 刚挂载时 grid 尚未 realized，
     * 立即 attach 的终端无法被 map（表现为子窗口不可见）。
     * 延后到下一事件循环后，grid 已完成 realize，attach 才能正常显示。 */
    TileFillData *fd = g_new0(TileFillData, 1);
    fd->contents = contents;
    fd->tile = tile;
    fd->window = self;
    /* 使用 g_idle_add 延后填充；用销毁时清理 */
    g_idle_add_full(G_PRIORITY_DEFAULT_IDLE,
                    (GSourceFunc)tile_fill_idle, fd,
                    (GDestroyNotify)tile_fill_destroy);
}

/* 平铺子窗口标题栏关闭按钮：从网格移除该终端并关闭 */
static void
on_tile_terminal_close(TerminalTab *term, gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    if (!self || !term) return;

    TileContainer *tile = get_current_tile_container(self);
    if (!tile) return;

    GtkWidget *widget = GTK_WIDGET(term);
    /* 保护引用，避免 remove_terminal 释放数组+grid 引用后终端被销毁 */
    g_object_ref(widget);
    terminal_tab_disconnect(term);
    tile_container_remove_terminal(tile, widget);
    g_object_unref(widget);  /* remove_terminal 已释放数组引用，这里释放保护引用 */

    /* 若网格已空，切换回欢迎页 */
    if (tile_container_get_terminal_count(tile) == 0) {
        GtkWidget *welcome = welcome_page_new();
        tab_manager_replace_current_content(TAB_MANAGER(self->tab_manager), welcome);
    }

    update_global_controls(self);
}

/* 取消平铺：把网格中的终端拆分为独立 tab */
static void
do_untile(MyTerminalWindow *self)
{
    if (!self || !self->tab_manager) return;

    TileContainer *tile = get_current_tile_container(self);
    if (!tile) return;

    GPtrArray *terms = tile_container_get_terminals(tile);
    if (!terms || terms->len == 0) {
        if (terms) g_ptr_array_free(terms, TRUE);
        return;
    }

    TabManager *tm = TAB_MANAGER(self->tab_manager);

    /* 先保护所有终端引用：clear 会释放数组+grid 引用，若不加保护终端会销毁 */
    for (guint i = 0; i < terms->len; i++) {
        GtkWidget *term = g_ptr_array_index(terms, i);
        if (term) g_object_ref(term);
    }

    /* clear：从 grid 移除并清空数组（释放数组/grid 引用，保护引用使终端存活） */
    tile_container_clear(tile);

    /* 第一个终端保留在当前 tab */
    GtkWidget *first = g_ptr_array_index(terms, 0);
    terminal_tab_set_tiled_mode(TERMINAL_TAB(first), FALSE);
    tab_manager_replace_current_content(tm, first);

    /* 其余终端各开一个新 tab */
    for (guint i = 1; i < terms->len; i++) {
        GtkWidget *term = g_ptr_array_index(terms, i);
        if (!term || !TERMINAL_IS_TAB(term)) continue;
        terminal_tab_set_tiled_mode(TERMINAL_TAB(term), FALSE);
        const char *conn_id = terminal_tab_get_connection_id(TERMINAL_TAB(term));
        char *title = conn_id && *conn_id ? g_strdup(conn_id) : g_strdup(_("Terminal"));
        tab_manager_add_tab(tm, term, title, TRUE);
        g_free(title);
    }

    /* 释放引用（保护引用 + clear 转移的引用；此时每个终端已被新 tab 页持有） */
    for (guint i = 0; i < terms->len; i++) {
        GtkWidget *term = g_ptr_array_index(terms, i);
        if (term) {
            g_object_unref(term);  /* clear 转移的数组引用 */
            g_object_unref(term);  /* 保护引用 */
        }
    }

    g_ptr_array_free(terms, TRUE);

    /* 取消平铺后刷新全局控制栏 */
    update_global_controls(self);
}

/* 新建连接时，若当前 tab 是平铺网格且未满，则将终端加入网格并返回 TRUE；
 * 否则返回 FALSE（调用方应新开 tab）。 */
static gboolean
try_add_terminal_to_current_tile(MyTerminalWindow *self, GtkWidget *terminal)
{
    TileContainer *tile = get_current_tile_container(self);
    if (!tile) return FALSE;

    /* 网格已满时自动扩列加入；仅当已达最大 4x4 上限时才新开 tab */
    if (tile_container_get_capacity(tile) >= 16 && tile_container_is_full(tile)) {
        return FALSE;
    }

    gtk_widget_unparent(terminal);
    tile_container_add_terminal(tile, terminal);
    gtk_widget_set_visible(terminal, TRUE);
    tile_container_set_focused(tile, terminal);
    terminal_tab_set_tiled_mode(TERMINAL_TAB(terminal), TRUE);
    terminal_tab_update_title(TERMINAL_TAB(terminal));
    terminal_tab_set_title_close_callback(TERMINAL_TAB(terminal),
                                          on_tile_terminal_close, self);
    return TRUE;
}

static void
my_terminal_window_dispose(GObject *object)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(object);

    if (self->stats_timer_id) {
        g_source_remove(self->stats_timer_id);
        self->stats_timer_id = 0;
    }

    if (self->serial_scan_timer_id) {
        g_source_remove(self->serial_scan_timer_id);
        self->serial_scan_timer_id = 0;
    }

    if (self->known_serial_ports) {
        g_hash_table_destroy(self->known_serial_ports);
        self->known_serial_ports = NULL;
    }

    if (self->controls_ref_init) {
        g_weak_ref_clear(&self->controls_terminal_ref);
        self->controls_ref_init = FALSE;
    }

    g_clear_object(&self->menubar_model);
    
    G_OBJECT_CLASS(my_terminal_window_parent_class)->dispose(object);
}

static void
my_terminal_window_class_init(MyTerminalWindowClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    
    object_class->dispose = my_terminal_window_dispose;
}

MyTerminalWindow *
my_terminal_window_new(MyTerminalApp *app)
{
    return g_object_new(MY_TERMINAL_TYPE_WINDOW,
                        "application", app,
                        NULL);
}

void
my_terminal_window_add_serial_tab(MyTerminalWindow *self, SerialConfig *config)
{
    GtkWidget *existing_tab = tab_manager_find_tab_by_connection_id(TAB_MANAGER(self->tab_manager),
                                                                    config ? config->port_name : NULL);
    if (existing_tab) {
        tab_manager_switch_to_tab(TAB_MANAGER(self->tab_manager), existing_tab);
        return;
    }

    GtkWidget *terminal = serial_terminal_new(config);

    /* 尝试加入当前平铺网格（若当前 tab 是网格且未满） */
    gboolean added_to_tile = try_add_terminal_to_current_tile(self, terminal);
    if (!added_to_tile) {
        char *title = config->port_name ? g_path_get_basename(config->port_name) : g_strdup(_("Serial"));
        tab_manager_add_tab(TAB_MANAGER(self->tab_manager), terminal, title, TRUE);
        g_free(title);
    }
    
    /* 设置连接ID用于保存外观配置 */
    terminal_tab_set_connection_id(TERMINAL_TAB(terminal), config->port_name);
    
    /* 加载保存的外观配置 */
    GtkApplication *app = gtk_window_get_application(GTK_WINDOW(self));
    if (app && MY_TERMINAL_IS_APP(app)) {
        AppConfig *app_cfg = my_terminal_app_get_config(MY_TERMINAL_APP(app));
        TerminalAppearance *appearance = app_config_get_terminal_appearance(app_cfg, config->port_name);
        if (appearance) {
            terminal_tab_set_colors(TERMINAL_TAB(terminal), appearance->bg_color, appearance->fg_color, appearance->cursor_color, appearance->selection_color);
            terminal_tab_set_font(TERMINAL_TAB(terminal), appearance->font);
            terminal_tab_set_cursor_shape(TERMINAL_TAB(terminal), appearance->cursor_shape);
            terminal_tab_set_cursor_blink(TERMINAL_TAB(terminal), appearance->cursor_blink);
            terminal_appearance_free(appearance);
        }
    }
    
    /* 连接 */
    terminal_tab_connect(TERMINAL_TAB(terminal));
    
    /* 更新状态栏 */
    char *info = g_strdup_printf("%s %d 8N1", config->port_name, config->baud_rate);
    statusbar_set_connection_info(MY_TERMINAL_STATUSBAR(self->statusbar), info);
    statusbar_set_status(MY_TERMINAL_STATUSBAR(self->statusbar), STATUSBAR_STATUS_CONNECTED);
    g_free(info);

    /* 刷新全局控制栏（新终端可能成为当前聚焦终端） */
    update_global_controls(self);
}

void
my_terminal_window_add_ssh_tab(MyTerminalWindow *self, SSHConfig *config)
{
    GtkWidget *terminal = ssh_terminal_new(config);

    /* 尝试加入当前平铺网格（若当前 tab 是网格且未满） */
    gboolean added_to_tile = try_add_terminal_to_current_tile(self, terminal);
    if (!added_to_tile) {
        char *title = g_strdup_printf("%s@%s", config->username, config->hostname);
        tab_manager_add_tab(TAB_MANAGER(self->tab_manager), terminal, title, TRUE);
        g_free(title);
    }
    
    /* 设置连接ID */
    char *conn_id = g_strdup_printf("%s@%s:%d", config->username, config->hostname, config->port);
    terminal_tab_set_connection_id(TERMINAL_TAB(terminal), conn_id);
    
    /* 加载保存的外观配置 */
    GtkApplication *app = gtk_window_get_application(GTK_WINDOW(self));
    if (app && MY_TERMINAL_IS_APP(app)) {
        AppConfig *app_cfg = my_terminal_app_get_config(MY_TERMINAL_APP(app));
        TerminalAppearance *appearance = app_config_get_terminal_appearance(app_cfg, conn_id);
        if (appearance) {
            terminal_tab_set_colors(TERMINAL_TAB(terminal), appearance->bg_color, appearance->fg_color, appearance->cursor_color, appearance->selection_color);
            terminal_tab_set_font(TERMINAL_TAB(terminal), appearance->font);
            terminal_tab_set_cursor_shape(TERMINAL_TAB(terminal), appearance->cursor_shape);
            terminal_tab_set_cursor_blink(TERMINAL_TAB(terminal), appearance->cursor_blink);
            terminal_appearance_free(appearance);
        }
    }
    g_free(conn_id);
    
    /* 连接 */
    terminal_tab_connect(TERMINAL_TAB(terminal));
    
    /* 更新状态栏 */
    char *info = g_strdup_printf("SSH: %s@%s:%d", config->username, config->hostname, config->port);
    statusbar_set_connection_info(MY_TERMINAL_STATUSBAR(self->statusbar), info);
    g_free(info);

    /* 刷新全局控制栏（新终端可能成为当前聚焦终端） */
    update_global_controls(self);
}

void
my_terminal_window_add_net_serial_tab(MyTerminalWindow *self)
{
    /* Deprecated, shows dialog instead */
    show_netserial_dialog(GTK_WINDOW(self));
}

void
my_terminal_window_add_net_serial_tab_with_config(MyTerminalWindow *self, NetSerialConfig *config)
{
    GtkWidget *terminal = net_terminal_new(config);

    /* 尝试加入当前平铺网格 */
    gboolean added_to_tile = try_add_terminal_to_current_tile(self, terminal);
    if (!added_to_tile) {
        char *title = g_strdup_printf("%s:%d", config->address, config->port);
        tab_manager_add_tab(TAB_MANAGER(self->tab_manager), terminal, title, TRUE);
        g_free(title);
    }

    /* 连接 */
    terminal_tab_connect(TERMINAL_TAB(terminal));

    /* 刷新全局控制栏 */
    update_global_controls(self);
}

void
my_terminal_window_add_server_tab(MyTerminalWindow *self, ForwardConfig *config)
{
    GtkWidget *terminal = server_terminal_new(config);
    
    /* 尝试加入当前平铺网格 */
    gboolean added_to_tile = try_add_terminal_to_current_tile(self, terminal);
    if (!added_to_tile) {
        const char *source_name = config->source_terminal ? 
            terminal_tab_get_connection_id(config->source_terminal) : "Unknown";
        const char *proto = config->protocol == 0 ? "TCP" : "UDP";
        char *title = g_strdup_printf("Fwd: %s (%s:%d)", source_name, proto, config->local_port);
        tab_manager_add_tab(TAB_MANAGER(self->tab_manager), terminal, title, TRUE);
        g_free(title);
    }
    
    /* 连接 */
    terminal_tab_connect(TERMINAL_TAB(terminal));

    /* 刷新全局控制栏 */
    update_global_controls(self);
}



void
my_terminal_window_apply_config(MyTerminalWindow *self, AppConfig *config)
{
    if (!self || !config) return;
    
    TabManager *tm = TAB_MANAGER(self->tab_manager);
    AdwTabView *view = tab_manager_get_view(tm);
    int n_pages = adw_tab_view_get_n_pages(view);
    
    for (int i = 0; i < n_pages; i++) {
        AdwTabPage *page = adw_tab_view_get_nth_page(view, i);
        GtkWidget *child = adw_tab_page_get_child(page);
        
        if (TERMINAL_IS_TAB(child)) {
            terminal_tab_set_font(TERMINAL_TAB(child), app_config_get_font(config));
            terminal_tab_set_scrollback(TERMINAL_TAB(child), app_config_get_scrollback_lines(config));
        }
    }
    
    /* 更新其他全局设置 */
    AdwStyleManager *style_manager = adw_style_manager_get_default();
    const char *theme = app_config_get_theme(config);
    if (g_strcmp0(theme, "Solarized Dark") == 0 || g_strcmp0(theme, "Dracula") == 0 || g_strcmp0(theme, "One Dark") == 0 || g_strcmp0(theme, "Nord") == 0) {
        adw_style_manager_set_color_scheme(style_manager, ADW_COLOR_SCHEME_FORCE_DARK);
    } else if (g_strcmp0(theme, "Solarized Light") == 0) {
        adw_style_manager_set_color_scheme(style_manager, ADW_COLOR_SCHEME_FORCE_LIGHT);
    } else {
        adw_style_manager_set_color_scheme(style_manager, ADW_COLOR_SCHEME_DEFAULT);
    }
}

void
my_terminal_window_close_current_tab(MyTerminalWindow *self)
{
    tab_manager_close_current(TAB_MANAGER(self->tab_manager));
}

void
my_terminal_window_show_welcome(MyTerminalWindow *self)
{
    GtkWidget *welcome = welcome_page_new();
    tab_manager_add_tab(TAB_MANAGER(self->tab_manager), welcome, _("Welcome"), FALSE);
}

void
my_terminal_window_update_statusbar(MyTerminalWindow *self, const char *status)
{
    statusbar_set_status(MY_TERMINAL_STATUSBAR(self->statusbar), status);
}

TabManager *
my_terminal_window_get_tab_manager(MyTerminalWindow *self)
{
    return TAB_MANAGER(self->tab_manager);
}

Statusbar *
my_terminal_window_get_statusbar(MyTerminalWindow *self)
{
    return MY_TERMINAL_STATUSBAR(self->statusbar);
}

TerminalTab *
my_terminal_window_get_active_terminal(MyTerminalWindow *self)
{
    GtkWidget *page = tab_manager_get_current_page(TAB_MANAGER(self->tab_manager));
    if (page && TERMINAL_IS_TAB(page)) {
        return TERMINAL_TAB(page);
    }
    return NULL;
}

void
my_terminal_window_refresh_session_sidebar(MyTerminalWindow *self)
{
    if (self && self->session_sidebar) {
        session_sidebar_reload(SESSION_SIDEBAR(self->session_sidebar));
    }
}

void
my_terminal_window_show_toast(MyTerminalWindow *self, const char *message)
{
    if (!self || !self->toast_overlay || !message) return;
    
    AdwToast *toast = adw_toast_new(message);
    adw_toast_set_timeout(toast, 5);  /* 5秒后自动消失 */
    adw_toast_overlay_add_toast(ADW_TOAST_OVERLAY(self->toast_overlay), toast);
}
