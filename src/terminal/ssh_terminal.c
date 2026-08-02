/*
 * MyTerminal - 串口终端程序
 * ssh_terminal.c - SSH终端实现
 */

#include "ssh_terminal.h"
#include "../connection/ssh_client.h"
#include "../config/app_config.h"
#include "../app/application.h"
#include "../utils/secret_utils.h"
#include "../i18n.h"
#include <json-glib/json-glib.h>

#define RECONNECT_INTERVAL_MS 5000  /* SSH 自动重连间隔 5 秒 */

struct _SSHTerminal {
    TerminalTab parent_instance;
    
    SSHConfig *config;
    SSHClient *client;
    guint read_source_id;
    guint reconnect_source_id;  /* 自动重连定时器 */
    gboolean auto_reconnect;    /* 是否启用自动重连 */
};

G_DEFINE_TYPE(SSHTerminal, ssh_terminal, TERMINAL_TAB_TYPE)

static gboolean ssh_terminal_connect(TerminalTab *tab);
static void ssh_terminal_disconnect(TerminalTab *tab);
static void ssh_terminal_send_data(TerminalTab *tab, const guint8 *data, gsize len);
static gboolean ssh_terminal_is_connected(TerminalTab *tab);

static void
ssh_terminal_finalize(GObject *object)
{
    SSHTerminal *self = SSH_TERMINAL(object);
    
    ssh_terminal_disconnect(TERMINAL_TAB(self));
    
    if (self->config) {
        ssh_config_free(self->config);
        self->config = NULL;
    }
    
    if (self->client) {
        ssh_client_free(self->client);
        self->client = NULL;
    }
    
    G_OBJECT_CLASS(ssh_terminal_parent_class)->finalize(object);
}

static void
ssh_terminal_dispose(GObject *object)
{
    SSHTerminal *self = SSH_TERMINAL(object);
    
    self->auto_reconnect = FALSE;
    
    /* 在 widget 从容器移除时立即停止定时器，防止回调访问已销毁的 widget */
    if (self->read_source_id > 0) {
        g_source_remove(self->read_source_id);
        self->read_source_id = 0;
    }
    if (self->reconnect_source_id > 0) {
        g_source_remove(self->reconnect_source_id);
        self->reconnect_source_id = 0;
    }
    
    /* 断开连接 */
    if (self->client && ssh_client_is_connected(self->client)) {
        ssh_client_disconnect(self->client);
    }
    
    G_OBJECT_CLASS(ssh_terminal_parent_class)->dispose(object);
}

static void
ssh_terminal_init(SSHTerminal *self)
{
    self->config = NULL;
    self->client = ssh_client_new();
    self->read_source_id = 0;
    self->reconnect_source_id = 0;
    self->auto_reconnect = TRUE;
    
    /* 禁用本地回显，依赖SSH服务器远程回显 */
    terminal_tab_set_local_echo(TERMINAL_TAB(self), FALSE);
}

static void
ssh_terminal_class_init(SSHTerminalClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    TerminalTabClass *tab_class = TERMINAL_TAB_CLASS(klass);
    
    object_class->dispose = ssh_terminal_dispose;
    object_class->finalize = ssh_terminal_finalize;
    
    tab_class->connect = ssh_terminal_connect;
    tab_class->disconnect = ssh_terminal_disconnect;
    tab_class->send_data = ssh_terminal_send_data;
    tab_class->is_connected = ssh_terminal_is_connected;
}

static gboolean ssh_terminal_connect(TerminalTab *tab);

static gboolean
do_ssh_reconnect(gpointer user_data)
{
    SSHTerminal *self = SSH_TERMINAL(user_data);
    self->reconnect_source_id = 0;
    
    if (!self->auto_reconnect) return G_SOURCE_REMOVE;
    
    terminal_tab_append_text(TERMINAL_TAB(self), _("[Auto reconnect] Attempting to reconnect...\n"));
    
    if (!ssh_terminal_connect(TERMINAL_TAB(self))) {
        /* 连接失败，继续等待下一轮 */
        if (self->auto_reconnect && self->reconnect_source_id == 0) {
            char *msg = g_strdup_printf(_("[Auto reconnect] Connection failed, retrying in %d seconds...\n"),
                                        RECONNECT_INTERVAL_MS / 1000);
            terminal_tab_append_text(TERMINAL_TAB(self), msg);
            g_free(msg);
            self->reconnect_source_id = g_timeout_add(RECONNECT_INTERVAL_MS, do_ssh_reconnect, self);
        }
    }
    
    return G_SOURCE_REMOVE;
}

static gboolean
on_data_available(gpointer user_data)
{
    SSHTerminal *self = SSH_TERMINAL(user_data);
    
    if (!self->client || !ssh_client_is_connected(self->client)) {
        /* 如果连接断开，停止定时器 */
        self->read_source_id = 0;
        terminal_tab_append_text(TERMINAL_TAB(self), _("\nConnection closed (EOF)\n"));
        if (self->auto_reconnect && self->reconnect_source_id == 0) {
            char *msg = g_strdup_printf(_("[Auto reconnect] Retrying in %d seconds...\n"),
                                        RECONNECT_INTERVAL_MS / 1000);
            terminal_tab_append_text(TERMINAL_TAB(self), msg);
            g_free(msg);
            self->reconnect_source_id = g_timeout_add(RECONNECT_INTERVAL_MS, do_ssh_reconnect, self);
        }
        return G_SOURCE_REMOVE;
    }
    
    guint8 buffer[4096];
    gssize len = ssh_client_read(self->client, buffer, sizeof(buffer));
    
    if (len > 0) {
        g_debug("SSH received data: len=%zd", len);
        terminal_tab_append_data(TERMINAL_TAB(self), buffer, len, FALSE);
    }
    
    return G_SOURCE_CONTINUE;
}

#include <adwaita.h>
#include "../app/window.h"

/* 更新已保存会话中的密码 */
static void
update_saved_password(SSHTerminal *self)
{
    GApplication *app = g_application_get_default();
    if (!app) return;
    
    AppConfig *config = my_terminal_app_get_config(MY_TERMINAL_APP(app));
    if (!config) return;
    
    GPtrArray *sessions = app_config_get_saved_sessions(config);
    if (!sessions) return;
    
    for (guint i = 0; i < sessions->len; i++) {
        SavedSession *s = g_ptr_array_index(sessions, i);
        if (g_strcmp0(s->type, "ssh") != 0) continue;
        
        JsonParser *parser = json_parser_new();
        if (json_parser_load_from_data(parser, s->params_json, -1, NULL)) {
            JsonObject *obj = json_node_get_object(json_parser_get_root(parser));
            const char *host = json_object_get_string_member(obj, "host");
            const char *user = json_object_get_string_member(obj, "username");
            
            if (host && user && 
                g_strcmp0(host, self->config->hostname) == 0 &&
                g_strcmp0(user, self->config->username) == 0 &&
                self->config->port == json_object_get_int_member(obj, "port")) {
                
                /* Found match. Update password if changed */
                JsonBuilder *builder = json_builder_new();
                json_builder_begin_object(builder);
                
                json_builder_set_member_name(builder, "host");
                json_builder_add_string_value(builder, self->config->hostname);
                json_builder_set_member_name(builder, "port");
                json_builder_add_int_value(builder, self->config->port);
                json_builder_set_member_name(builder, "username");
                json_builder_add_string_value(builder, self->config->username);
                json_builder_set_member_name(builder, "auth_type");
                json_builder_add_int_value(builder, self->config->auth_type);
                
                if (self->config->auth_type == 0 && self->config->password) {
                     char *enc = secret_encrypt_string(self->config->password);
                     json_builder_set_member_name(builder, "password");
                     json_builder_add_string_value(builder, enc ? enc : "");
                     g_free(enc);
                } else if (self->config->auth_type == 1) {
                     if (self->config->private_key_path) {
                         json_builder_set_member_name(builder, "private_key_path");
                         json_builder_add_string_value(builder, self->config->private_key_path);
                     }
                     if (self->config->passphrase) {
                         char *enc = secret_encrypt_string(self->config->passphrase);
                         json_builder_set_member_name(builder, "passphrase");
                         json_builder_add_string_value(builder, enc ? enc : "");
                         g_free(enc);
                     }
                }
                
                if (self->config->term_type) {
                    json_builder_set_member_name(builder, "term_type");
                    json_builder_add_string_value(builder, self->config->term_type);
                }
                if (self->config->timeout_ms > 0) {
                     json_builder_set_member_name(builder, "timeout_ms");
                     json_builder_add_int_value(builder, self->config->timeout_ms);
                }
                
                json_builder_end_object(builder);
                
                JsonGenerator *gen = json_generator_new();
                json_generator_set_root(gen, json_builder_get_root(builder));
                char *new_json = json_generator_to_data(gen, NULL);
                
                if (g_strcmp0(new_json, s->params_json) != 0) {
                     g_free(s->params_json);
                     s->params_json = new_json;
                     app_config_save(config);
                     
                     GtkWindow *win = gtk_application_get_active_window(GTK_APPLICATION(app));
                     if (win && MY_TERMINAL_IS_WINDOW(win)) {
                         my_terminal_window_refresh_session_sidebar(MY_TERMINAL_WINDOW(win));
                     }
                } else {
                     g_free(new_json);
                }
                
                g_object_unref(gen);
                g_object_unref(builder);
                g_object_unref(parser);
                break;
            }
            g_object_unref(parser);
        }
    }
}

typedef struct {
    SSHTerminal *term;
    GtkWidget *entry;
    GtkWidget *dialog;
} RetryData;

static void
on_retry_response(GtkButton *btn G_GNUC_UNUSED, gpointer user_data)
{
    RetryData *data = user_data;
    const char *pass = gtk_editable_get_text(GTK_EDITABLE(data->entry));
    
    if (pass && strlen(pass) > 0) {
        g_free(data->term->config->password);
        data->term->config->password = g_strdup(pass);
        
        terminal_tab_connect(TERMINAL_TAB(data->term));
    }
    
    gtk_window_destroy(GTK_WINDOW(data->dialog));
    g_free(data);
}

static void
on_retry_cancel(GtkButton *btn G_GNUC_UNUSED, gpointer user_data)
{
    RetryData *data = user_data;
    gtk_window_destroy(GTK_WINDOW(data->dialog));
    g_free(data);
}

static void
show_password_retry_dialog(SSHTerminal *self)
{
    GtkWindow *window = GTK_WINDOW(gtk_widget_get_native(GTK_WIDGET(self)));
    
    GtkWidget *dialog = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(dialog), _("Authentication Failed"));
    gtk_window_set_transient_for(GTK_WINDOW(dialog), window);
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(dialog), 300, -1);
    
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    gtk_widget_set_margin_start(box, 20);
    gtk_widget_set_margin_end(box, 20);
    gtk_widget_set_margin_top(box, 20);
    gtk_widget_set_margin_bottom(box, 20);
    
    char *label_text = g_strdup_printf(_("SSH login failed: %s@%s\nEnter a new password:"),
                                       self->config->username, self->config->hostname);
    GtkWidget *label = gtk_label_new(label_text);
    g_free(label_text);
    gtk_box_append(GTK_BOX(box), label);
    
    GtkWidget *entry = gtk_entry_new();
    gtk_entry_set_visibility(GTK_ENTRY(entry), FALSE);
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    gtk_box_append(GTK_BOX(box), entry);
    
    GtkWidget *btn_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(btn_box, GTK_ALIGN_END);
    
    RetryData *data = g_new0(RetryData, 1);
    data->term = self;
    data->entry = entry;
    data->dialog = dialog;
    
    GtkWidget *cancel = gtk_button_new_with_label(_("Cancel"));
    g_signal_connect(cancel, "clicked", G_CALLBACK(on_retry_cancel), data);
    gtk_box_append(GTK_BOX(btn_box), cancel);
    
    GtkWidget *ok = gtk_button_new_with_label(_("OK"));
    gtk_widget_add_css_class(ok, "suggested-action");
    g_signal_connect(ok, "clicked", G_CALLBACK(on_retry_response), data);
    gtk_box_append(GTK_BOX(btn_box), ok);
    
    gtk_box_append(GTK_BOX(box), btn_box);
    gtk_window_set_child(GTK_WINDOW(dialog), box);
    gtk_window_set_default_widget(GTK_WINDOW(dialog), ok);
    
    gtk_window_present(GTK_WINDOW(dialog));
}

static gboolean
ssh_terminal_connect(TerminalTab *tab)
{
    SSHTerminal *self = SSH_TERMINAL(tab);
    GError *error = NULL;
    
    /* 主动连接时启用自动重连 */
    self->auto_reconnect = TRUE;
    
    terminal_tab_append_text(tab, _("Connecting to SSH server...\n"));
    
    if (!ssh_client_connect(self->client, self->config, &error)) {
        char *err_msg = g_strdup_printf(_("SSH connection failed: %s\n"), error ? error->message : _("Unknown error"));
        terminal_tab_append_text(tab, err_msg);
        g_free(err_msg);
        
        /* 如果是认证失败，弹出重试对话框，不自动重连 */
        if (g_error_matches(error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED) ||
            (error && strstr(error->message, "Authentication"))) {
             self->auto_reconnect = FALSE;
             show_password_retry_dialog(self);
        }
        
        if (error) g_error_free(error);
        return FALSE;
    }
    
    /* 连接成功，尝试更新保存的密码 */
    update_saved_password(self);
    
    char *info = g_strdup_printf(_("Connected to %s:%d\n"),
                                  self->config->hostname,
                                  self->config->port);
    terminal_tab_append_text(tab, info);
    g_free(info);
    
    /* 启动读取定时器 */
    if (self->read_source_id > 0) g_source_remove(self->read_source_id);
    self->read_source_id = g_timeout_add(50, on_data_available, self);
    
    return TRUE;
}

static void
ssh_terminal_disconnect(TerminalTab *tab)
{
    SSHTerminal *self = SSH_TERMINAL(tab);
    
    /* 手动断开时关闭自动重连 */
    self->auto_reconnect = FALSE;
    
    if (self->reconnect_source_id > 0) {
        g_source_remove(self->reconnect_source_id);
        self->reconnect_source_id = 0;
    }
    
    if (self->read_source_id > 0) {
        g_source_remove(self->read_source_id);
        self->read_source_id = 0;
    }
    
    if (self->client && ssh_client_is_connected(self->client)) {
        ssh_client_disconnect(self->client);
        terminal_tab_append_text(tab, _("\nDisconnected\n"));
    }
}

static void
ssh_terminal_send_data(TerminalTab *tab, const guint8 *data, gsize len)
{
    SSHTerminal *self = SSH_TERMINAL(tab);
    
    if (self->client && ssh_client_is_connected(self->client)) {
        ssh_client_write(self->client, data, len);
    }
}

static gboolean
ssh_terminal_is_connected(TerminalTab *tab)
{
    SSHTerminal *self = SSH_TERMINAL(tab);
    return self->client && ssh_client_is_connected(self->client);
}

GtkWidget *
ssh_terminal_new(const SSHConfig *config)
{
    SSHTerminal *self = g_object_new(SSH_TERMINAL_TYPE, NULL);
    self->config = ssh_config_copy(config);
    return GTK_WIDGET(self);
}

ssh_session
ssh_terminal_get_session(SSHTerminal *terminal)
{
    g_return_val_if_fail(SSH_IS_TERMINAL(terminal), NULL);
    if (terminal->client) {
        return ssh_client_get_session(terminal->client);
    }
    return NULL;
}

const SSHConfig *
ssh_terminal_get_config(SSHTerminal *terminal)
{
    g_return_val_if_fail(SSH_IS_TERMINAL(terminal), NULL);
    return terminal->config;
}
