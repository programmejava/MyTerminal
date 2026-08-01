/*
 * MyTerminal - 串口终端程序
 * tunnel_dialog.c - SSH隧道配置对话框实现
 */

#include "tunnel_dialog.h"
#include "dialog_utils.h"
#include <adwaita.h>
#include "../../i18n.h"

/* ============== 添加隧道对话框 ============== */

typedef struct {
    GtkWidget *dialog;
    GtkWidget *type_combo;
    GtkWidget *local_port_entry;
    GtkWidget *remote_host_entry;
    GtkWidget *remote_port_entry;
    GtkWidget *name_entry;
    
    SshTunnelConfig *result;
} AddTunnelDialogData;

static void
on_type_changed(GtkDropDown *dropdown, GParamSpec *pspec G_GNUC_UNUSED, gpointer user_data)
{
    AddTunnelDialogData *data = (AddTunnelDialogData *)user_data;
    guint selected = gtk_drop_down_get_selected(dropdown);
    
    /* 动态转发不需要远程主机/端口 */
    gboolean show_remote = (selected != 2);
    gtk_widget_set_sensitive(data->remote_host_entry, show_remote);
    gtk_widget_set_sensitive(data->remote_port_entry, show_remote);
}

static void
on_add_dialog_response(GtkWindow *dialog, int response, gpointer user_data)
{
    AddTunnelDialogData *data = (AddTunnelDialogData *)user_data;
    
    if (response == GTK_RESPONSE_ACCEPT) {
        /* 创建配置 */
        data->result = ssh_tunnel_config_new();
        
        guint type_idx = gtk_drop_down_get_selected(GTK_DROP_DOWN(data->type_combo));
        switch (type_idx) {
            case 0: data->result->type = SSH_TUNNEL_LOCAL; break;
            case 1: data->result->type = SSH_TUNNEL_REMOTE; break;
            case 2: data->result->type = SSH_TUNNEL_DYNAMIC; break;
        }
        
        const char *local_port_str = gtk_editable_get_text(GTK_EDITABLE(data->local_port_entry));
        data->result->local_port = atoi(local_port_str);
        
        data->result->remote_host = g_strdup(gtk_editable_get_text(GTK_EDITABLE(data->remote_host_entry)));
        
        const char *remote_port_str = gtk_editable_get_text(GTK_EDITABLE(data->remote_port_entry));
        data->result->remote_port = atoi(remote_port_str);
        if (data->result->local_port <= 0 || data->result->local_port > 65535) {
            data->result->local_port = 8080;
        }
        if (data->result->remote_port < 0 || data->result->remote_port > 65535) {
            data->result->remote_port = 0;
        }
        
        data->result->name = g_strdup(gtk_editable_get_text(GTK_EDITABLE(data->name_entry)));
    }
    
    gtk_window_destroy(GTK_WINDOW(dialog));
}

static void
on_add_dialog_accept_clicked(GtkButton *btn G_GNUC_UNUSED, gpointer user_data)
{
    AddTunnelDialogData *data = (AddTunnelDialogData *)user_data;
    on_add_dialog_response(GTK_WINDOW(data->dialog), GTK_RESPONSE_ACCEPT, data);
}

SshTunnelConfig *
show_add_tunnel_dialog(GtkWindow *parent)
{
    AddTunnelDialogData *data = g_new0(AddTunnelDialogData, 1);
    data->result = NULL;
    
    /* 创建对话框 */
    GtkWidget *dialog = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(dialog), _("Add Port Forwarding"));
    gtk_window_set_transient_for(GTK_WINDOW(dialog), parent);
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    data->dialog = dialog;
    dialog_utils_set_adaptive_default_size(GTK_WINDOW(dialog), parent, 400, 420);
    
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_window_set_child(GTK_WINDOW(dialog), outer);

    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_box_append(GTK_BOX(outer), scroll);

    GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_margin_start(content, 12);
    gtk_widget_set_margin_end(content, 12);
    gtk_widget_set_margin_top(content, 12);
    gtk_widget_set_margin_bottom(content, 12);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), content);
    
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_box_append(GTK_BOX(content), grid);
    
    int row = 0;
    
    /* 类型选择 */
    GtkWidget *type_label = gtk_label_new(_("Forwarding Type:"));
    gtk_widget_set_halign(type_label, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), type_label, 0, row, 1, 1);
    
    const char *types[] = {"Local Forward (-L)", "Remote Forward (-R)", "Dynamic Proxy (-D)", NULL};
    data->type_combo = gtk_drop_down_new_from_strings(types);
    gtk_widget_set_hexpand(data->type_combo, TRUE);
    g_signal_connect(data->type_combo, "notify::selected", G_CALLBACK(on_type_changed), data);
    gtk_grid_attach(GTK_GRID(grid), data->type_combo, 1, row++, 1, 1);
    
    /* 名称 */
    GtkWidget *name_label = gtk_label_new(_("Name (optional):"));
    gtk_widget_set_halign(name_label, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), name_label, 0, row, 1, 1);
    
    data->name_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(data->name_entry), _("Example: MySQL Tunnel"));
    gtk_widget_set_hexpand(data->name_entry, TRUE);
    gtk_grid_attach(GTK_GRID(grid), data->name_entry, 1, row++, 1, 1);
    
    /* 本地端口 */
    GtkWidget *local_label = gtk_label_new(_("Local Port:"));
    gtk_widget_set_halign(local_label, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), local_label, 0, row, 1, 1);
    
    data->local_port_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(data->local_port_entry), _("Example: 8080"));
    gtk_widget_set_hexpand(data->local_port_entry, TRUE);
    gtk_grid_attach(GTK_GRID(grid), data->local_port_entry, 1, row++, 1, 1);
    
    /* 远程主机 */
    GtkWidget *remote_host_label = gtk_label_new(_("Remote Host:"));
    gtk_widget_set_halign(remote_host_label, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), remote_host_label, 0, row, 1, 1);
    
    data->remote_host_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(data->remote_host_entry), _("Example: localhost or db.example.com"));
    gtk_widget_set_hexpand(data->remote_host_entry, TRUE);
    gtk_grid_attach(GTK_GRID(grid), data->remote_host_entry, 1, row++, 1, 1);
    
    /* 远程端口 */
    GtkWidget *remote_port_label = gtk_label_new(_("Remote Port:"));
    gtk_widget_set_halign(remote_port_label, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), remote_port_label, 0, row, 1, 1);
    
    data->remote_port_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(data->remote_port_entry), _("Example: 3306"));
    gtk_widget_set_hexpand(data->remote_port_entry, TRUE);
    gtk_grid_attach(GTK_GRID(grid), data->remote_port_entry, 1, row++, 1, 1);
    
    /* 使用说明 */
    GtkWidget *info = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(info), 
                _("<small>Local forward: traffic to a local port is forwarded to a remote host and port\n"
                    "Remote forward: traffic to a remote port is forwarded to a local port\n"
                    "Dynamic proxy: create a SOCKS5 proxy server</small>"));
    gtk_widget_set_opacity(info, 0.7);
    gtk_grid_attach(GTK_GRID(grid), info, 0, row, 2, 1);
    
    /* 按钮行 */
    GtkWidget *btn_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(btn_box, GTK_ALIGN_END);
    gtk_widget_set_margin_end(btn_box, 12);
    gtk_widget_set_margin_bottom(btn_box, 12);
    gtk_box_append(GTK_BOX(outer), btn_box);
    
    GtkWidget *cancel_btn = gtk_button_new_with_label(_("Cancel"));
    g_signal_connect_swapped(cancel_btn, "clicked", G_CALLBACK(gtk_window_destroy), dialog);
    gtk_box_append(GTK_BOX(btn_box), cancel_btn);
    
    GtkWidget *accept_btn = gtk_button_new_with_label(_("Add"));
    gtk_widget_add_css_class(accept_btn, "suggested-action");
    gtk_box_append(GTK_BOX(btn_box), accept_btn);
    g_signal_connect(accept_btn, "clicked", G_CALLBACK(on_add_dialog_accept_clicked), data);
    
    /* 运行对话框 (阻塞) */
    gtk_window_present(GTK_WINDOW(dialog));
    
    /* 等待对话框关闭 - 在GTK4中需要使用main loop */
    GMainLoop *loop = g_main_loop_new(NULL, FALSE);
    g_signal_connect_swapped(dialog, "destroy", G_CALLBACK(g_main_loop_quit), loop);
    g_main_loop_run(loop);
    g_main_loop_unref(loop);
    
    SshTunnelConfig *result = data->result;
    g_free(data);
    
    return result;
}

/* ============== 隧道管理对话框 ============== */

typedef struct {
    GtkWidget *dialog;
    GtkWidget *list_box;
    ssh_session session;
    SshTunnelManager *manager;
} TunnelDialogData;

static void
rebuild_tunnel_list(TunnelDialogData *data)
{
    /* 清空现有行 */
    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(data->list_box)) != NULL) {
        gtk_list_box_remove(GTK_LIST_BOX(data->list_box), child);
    }
    
    if (!data->manager) return;
    
    GPtrArray *tunnels = ssh_tunnel_manager_get_tunnels(data->manager);
    
    if (tunnels->len == 0) {
        GtkWidget *empty = gtk_label_new(_("No port forwarding rules yet"));
        gtk_widget_set_opacity(empty, 0.6);
        gtk_list_box_append(GTK_LIST_BOX(data->list_box), empty);
        return;
    }
    
    for (guint i = 0; i < tunnels->len; i++) {
        SshTunnel *tunnel = g_ptr_array_index(tunnels, i);
        const SshTunnelConfig *config = ssh_tunnel_get_config(tunnel);
        
        GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        gtk_widget_set_margin_start(box, 8);
        gtk_widget_set_margin_end(box, 8);
        gtk_widget_set_margin_top(box, 4);
        gtk_widget_set_margin_bottom(box, 4);
        
        /* 类型图标 */
        const char *icon = (config->type == SSH_TUNNEL_LOCAL) ? "→" :
                          (config->type == SSH_TUNNEL_REMOTE) ? "←" : "⇌";
        GtkWidget *icon_label = gtk_label_new(icon);
        gtk_box_append(GTK_BOX(box), icon_label);
        
        /* 描述 */
        char *desc;
        if (config->type == SSH_TUNNEL_DYNAMIC) {
            desc = g_strdup_printf(_("localhost:%d (SOCKS5)"), config->local_port);
        } else {
            desc = g_strdup_printf("localhost:%d → %s:%d",
                                   config->local_port,
                                   config->remote_host,
                                   config->remote_port);
        }
        GtkWidget *desc_label = gtk_label_new(desc);
        gtk_widget_set_hexpand(desc_label, TRUE);
        gtk_label_set_xalign(GTK_LABEL(desc_label), 0);
        gtk_box_append(GTK_BOX(box), desc_label);
        g_free(desc);
        
        /* 状态 */
        SshTunnelState state = ssh_tunnel_get_state(tunnel);
        const char *status = (state == SSH_TUNNEL_STATE_RUNNING) ? "🟢" :
                            (state == SSH_TUNNEL_STATE_ERROR) ? "🔴" : "⚪";
        GtkWidget *status_label = gtk_label_new(status);
        gtk_box_append(GTK_BOX(box), status_label);
        
        gtk_list_box_append(GTK_LIST_BOX(data->list_box), box);
    }
}

static void
on_add_clicked(GtkButton *btn G_GNUC_UNUSED, gpointer user_data)
{
    TunnelDialogData *data = (TunnelDialogData *)user_data;
    
    SshTunnelConfig *config = show_add_tunnel_dialog(GTK_WINDOW(data->dialog));
    if (config) {
        GError *error = NULL;
        if (!ssh_tunnel_manager_add(data->manager, config, &error)) {
            g_warning("Failed to add tunnel: %s", error->message);
            g_error_free(error);
        }
        ssh_tunnel_config_free(config);
        rebuild_tunnel_list(data);
    }
}

void
show_tunnel_dialog(GtkWindow *parent, ssh_session session)
{
    if (!session) {
        g_warning("No SSH session for tunnel dialog");
        return;
    }
    
    TunnelDialogData *data = g_new0(TunnelDialogData, 1);
    data->session = session;
    data->manager = ssh_tunnel_manager_new(session);
    
    /* 创建对话框 */
    GtkWidget *dialog = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(dialog), _("SSH Port Forwarding"));
    gtk_window_set_transient_for(GTK_WINDOW(dialog), parent);
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    data->dialog = dialog;
    gtk_window_set_default_size(GTK_WINDOW(dialog), 500, 400);
    
    GtkWidget *outer_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_window_set_child(GTK_WINDOW(dialog), outer_box);

    GtkWidget *content = outer_box;
    
    /* 工具栏 */
    GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_margin_start(toolbar, 8);
    gtk_widget_set_margin_end(toolbar, 8);
    gtk_widget_set_margin_top(toolbar, 8);
    
    GtkWidget *add_btn = gtk_button_new_from_icon_name("list-add-symbolic");
    gtk_widget_set_tooltip_text(add_btn, _("Add port forwarding rule"));
    g_signal_connect(add_btn, "clicked", G_CALLBACK(on_add_clicked), data);
    gtk_box_append(GTK_BOX(toolbar), add_btn);
    
    gtk_box_append(GTK_BOX(content), toolbar);
    
    /* 隧道列表 */
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_widget_set_margin_start(scroll, 8);
    gtk_widget_set_margin_end(scroll, 8);
    gtk_widget_set_margin_top(scroll, 8);
    gtk_widget_set_margin_bottom(scroll, 8);
    
    data->list_box = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(data->list_box), GTK_SELECTION_SINGLE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), data->list_box);
    
    gtk_box_append(GTK_BOX(content), scroll);
    
    rebuild_tunnel_list(data);
    
    /* 关闭按钮 */
    GtkWidget *close_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_halign(close_box, GTK_ALIGN_END);
    gtk_widget_set_margin_end(close_box, 8);
    gtk_widget_set_margin_bottom(close_box, 8);
    GtkWidget *close_btn = gtk_button_new_with_label(_("Close"));
    g_signal_connect_swapped(close_btn, "clicked", G_CALLBACK(gtk_window_destroy), dialog);
    gtk_box_append(GTK_BOX(close_box), close_btn);
    gtk_box_append(GTK_BOX(content), close_box);
    
    g_signal_connect_swapped(dialog, "destroy", G_CALLBACK(g_free), data);
    
    gtk_window_present(GTK_WINDOW(dialog));
}
