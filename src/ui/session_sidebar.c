/*
 * MyTerminal - 串口终端程序
 * session_sidebar.c - 会话管理器侧边栏实现
 */

#include "session_sidebar.h"
#include "../config/app_config.h"
#include "../app/application.h"
#include "../app/window.h"
#include "dialogs/serial_dialog.h"
#include "dialogs/ssh_dialog.h"
#include "dialogs/netserial_dialog.h"
#include <json-glib/json-glib.h>

struct _SessionSidebar {
    GtkBox parent_instance;
    
    GtkWindow *parent_window;
    GtkWidget *list_box;
    GtkWidget *add_btn;
    GtkWidget *header_label;
};

G_DEFINE_TYPE(SessionSidebar, session_sidebar, GTK_TYPE_BOX)

/* 前向声明 */
static void rebuild_session_list(SessionSidebar *self);
static void on_row_activated(GtkListBox *list_box, GtkListBoxRow *row, gpointer user_data);
static void on_add_clicked(GtkButton *button, gpointer user_data);

static void
session_sidebar_finalize(GObject *object)
{
    G_OBJECT_CLASS(session_sidebar_parent_class)->finalize(object);
}

static void
session_sidebar_class_init(SessionSidebarClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->finalize = session_sidebar_finalize;
}

static void
session_sidebar_init(SessionSidebar *self)
{
    gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_VERTICAL);
    gtk_widget_set_size_request(GTK_WIDGET(self), 180, -1);
    gtk_widget_set_margin_start(GTK_WIDGET(self), 4);
    gtk_widget_set_margin_end(GTK_WIDGET(self), 4);
    gtk_widget_set_margin_top(GTK_WIDGET(self), 4);
    gtk_widget_set_margin_bottom(GTK_WIDGET(self), 4);
    
    /* 标题 */
    self->header_label = gtk_label_new("保存的会话");
    gtk_widget_add_css_class(self->header_label, "heading");
    gtk_widget_set_margin_bottom(self->header_label, 8);
    gtk_box_append(GTK_BOX(self), self->header_label);
    
    /* 会话列表 */
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroll, TRUE);
    
    self->list_box = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(self->list_box), GTK_SELECTION_SINGLE);
    gtk_widget_set_vexpand(self->list_box, TRUE);
    gtk_widget_set_hexpand(self->list_box, TRUE);
    
    /* 改为双击打开 (Disable single-click activate) */
    gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(self->list_box), FALSE);
    
    gtk_list_box_set_show_separators(GTK_LIST_BOX(self->list_box), TRUE);
    g_signal_connect(self->list_box, "row-activated", G_CALLBACK(on_row_activated), self);
    
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), self->list_box);
    gtk_box_append(GTK_BOX(self), scroll);
    
    /* 添加按钮 */
    self->add_btn = gtk_button_new_with_label("+ 添加会话");
    gtk_widget_set_margin_top(self->add_btn, 8);
    g_signal_connect(self->add_btn, "clicked", G_CALLBACK(on_add_clicked), self);
    gtk_box_append(GTK_BOX(self), self->add_btn);
}

/* 获取类型图标 */
static const char *
get_type_icon(const char *type)
{
    if (g_strcmp0(type, "serial") == 0) return "🔌";
    if (g_strcmp0(type, "ssh") == 0) return "🖥️";
    if (g_strcmp0(type, "network") == 0) return "🌐";
    return "📡";
}

typedef struct {
    SessionSidebar *sidebar;
    int index;
} DeleteSessionData;


static gboolean
idle_delete_session(gpointer user_data)
{
    DeleteSessionData *data = (DeleteSessionData *)user_data;
    SessionSidebar *self = data->sidebar;
    int index = data->index;
    
    AppConfig *config = my_terminal_app_get_config(MY_TERMINAL_APP(g_application_get_default()));
    GPtrArray *sessions = app_config_get_saved_sessions(config);

    
    app_config_remove_saved_session(config, index);
    
    /* Re-fetch if needed, or just save */
    
    app_config_save(config);
    
    rebuild_session_list(self);
    
    g_object_unref(self); /* Release reference held by data */
    g_free(data);
    
    return G_SOURCE_REMOVE;
}



/* Callback to clean up popover when closed */
static void
on_popover_closed(GtkPopover *popover, gpointer user_data G_GNUC_UNUSED)
{
    gtk_widget_unparent(GTK_WIDGET(popover));
}



/* Direct button click callback for delete */
static void
on_delete_button_clicked(GtkButton *btn, gpointer user_data G_GNUC_UNUSED)
{
    GtkWidget *popover = g_object_get_data(G_OBJECT(btn), "popover");
    GtkWidget *row = g_object_get_data(G_OBJECT(btn), "row");
    
    /* Hide popover first */
    if (popover && GTK_IS_POPOVER(popover)) {
        gtk_popover_popdown(GTK_POPOVER(popover));
    }
    
    if (!row || !GTK_IS_WIDGET(row)) return;
    
    SessionSidebar *sidebar = SESSION_SIDEBAR(gtk_widget_get_ancestor(row, SESSION_SIDEBAR_TYPE));
    if (!sidebar) return;
    
    int index = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "index"));
    g_message("Delete button clicked: index %d", index);
    
    DeleteSessionData *data = g_new0(DeleteSessionData, 1);
    data->sidebar = g_object_ref(sidebar);
    data->index = index;
    
    g_idle_add(idle_delete_session, data);
}

/* 右键菜单 */
static void
on_row_right_click(GtkGestureClick *gesture,
                   int n_press G_GNUC_UNUSED,
                   double x G_GNUC_UNUSED,
                   double y G_GNUC_UNUSED,
                   gpointer user_data)
{
    /* Claim the sequence to prevent ListBox from handling the event */
    gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);

    GtkWidget *row = GTK_WIDGET(user_data);
    
    /* Use simple button-based popover (avoid GMenu/GAction which doesn't work with GtkListBoxRow) */
    GtkWidget *popover = gtk_popover_new();
    gtk_widget_set_parent(popover, row);
    
    GtkWidget *btn = gtk_button_new_with_label("删除会话");
    gtk_widget_add_css_class(btn, "flat");
    gtk_widget_set_size_request(btn, 100, -1);
    
    /* Direct signal connection - pass both popover and row */
    g_object_set_data(G_OBJECT(btn), "popover", popover);
    g_object_set_data(G_OBJECT(btn), "row", row);
    g_signal_connect(btn, "clicked", G_CALLBACK(on_delete_button_clicked), NULL);
    
    gtk_popover_set_child(GTK_POPOVER(popover), btn);
    
    /* Auto-cleanup on close */
    g_signal_connect(popover, "closed", G_CALLBACK(on_popover_closed), NULL);
    
    gtk_popover_popup(GTK_POPOVER(popover));
}

/* 重建会话列表 */
static void
rebuild_session_list(SessionSidebar *self)
{
    /* 清空现有行 */
    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(self->list_box)) != NULL) {
        gtk_list_box_remove(GTK_LIST_BOX(self->list_box), child);
    }
    
    AppConfig *config = my_terminal_app_get_config(MY_TERMINAL_APP(g_application_get_default()));
    GPtrArray *sessions = app_config_get_saved_sessions(config);
    
    if (!sessions || sessions->len == 0) {
        GtkWidget *empty_label = gtk_label_new("暂无保存的会话");
        gtk_widget_set_opacity(empty_label, 0.6);
        /* Use non-activatable row to prevent crashes when clicking */
        GtkWidget *empty_row = gtk_list_box_row_new();
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(empty_row), FALSE);
        gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(empty_row), FALSE);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(empty_row), empty_label);
        gtk_list_box_append(GTK_LIST_BOX(self->list_box), empty_row);
        return;
    }
    
    for (guint i = 0; i < sessions->len; i++) {
        SavedSession *session = g_ptr_array_index(sessions, i);
        
        GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        gtk_widget_set_margin_start(box, 4);
        gtk_widget_set_margin_end(box, 4);
        gtk_widget_set_margin_top(box, 4);
        gtk_widget_set_margin_bottom(box, 4);
        
        /* 图标 */
        GtkWidget *icon = gtk_label_new(get_type_icon(session->type));
        gtk_box_append(GTK_BOX(box), icon);
        
        /* 名称 */
        GtkWidget *name_label = gtk_label_new(session->name);
        gtk_label_set_ellipsize(GTK_LABEL(name_label), PANGO_ELLIPSIZE_END);
        gtk_widget_set_hexpand(name_label, TRUE);
        gtk_label_set_xalign(GTK_LABEL(name_label), 0);
        gtk_box_append(GTK_BOX(box), name_label);
        
        GtkWidget *row = gtk_list_box_row_new();
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
        
        g_object_set_data(G_OBJECT(row), "index", GINT_TO_POINTER(i));
        g_object_set_data_full(G_OBJECT(row), "type", g_strdup(session->type), g_free);
        g_object_set_data_full(G_OBJECT(row), "params_json", g_strdup(session->params_json), g_free);
        
        /* 右键菜单 - Use CAPTURE phase to intercept before ListBox handles event */
        GtkGesture *right_click = gtk_gesture_click_new();
        gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(right_click), GDK_BUTTON_SECONDARY);
        gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(right_click), GTK_PHASE_CAPTURE);
        g_signal_connect(right_click, "pressed", G_CALLBACK(on_row_right_click), row);
        gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(right_click));
        
        gtk_list_box_append(GTK_LIST_BOX(self->list_box), row);
    }
}

/* 双击连接 */
static void
on_row_activated(GtkListBox *list_box G_GNUC_UNUSED, GtkListBoxRow *row, gpointer user_data)
{
    SessionSidebar *self = SESSION_SIDEBAR(user_data);
    
    const char *type = g_object_get_data(G_OBJECT(row), "type");
    const char *params_json = g_object_get_data(G_OBJECT(row), "params_json");
    
    if (!type || !params_json) return;
    
    /* 解析JSON参数 */
    JsonParser *parser = json_parser_new();
    if (!json_parser_load_from_data(parser, params_json, -1, NULL)) {
        g_object_unref(parser);
        return;
    }
    
    JsonObject *params = json_node_get_object(json_parser_get_root(parser));
    
    /* 生成连接ID用于查找已存在的Tab */
    char *conn_id = NULL;
    
    if (g_strcmp0(type, "serial") == 0) {
        conn_id = g_strdup(json_object_get_string_member(params, "port"));
    } else if (g_strcmp0(type, "ssh") == 0) {
        const char *host = json_object_get_string_member(params, "host");
        const char *user = json_object_get_string_member(params, "username");
        int port = json_object_has_member(params, "port") ? json_object_get_int_member(params, "port") : 22;
        conn_id = g_strdup_printf("%s@%s:%d", user, host, port);
    } else if (g_strcmp0(type, "network") == 0) {
        const char *host = json_object_get_string_member(params, "host");
        int port = json_object_get_int_member(params, "port");
        conn_id = g_strdup_printf("%s:%d", host, port);
    }
    
    /* 检查是否已有打开的连接 */
    if (conn_id) {
        TabManager *tm = my_terminal_window_get_tab_manager(MY_TERMINAL_WINDOW(self->parent_window));
        GtkWidget *existing_tab = tab_manager_find_tab_by_connection_id(tm, conn_id);
        
        if (existing_tab) {
            /* 已存在，切换到该Tab */
            tab_manager_switch_to_tab(tm, existing_tab);
            
            /* 如果已断开，尝试重连 */
            if (TERMINAL_IS_TAB(existing_tab) && !terminal_tab_is_connected(TERMINAL_TAB(existing_tab))) {
                terminal_tab_connect(TERMINAL_TAB(existing_tab));
            }
            
            g_free(conn_id);
            g_object_unref(parser);
            return;
        }
        g_free(conn_id);
    }
    
    /* 不存在，创建新连接 */
    if (g_strcmp0(type, "serial") == 0) {
        SerialConfig *config = g_new0(SerialConfig, 1);
        config->port_name = g_strdup(json_object_get_string_member(params, "port"));
        config->baud_rate = json_object_get_int_member(params, "baud_rate");
        config->data_bits = json_object_has_member(params, "data_bits") ? 
                           json_object_get_int_member(params, "data_bits") : 8;
        config->parity = json_object_has_member(params, "parity") ?
                        json_object_get_int_member(params, "parity") : 0;
        config->stop_bits = json_object_has_member(params, "stop_bits") ?
                           json_object_get_int_member(params, "stop_bits") : 1;
        
        my_terminal_window_add_serial_tab(MY_TERMINAL_WINDOW(self->parent_window), config);
        
    } else if (g_strcmp0(type, "ssh") == 0) {
        SSHConfig *config = g_new0(SSHConfig, 1);
        config->hostname = g_strdup(json_object_get_string_member(params, "host"));
        config->port = json_object_has_member(params, "port") ?
                      json_object_get_int_member(params, "port") : 22;
        config->username = g_strdup(json_object_get_string_member(params, "username"));
        
        config->auth_type = json_object_has_member(params, "auth_type") ? 
                           json_object_get_int_member(params, "auth_type") : 0;
                           
        if (config->auth_type == 0) {
            config->password = json_object_has_member(params, "password") ?
                              g_strdup(json_object_get_string_member(params, "password")) : NULL;
        } else {
            config->private_key_path = json_object_has_member(params, "private_key_path") ?
                                      g_strdup(json_object_get_string_member(params, "private_key_path")) : NULL;
            config->passphrase = json_object_has_member(params, "passphrase") ?
                                g_strdup(json_object_get_string_member(params, "passphrase")) : NULL;
        }
        
        if (json_object_has_member(params, "term_type")) {
            g_free(config->term_type); /* Free default */
            config->term_type = g_strdup(json_object_get_string_member(params, "term_type"));
        }
        
        if (json_object_has_member(params, "timeout_ms")) {
            config->timeout_ms = json_object_get_int_member(params, "timeout_ms");
        }
        
        my_terminal_window_add_ssh_tab(MY_TERMINAL_WINDOW(self->parent_window), config);
        
    } else if (g_strcmp0(type, "network") == 0) {
        NetSerialConfig *config = g_new0(NetSerialConfig, 1);
        config->address = g_strdup(json_object_get_string_member(params, "host"));
        config->port = json_object_get_int_member(params, "port");
        config->is_udp = json_object_has_member(params, "is_udp") ?
                        json_object_get_boolean_member(params, "is_udp") : FALSE;
        
        my_terminal_window_add_net_serial_tab_with_config(MY_TERMINAL_WINDOW(self->parent_window), config);
    }
    
    g_object_unref(parser);
}

/* 添加会话对话框 - 串口选项 */
static void
on_add_serial_session(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    SessionSidebar *self = SESSION_SIDEBAR(user_data);
    
    /* 直接打开串口对话框，让用户配置 */
    show_serial_dialog(GTK_WINDOW(self->parent_window));
    
    /* 关闭添加对话框 */
    GtkWidget *dialog = gtk_widget_get_ancestor(GTK_WIDGET(button), GTK_TYPE_WINDOW);
    if (dialog && GTK_IS_WINDOW(dialog)) {
        gtk_window_destroy(GTK_WINDOW(dialog));
    }
}

static void
on_add_ssh_session(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    SessionSidebar *self = SESSION_SIDEBAR(user_data);
    show_ssh_dialog(GTK_WINDOW(self->parent_window));
    
    GtkWidget *dialog = gtk_widget_get_ancestor(GTK_WIDGET(button), GTK_TYPE_WINDOW);
    if (dialog && GTK_IS_WINDOW(dialog)) {
        gtk_window_destroy(GTK_WINDOW(dialog));
    }
}

static void
on_add_network_session(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    SessionSidebar *self = SESSION_SIDEBAR(user_data);
    show_netserial_dialog(GTK_WINDOW(self->parent_window));
    
    GtkWidget *dialog = gtk_widget_get_ancestor(GTK_WIDGET(button), GTK_TYPE_WINDOW);
    if (dialog && GTK_IS_WINDOW(dialog)) {
        gtk_window_destroy(GTK_WINDOW(dialog));
    }
}

/* 添加会话 */
static void
on_add_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    SessionSidebar *self = SESSION_SIDEBAR(user_data);
    
    /* 创建选择对话框 */
    GtkWidget *dialog = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(dialog), "添加会话");
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_transient_for(GTK_WINDOW(dialog), self->parent_window);
    gtk_window_set_default_size(GTK_WINDOW(dialog), 250, -1);
    
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(box, 16);
    gtk_widget_set_margin_end(box, 16);
    gtk_widget_set_margin_top(box, 16);
    gtk_widget_set_margin_bottom(box, 16);
    
    GtkWidget *label = gtk_label_new("选择连接类型:");
    gtk_box_append(GTK_BOX(box), label);
    
    GtkWidget *serial_btn = gtk_button_new_with_label("🔌 串口");
    g_signal_connect(serial_btn, "clicked", G_CALLBACK(on_add_serial_session), self);
    gtk_box_append(GTK_BOX(box), serial_btn);
    
    GtkWidget *ssh_btn = gtk_button_new_with_label("🖥️ SSH");
    g_signal_connect(ssh_btn, "clicked", G_CALLBACK(on_add_ssh_session), self);
    gtk_box_append(GTK_BOX(box), ssh_btn);
    
    GtkWidget *net_btn = gtk_button_new_with_label("🌐 网络");
    g_signal_connect(net_btn, "clicked", G_CALLBACK(on_add_network_session), self);
    gtk_box_append(GTK_BOX(box), net_btn);
    
    gtk_window_set_child(GTK_WINDOW(dialog), box);
    gtk_window_present(GTK_WINDOW(dialog));
}

/* Idle callback to rebuild session list after main loop starts */
static gboolean
deferred_rebuild_session_list(gpointer user_data)
{
    SessionSidebar *sidebar = SESSION_SIDEBAR(user_data);
    rebuild_session_list(sidebar);
    return G_SOURCE_REMOVE;
}

/* 公共 API */
GtkWidget *
session_sidebar_new(GtkWindow *parent_window)
{
    SessionSidebar *sidebar = g_object_new(SESSION_SIDEBAR_TYPE, NULL);
    sidebar->parent_window = parent_window;
    /* Defer rebuild to avoid accessing config during early init */
    g_idle_add(deferred_rebuild_session_list, sidebar);
    return GTK_WIDGET(sidebar);
}

void
session_sidebar_reload(SessionSidebar *sidebar)
{
    if (sidebar) {
        rebuild_session_list(sidebar);
    }
}
