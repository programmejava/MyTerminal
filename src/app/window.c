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
#include "../terminal/serial_terminal.h"
#include "../terminal/ssh_terminal.h"
#include "../terminal/net_terminal.h"
#include "../terminal/server_terminal.h"
#include "../utils/file_transfer.h"
#include "../ui/dialogs/keyword_dialog.h"
#include "../ui/dialogs/alert_log_dialog.h"
#include "../ui/split_container.h"
#include "../ui/multi_exec_bar.h"
#include "../ui/sftp_panel.h"
#include "../ui/dialogs/tunnel_dialog.h"
#include "../terminal/ssh_terminal.h"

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
    
    /* 菜单 */
    GMenuModel *menubar_model;
};

G_DEFINE_TYPE(MyTerminalWindow, my_terminal_window, ADW_TYPE_APPLICATION_WINDOW)

/* 侧边栏切换按钮回调 */
static void
on_sidebar_toggle_clicked(GtkToggleButton *button, gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    gboolean active = gtk_toggle_button_get_active(button);
    gtk_widget_set_visible(self->session_sidebar, active);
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

/* 发送文件进度回调 */
static void
on_file_transfer_progress(gsize bytes_sent, gsize total_bytes, gpointer user_data G_GNUC_UNUSED)
{
    /* TODO: 更新状态栏进度 */
    g_debug("发送进度: %lu / %lu", bytes_sent, total_bytes);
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
on_send_file_response(GtkNativeDialog *dialog, int response, gpointer user_data)
{
    GtkFileChooser *chooser = GTK_FILE_CHOOSER(dialog);
    TerminalTab *tab = TERMINAL_TAB(user_data);
    GError *error = NULL;
    
    if (response == GTK_RESPONSE_ACCEPT) {
        GFile *file = gtk_file_chooser_get_file(chooser);
        char *filepath = g_file_get_path(file);
        
        g_message("开始发送文件 (ZMODEM): %s", filepath);
        
        FileTransferState *state = file_transfer_start_send_zmodem(filepath, send_data_adapter, tab, &error);
        if (!state) {
            GtkWidget *msg = gtk_message_dialog_new(NULL, GTK_DIALOG_MODAL,
                GTK_MESSAGE_ERROR, GTK_BUTTONS_OK, "发送失败: %s", error->message);
            g_signal_connect(msg, "response", G_CALLBACK(gtk_window_destroy), NULL);
            gtk_widget_show(msg);
            g_clear_error(&error); 
        } else {
            /* 将状态绑定到 Tab，以便处理回传数据 */
            terminal_tab_set_file_transfer_state(tab, state);
            
            GtkWidget *msg = gtk_message_dialog_new(NULL, GTK_DIALOG_MODAL,
                GTK_MESSAGE_INFO, GTK_BUTTONS_OK, "ZMODEM 发送已启动，请等待传输完成...");
            g_signal_connect(msg, "response", G_CALLBACK(gtk_window_destroy), NULL);
            gtk_widget_show(msg);
        }
        
        g_free(filepath);
        g_object_unref(file);
    }
    
    g_object_unref(dialog);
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
        GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(self), GTK_DIALOG_MODAL,
            GTK_MESSAGE_WARNING, GTK_BUTTONS_OK, "请先选择一个终端Tab");
        g_signal_connect(dlg, "response", G_CALLBACK(gtk_window_destroy), NULL);
        gtk_widget_show(dlg);
        return;
    }
    
    /* 创建文件选择器 */
    GtkFileChooserNative *chooser = gtk_file_chooser_native_new("选择要发送的文件",
        GTK_WINDOW(self), GTK_FILE_CHOOSER_ACTION_OPEN, "打开", "取消");
        
    g_signal_connect(chooser, "response", G_CALLBACK(on_send_file_response), tab); /* 将当前Tab传给回调 */
    gtk_native_dialog_show(GTK_NATIVE_DIALOG(chooser));
}

/* 动作回调 - 水平分屏 */
static void
split_horizontal_activated(GSimpleAction *action G_GNUC_UNUSED,
                           GVariant *parameter G_GNUC_UNUSED,
                           gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    TabManager *tm = TAB_MANAGER(self->tab_manager);
    
    /* Get current tab's container */
    GtkWidget *current_tab = tab_manager_get_current_page(tm);
    if (!current_tab) {
        g_warning("No current tab for split");
        return;
    }
    
    /* 检查当前内容是否已经是分屏 */
    GtkWidget *parent = gtk_widget_get_parent(current_tab);
    if (!parent || !GTK_IS_PANED(parent)) {
        /* 首次分屏：用GtkPaned包裹当前内容 */
        
        /* 如果是SSH终端，提示用户 */
        if (SSH_IS_TERMINAL(current_tab)) {
            GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(self), 
                GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
                "分屏功能暂不支持SSH终端。\n请使用 文件→连接SSH 创建新标签页");
            g_signal_connect(dlg, "response", G_CALLBACK(gtk_window_destroy), NULL);
            gtk_window_present(GTK_WINDOW(dlg));
            return;
        }
        
        /* 提示用户 - 当前版本分屏需要开新标签页 */
        GtkWidget *info = gtk_message_dialog_new(GTK_WINDOW(self),
            GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
            "水平分屏: 请使用新标签页并排窗口显示。\n\n提示: 您可以拖动标签页到独立窗口实现分屏效果");
        g_signal_connect(info, "response", G_CALLBACK(gtk_window_destroy), NULL);
        gtk_window_present(GTK_WINDOW(info));
        return;
    }
    
    g_message("Already in split mode or unsupported layout");
}

/* 动作回调 - 垂直分屏 */
static void
split_vertical_activated(GSimpleAction *action G_GNUC_UNUSED,
                         GVariant *parameter G_GNUC_UNUSED,
                         gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    TabManager *tm = TAB_MANAGER(self->tab_manager);
    
    GtkWidget *current_tab = tab_manager_get_current_page(tm);
    if (!current_tab) {
        g_warning("No current tab for split");
        return;
    }
    
    /* 检查当前内容是否已经是分屏 */
    GtkWidget *parent = gtk_widget_get_parent(current_tab);
    if (!parent || !GTK_IS_PANED(parent)) {
        /* 如果是SSH终端，提示用户 */
        if (SSH_IS_TERMINAL(current_tab)) {
            GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(self), 
                GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
                "分屏功能暂不支持SSH终端。\n请使用 文件→连接SSH 创建新标签页");
            g_signal_connect(dlg, "response", G_CALLBACK(gtk_window_destroy), NULL);
            gtk_window_present(GTK_WINDOW(dlg));
            return;
        }
        
        /* 提示用户 */
        GtkWidget *info = gtk_message_dialog_new(GTK_WINDOW(self),
            GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
            "垂直分屏: 请使用新标签页上下窗口显示。\n\n提示: 您可以拖动标签页到独立窗口实现分屏效果");
        g_signal_connect(info, "response", G_CALLBACK(gtk_window_destroy), NULL);
        gtk_window_present(GTK_WINDOW(info));
        return;
    }
    
    g_message("Already in split mode or unsupported layout");
}

/* 动作回调 - 取消分屏 */
static void
unsplit_activated(GSimpleAction *action G_GNUC_UNUSED,
                  GVariant *parameter G_GNUC_UNUSED,
                  gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    TabManager *tm = TAB_MANAGER(self->tab_manager);
    
    GtkWidget *current_tab = tab_manager_get_current_page(tm);
    if (!current_tab) {
        g_warning("No current tab for unsplit");
        return;
    }
    
    g_message("Unsplit requested for current tab");
    
    /* TODO: Remove split from current container */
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
        /* 显示提示：需要先连接SSH */
        GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(self), 
            GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
            "请先连接SSH服务器后再使用SFTP功能");
        g_signal_connect(dlg, "response", G_CALLBACK(gtk_window_destroy), NULL);
        gtk_window_present(GTK_WINDOW(dlg));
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
            GtkWidget *err_dlg = gtk_message_dialog_new(GTK_WINDOW(self),
                GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR, GTK_BUTTONS_OK,
                "SFTP连接失败: %s", error ? error->message : "未知错误");
            g_signal_connect(err_dlg, "response", G_CALLBACK(gtk_window_destroy), NULL);
            gtk_window_present(GTK_WINDOW(err_dlg));
            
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
        /* 显示提示：需要先连接SSH */
        GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(self), 
            GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
            "请先连接SSH服务器后再使用端口转发功能");
        g_signal_connect(dlg, "response", G_CALLBACK(gtk_window_destroy), NULL);
        gtk_window_present(GTK_WINDOW(dlg));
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
            my_terminal_window_show_toast(self, "日志保存路径已更新");
        }
        
        g_free(path);
        g_object_unref(folder);
    } else {
        if (error) {
            /* Cancelled or error */
            if (error) g_error_free(error);
        }
    }
}

static void
log_settings_activated(GSimpleAction *action G_GNUC_UNUSED,
                       GVariant *parameter G_GNUC_UNUSED,
                       gpointer user_data)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(user_data);
    
    GtkFileDialog *dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, "选择日志保存目录");
    
    /* 尝试显示当前路径 */
    /* 由于GtkFileDialog API限制，无法直接预设路径为GFile without custom handling, keeping it simple for now */
    
    gtk_file_dialog_select_folder(dialog, GTK_WINDOW(self), NULL, log_settings_finish, self);
    g_object_unref(dialog);
}

static void
my_terminal_window_init(MyTerminalWindow *self)
{
    /* 设置窗口属性 */
    gtk_window_set_title(GTK_WINDOW(self), "串口终端主程序");
    gtk_window_set_default_size(GTK_WINDOW(self), 1024, 768);
    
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
    
    /* 标题栏 - 使用AdwHeaderBar */
    self->header_bar = adw_header_bar_new();
    adw_header_bar_set_show_title(ADW_HEADER_BAR(self->header_bar), TRUE);
    
    /* 标题 */
    GtkWidget *title_widget = adw_window_title_new("串口终端主程序", "多功能终端工具");
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(self->header_bar), title_widget);
    
    /* 侧边栏切换按钮 */
    self->sidebar_toggle = gtk_toggle_button_new();
    
    GtkWidget *btn_content = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(btn_content), "sidebar-show-symbolic");
    adw_button_content_set_label(ADW_BUTTON_CONTENT(btn_content), "会话列表");
    gtk_button_set_child(GTK_BUTTON(self->sidebar_toggle), btn_content);
    
    gtk_widget_set_tooltip_text(self->sidebar_toggle, "显示/隐藏会话侧边栏");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(self->sidebar_toggle), TRUE);
    g_signal_connect(self->sidebar_toggle, "toggled", G_CALLBACK(on_sidebar_toggle_clicked), self);
    adw_header_bar_pack_start(ADW_HEADER_BAR(self->header_bar), self->sidebar_toggle);
    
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
    
    /* 内容区域 (右侧) */
    self->content_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(self->content_box, TRUE);
    gtk_widget_set_hexpand(self->content_box, TRUE);
    gtk_paned_set_end_child(GTK_PANED(self->paned), self->content_box);
    gtk_paned_set_shrink_end_child(GTK_PANED(self->paned), FALSE);
    gtk_paned_set_resize_end_child(GTK_PANED(self->paned), TRUE);
    
    /* Tab管理器 */
    self->tab_manager = tab_manager_new();
    gtk_widget_set_vexpand(self->tab_manager, TRUE);
    gtk_widget_set_hexpand(self->tab_manager, TRUE);
    
    /* 多终端执行栏 (默认隐藏) */
    self->multi_exec_bar = multi_exec_bar_new(TAB_MANAGER(self->tab_manager));
    gtk_widget_set_visible(self->multi_exec_bar, FALSE);
    gtk_box_append(GTK_BOX(self->content_box), self->multi_exec_bar);
    
    gtk_box_append(GTK_BOX(self->content_box), self->tab_manager);
    
    /* 状态栏 */
    self->statusbar = statusbar_new();
    gtk_box_append(GTK_BOX(self->content_box), self->statusbar);
    
    /* 设置窗口内容 - 使用 ToastOverlay 包裹以支持 Toast 通知 */
    self->toast_overlay = adw_toast_overlay_new();
    adw_toast_overlay_set_child(ADW_TOAST_OVERLAY(self->toast_overlay), self->main_box);
    adw_application_window_set_content(ADW_APPLICATION_WINDOW(self), self->toast_overlay);
    
    /* 添加欢迎页面 */
    GtkWidget *welcome = welcome_page_new();
    tab_manager_add_tab(TAB_MANAGER(self->tab_manager), welcome, "欢迎", FALSE);
}

static void
my_terminal_window_dispose(GObject *object)
{
    MyTerminalWindow *self = MY_TERMINAL_WINDOW(object);
    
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
    GtkWidget *terminal = serial_terminal_new(config);
    char *title = g_strdup_printf("%s", config->port_name ? config->port_name : "串口");
    tab_manager_add_tab(TAB_MANAGER(self->tab_manager), terminal, title, TRUE);
    g_free(title);
    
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
    statusbar_set_status(MY_TERMINAL_STATUSBAR(self->statusbar), "已连接");
    g_free(info);
}

void
my_terminal_window_add_ssh_tab(MyTerminalWindow *self, SSHConfig *config)
{
    GtkWidget *terminal = ssh_terminal_new(config);
    char *title = g_strdup_printf("%s@%s", config->username, config->hostname);
    tab_manager_add_tab(TAB_MANAGER(self->tab_manager), terminal, title, TRUE);
    g_free(title);
    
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
    char *title = g_strdup_printf("%s:%d", config->address, config->port);
    tab_manager_add_tab(TAB_MANAGER(self->tab_manager), terminal, title, TRUE);
    g_free(title);
    
    /* 连接 */
    terminal_tab_connect(TERMINAL_TAB(terminal));
}

void
my_terminal_window_add_server_tab(MyTerminalWindow *self, ForwardConfig *config)
{
    GtkWidget *terminal = server_terminal_new(config);
    
    const char *source_name = config->source_terminal ? 
        terminal_tab_get_connection_id(config->source_terminal) : "Unknown";
    const char *proto = config->protocol == 0 ? "TCP" : "UDP";
    char *title = g_strdup_printf("Fwd: %s (%s:%d)", source_name, proto, config->local_port);
    tab_manager_add_tab(TAB_MANAGER(self->tab_manager), terminal, title, TRUE);
    g_free(title);
    
    /* 连接 */
    terminal_tab_connect(TERMINAL_TAB(terminal));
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
    tab_manager_add_tab(TAB_MANAGER(self->tab_manager), welcome, "欢迎", FALSE);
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
