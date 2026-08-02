/*
 * MyTerminal - 串口终端程序
 * ssh_dialog.c - SSH连接对话框实现 (使用AdwDialog)
 */

#include "ssh_dialog.h"
#include "dialog_utils.h"
#include <adwaita.h>
#include "../../app/window.h"
#include <pwd.h>
#include <unistd.h>
#include <json-glib/json-glib.h>
#include "../../app/application.h"
#include "../../config/app_config.h"
#include "../../utils/secret_utils.h"
#include "../../i18n.h"

typedef struct {
    GtkWindow *parent;
    GtkWindow *window;
    
    /* 连接信息 */
    GtkWidget *host_entry;
    GtkWidget *port_entry;
    GtkWidget *user_entry;
    
    /* 认证方式 */
    GtkWidget *password_radio;
    GtkWidget *key_radio;
    GtkWidget *password_entry;
    GtkWidget *key_path_entry;
    GtkWidget *key_browse_btn;
    GtkWidget *passphrase_entry;
    GtkWidget *key_box;
    GtkWidget *password_box;
    
    /* 高级设置 */
    GtkWidget *advanced_revealer;
    GtkWidget *term_entry;
    GtkWidget *timeout_entry;
    
    gboolean advanced_visible;
} SSHDialogData;

/* 获取当前用户名 */
static const char *
get_current_username(void)
{
    struct passwd *pw = getpwuid(getuid());
    return pw ? pw->pw_name : "";
}

/* 认证类型切换 */
static void
on_auth_type_changed(GtkCheckButton *button G_GNUC_UNUSED, gpointer user_data)
{
    SSHDialogData *data = (SSHDialogData *)user_data;
    gboolean use_password = gtk_check_button_get_active(GTK_CHECK_BUTTON(data->password_radio));
    
    gtk_widget_set_sensitive(data->password_box, use_password);
    gtk_widget_set_sensitive(data->key_box, !use_password);
}

/* 浏览私钥文件 */
static void
on_key_file_selected(GObject *source, GAsyncResult *result, gpointer user_data)
{
    GtkFileDialog *dialog = GTK_FILE_DIALOG(source);
    GtkWidget *key_path_entry = GTK_WIDGET(user_data);
    
    GFile *file = gtk_file_dialog_open_finish(dialog, result, NULL);
    if (file) {
        char *path = g_file_get_path(file);
        gtk_editable_set_text(GTK_EDITABLE(key_path_entry), path);
        g_free(path);
        g_object_unref(file);
    }

    g_object_unref(key_path_entry);
}

static void
on_browse_key_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    SSHDialogData *data = (SSHDialogData *)user_data;
    
    GtkFileDialog *dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, _("Select Private Key File"));
    
    const char *home = g_get_home_dir();
    char *ssh_dir = g_build_filename(home, ".ssh", NULL);
    GFile *initial_folder = g_file_new_for_path(ssh_dir);
    gtk_file_dialog_set_initial_folder(dialog, initial_folder);
    g_object_unref(initial_folder);
    g_free(ssh_dir);
    
    gtk_file_dialog_open(dialog,
                         GTK_WINDOW(data->parent),
                         NULL,
                         on_key_file_selected,
                         g_object_ref(data->key_path_entry));
    g_object_unref(dialog);
}

/* 高级设置切换 */
static void
on_advanced_toggle(GtkButton *button, gpointer user_data)
{
    SSHDialogData *data = (SSHDialogData *)user_data;
    data->advanced_visible = !data->advanced_visible;
    gtk_revealer_set_reveal_child(GTK_REVEALER(data->advanced_revealer), data->advanced_visible);
    gtk_button_set_label(button, data->advanced_visible ? _("Hide Advanced Settings") : _("Show Advanced Settings"));
}

/* 确定按钮回调 */
static void
on_ok_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    SSHDialogData *data = (SSHDialogData *)user_data;
    
    SSHConfig *config = ssh_config_new();
    char *hostname = g_strdup(gtk_editable_get_text(GTK_EDITABLE(data->host_entry)));
    char *username = g_strdup(gtk_editable_get_text(GTK_EDITABLE(data->user_entry)));
    char *term_type = g_strdup(gtk_editable_get_text(GTK_EDITABLE(data->term_entry)));
    g_strstrip(hostname);
    g_strstrip(username);
    g_strstrip(term_type);
    
    g_free(config->hostname);
    config->hostname = hostname;
    config->port = atoi(gtk_editable_get_text(GTK_EDITABLE(data->port_entry)));
    g_free(config->username);
    config->username = username;
    if (config->port <= 0 || config->port > 65535) {
        config->port = 22;
    }
    
    if (gtk_check_button_get_active(GTK_CHECK_BUTTON(data->password_radio))) {
        config->auth_type = 0;
        config->password = g_strdup(gtk_editable_get_text(GTK_EDITABLE(data->password_entry)));
    } else {
        config->auth_type = 1;
        config->private_key_path = g_strdup(gtk_editable_get_text(GTK_EDITABLE(data->key_path_entry)));
        config->passphrase = g_strdup(gtk_editable_get_text(GTK_EDITABLE(data->passphrase_entry)));
    }
    
    g_free(config->term_type);
    config->term_type = (term_type && term_type[0] != '\0') ? term_type : g_strdup("xterm-256color");
    config->timeout_ms = atoi(gtk_editable_get_text(GTK_EDITABLE(data->timeout_entry)));
    if (config->timeout_ms <= 0) {
        config->timeout_ms = 10000;
    }

    if (!config->hostname || config->hostname[0] == '\0' ||
        !config->username || config->username[0] == '\0') {
        ssh_config_free(config);
        gtk_window_destroy(data->window);
        return;
    }
    
    /* 获取主窗口并添加SSH Tab */
    GtkApplication *app = gtk_window_get_application(data->parent);
    if (app) {
        /* 自动保存SSH会话到侧边栏 */
        AppConfig *app_cfg = my_terminal_app_get_config(MY_TERMINAL_APP(app));
        if (app_cfg) {
            JsonBuilder *builder = json_builder_new();
            json_builder_begin_object(builder);
            
            json_builder_set_member_name(builder, "host");
            json_builder_add_string_value(builder, config->hostname);
            json_builder_set_member_name(builder, "port");
            json_builder_add_int_value(builder, config->port);
            json_builder_set_member_name(builder, "username");
            json_builder_add_string_value(builder, config->username);
            json_builder_set_member_name(builder, "auth_type");
            json_builder_add_int_value(builder, config->auth_type);
            
            if (config->auth_type == 0 && config->password) {
                 char *enc = secret_encrypt_string(config->password);
                 json_builder_set_member_name(builder, "password");
                 json_builder_add_string_value(builder, enc ? enc : "");
                 g_free(enc);
            } else if (config->auth_type == 1) {
                 if (config->private_key_path) {
                     json_builder_set_member_name(builder, "private_key_path");
                     json_builder_add_string_value(builder, config->private_key_path);
                 }
                 if (config->passphrase) {
                     char *enc = secret_encrypt_string(config->passphrase);
                     json_builder_set_member_name(builder, "passphrase");
                     json_builder_add_string_value(builder, enc ? enc : "");
                     g_free(enc);
                 }
            }
            
            if (config->term_type) {
                json_builder_set_member_name(builder, "term_type");
                json_builder_add_string_value(builder, config->term_type);
            }
            if (config->timeout_ms > 0) {
                json_builder_set_member_name(builder, "timeout_ms");
                json_builder_add_int_value(builder, config->timeout_ms);
            }
            
            json_builder_end_object(builder);
            
            JsonGenerator *gen = json_generator_new();
            json_generator_set_root(gen, json_builder_get_root(builder));
            char *params_json = json_generator_to_data(gen, NULL);
            
            char *session_name = g_strdup_printf("%s@%s", config->username, config->hostname);
            app_config_add_saved_session(app_cfg, session_name, "ssh", params_json);
            app_config_save(app_cfg);
            
            g_free(params_json);
            g_free(session_name);
            g_object_unref(gen);
            g_object_unref(builder);
        }
        
        GtkWindow *win = gtk_application_get_active_window(app);
        if (win && MY_TERMINAL_IS_WINDOW(win)) {
            my_terminal_window_add_ssh_tab(MY_TERMINAL_WINDOW(win), config);
            /* 刷新会话侧边栏 */
            my_terminal_window_refresh_session_sidebar(MY_TERMINAL_WINDOW(win));
        }
    }
    
    ssh_config_free(config);
    
    /* 关闭对话框 */
    gtk_window_destroy(data->window);
}

static void
on_cancel_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    SSHDialogData *data = (SSHDialogData *)user_data;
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
show_ssh_dialog(GtkWindow *parent)
{
    SSHDialogData *data = g_new0(SSHDialogData, 1);
    data->parent = parent;
    data->advanced_visible = FALSE;
    
    /* 创建标准窗口 */
    data->window = GTK_WINDOW(gtk_window_new());
    gtk_window_set_title(data->window, _("SSH Connection Settings"));
    gtk_window_set_transient_for(data->window, parent);
    gtk_window_set_modal(data->window, FALSE);
    gtk_window_set_resizable(data->window, TRUE);
    dialog_utils_set_adaptive_default_size(data->window, parent, 480, 550);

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
    GtkWidget *title = gtk_label_new(_("SSH Connection Settings"));
    gtk_widget_add_css_class(title, "title-2");
    gtk_widget_set_halign(title, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(main_box), title);
    
    /* 连接信息 */
    GtkWidget *conn_frame = gtk_frame_new(_("Connection Information"));
    GtkWidget *conn_grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(conn_grid), 12);
    gtk_grid_set_row_spacing(GTK_GRID(conn_grid), 8);
    gtk_widget_set_margin_start(conn_grid, 12);
    gtk_widget_set_margin_end(conn_grid, 12);
    gtk_widget_set_margin_top(conn_grid, 8);
    gtk_widget_set_margin_bottom(conn_grid, 8);
    
    gtk_grid_attach(GTK_GRID(conn_grid), gtk_label_new(_("Host:")), 0, 0, 1, 1);
    data->host_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(data->host_entry), "192.168.1.1");
    gtk_widget_set_hexpand(data->host_entry, TRUE);
    gtk_grid_attach(GTK_GRID(conn_grid), data->host_entry, 1, 0, 1, 1);
    
    gtk_grid_attach(GTK_GRID(conn_grid), gtk_label_new(_("Port:")), 0, 1, 1, 1);
    data->port_entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(data->port_entry), "22");
    gtk_widget_set_hexpand(data->port_entry, TRUE);
    gtk_grid_attach(GTK_GRID(conn_grid), data->port_entry, 1, 1, 1, 1);
    
    gtk_grid_attach(GTK_GRID(conn_grid), gtk_label_new(_("Username:")), 0, 2, 1, 1);
    data->user_entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(data->user_entry), get_current_username());
    gtk_widget_set_hexpand(data->user_entry, TRUE);
    gtk_grid_attach(GTK_GRID(conn_grid), data->user_entry, 1, 2, 1, 1);
    
    gtk_frame_set_child(GTK_FRAME(conn_frame), conn_grid);
    gtk_box_append(GTK_BOX(main_box), conn_frame);
    
    /* 认证方式 */
    GtkWidget *auth_frame = gtk_frame_new(_("Authentication"));
    GtkWidget *auth_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(auth_box, 12);
    gtk_widget_set_margin_end(auth_box, 12);
    gtk_widget_set_margin_top(auth_box, 8);
    gtk_widget_set_margin_bottom(auth_box, 8);
    
    data->password_radio = gtk_check_button_new_with_label(_("Password Authentication"));
    gtk_check_button_set_active(GTK_CHECK_BUTTON(data->password_radio), TRUE);
    gtk_box_append(GTK_BOX(auth_box), data->password_radio);
    
    data->key_radio = gtk_check_button_new_with_label(_("Private Key Authentication"));
    gtk_check_button_set_group(GTK_CHECK_BUTTON(data->key_radio), GTK_CHECK_BUTTON(data->password_radio));
    gtk_box_append(GTK_BOX(auth_box), data->key_radio);
    
    /* 密码输入 */
    data->password_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(data->password_box, 24);
    gtk_box_append(GTK_BOX(data->password_box), gtk_label_new(_("Password:")));
    data->password_entry = gtk_entry_new();
    gtk_entry_set_visibility(GTK_ENTRY(data->password_entry), FALSE);
    gtk_widget_set_hexpand(data->password_entry, TRUE);
    gtk_box_append(GTK_BOX(data->password_box), data->password_entry);
    gtk_box_append(GTK_BOX(auth_box), data->password_box);
    
    /* 私钥设置 */
    data->key_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(data->key_box, 24);
    gtk_widget_set_sensitive(data->key_box, FALSE);
    
    GtkWidget *key_path_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_append(GTK_BOX(key_path_box), gtk_label_new(_("Private Key:")));
    data->key_path_entry = gtk_entry_new();
    gtk_widget_set_hexpand(data->key_path_entry, TRUE);
    gtk_box_append(GTK_BOX(key_path_box), data->key_path_entry);
    data->key_browse_btn = gtk_button_new_with_label(_("Browse..."));
    g_signal_connect(data->key_browse_btn, "clicked", G_CALLBACK(on_browse_key_clicked), data);
    gtk_box_append(GTK_BOX(key_path_box), data->key_browse_btn);
    gtk_box_append(GTK_BOX(data->key_box), key_path_box);
    
    GtkWidget *pass_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_append(GTK_BOX(pass_box), gtk_label_new(_("Passphrase:")));
    data->passphrase_entry = gtk_entry_new();
    gtk_entry_set_visibility(GTK_ENTRY(data->passphrase_entry), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(data->passphrase_entry), _("Optional"));
    gtk_widget_set_hexpand(data->passphrase_entry, TRUE);
    gtk_box_append(GTK_BOX(pass_box), data->passphrase_entry);
    gtk_box_append(GTK_BOX(data->key_box), pass_box);
    
    gtk_box_append(GTK_BOX(auth_box), data->key_box);
    gtk_frame_set_child(GTK_FRAME(auth_frame), auth_box);
    gtk_box_append(GTK_BOX(main_box), auth_frame);
    
    g_signal_connect(data->password_radio, "toggled", G_CALLBACK(on_auth_type_changed), data);
    
    /* 高级设置 */
    GtkWidget *toggle_btn = gtk_button_new_with_label(_("Show Advanced Settings"));
    gtk_widget_set_halign(toggle_btn, GTK_ALIGN_START);
    g_signal_connect(toggle_btn, "clicked", G_CALLBACK(on_advanced_toggle), data);
    gtk_box_append(GTK_BOX(main_box), toggle_btn);
    
    data->advanced_revealer = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(data->advanced_revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
    
    GtkWidget *adv_frame = gtk_frame_new(_("Advanced Settings"));
    GtkWidget *adv_grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(adv_grid), 12);
    gtk_grid_set_row_spacing(GTK_GRID(adv_grid), 8);
    gtk_widget_set_margin_start(adv_grid, 12);
    gtk_widget_set_margin_end(adv_grid, 12);
    gtk_widget_set_margin_top(adv_grid, 8);
    gtk_widget_set_margin_bottom(adv_grid, 8);
    
    gtk_grid_attach(GTK_GRID(adv_grid), gtk_label_new(_("Terminal Type:")), 0, 0, 1, 1);
    data->term_entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(data->term_entry), "xterm-256color");
    gtk_widget_set_hexpand(data->term_entry, TRUE);
    gtk_grid_attach(GTK_GRID(adv_grid), data->term_entry, 1, 0, 1, 1);
    
    gtk_grid_attach(GTK_GRID(adv_grid), gtk_label_new(_("Timeout (ms):")), 0, 1, 1, 1);
    data->timeout_entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(data->timeout_entry), "10000");
    gtk_widget_set_hexpand(data->timeout_entry, TRUE);
    gtk_grid_attach(GTK_GRID(adv_grid), data->timeout_entry, 1, 1, 1, 1);
    
    gtk_frame_set_child(GTK_FRAME(adv_frame), adv_grid);
    gtk_revealer_set_child(GTK_REVEALER(data->advanced_revealer), adv_frame);
    gtk_box_append(GTK_BOX(main_box), data->advanced_revealer);
    
    /* 按钮 */
    GtkWidget *button_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(button_box, GTK_ALIGN_END);
    gtk_widget_set_margin_top(button_box, 12);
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

SSHConfig *
ssh_config_new(void)
{
    SSHConfig *config = g_new0(SSHConfig, 1);
    config->port = 22;
    config->auth_type = 0;
    config->term_type = g_strdup("xterm-256color");
    config->timeout_ms = 10000;
    config->keepalive_interval = 60;
    return config;
}

SSHConfig *
ssh_config_copy(const SSHConfig *src)
{
    if (!src) return NULL;
    
    SSHConfig *config = g_new0(SSHConfig, 1);
    config->hostname = g_strdup(src->hostname);
    config->port = src->port;
    config->username = g_strdup(src->username);
    config->auth_type = src->auth_type;
    config->password = g_strdup(src->password);
    config->private_key_path = g_strdup(src->private_key_path);
    config->passphrase = g_strdup(src->passphrase);
    config->term_type = g_strdup(src->term_type);
    config->timeout_ms = src->timeout_ms;
    config->keepalive_interval = src->keepalive_interval;
    return config;
}

void
ssh_config_free(SSHConfig *config)
{
    if (config) {
        g_free(config->hostname);
        g_free(config->username);
        g_free(config->password);
        g_free(config->private_key_path);
        g_free(config->passphrase);
        g_free(config->term_type);
        g_free(config);
    }
}
