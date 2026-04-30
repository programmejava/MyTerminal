/*
 * MyTerminal - 串口终端程序
 * quick_command_bar.c - 快速命令栏实现
 */

#include "quick_command_bar.h"
#include "../config/app_config.h"
#include "../app/application.h"

struct _QuickCommandBar {
    GtkBox parent_instance;
    
    TerminalTab *target;
    GtkWidget *button_box;
    GtkWidget *add_btn;
};

G_DEFINE_TYPE(QuickCommandBar, quick_command_bar, GTK_TYPE_BOX)

/* 前向声明 */
static void on_command_clicked(GtkButton *button, gpointer user_data);
static void on_add_clicked(GtkButton *button, gpointer user_data);
static void rebuild_buttons(QuickCommandBar *self);

static void
quick_command_bar_finalize(GObject *object)
{
    G_OBJECT_CLASS(quick_command_bar_parent_class)->finalize(object);
}

static void
quick_command_bar_class_init(QuickCommandBarClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->finalize = quick_command_bar_finalize;
}

static void
quick_command_bar_init(QuickCommandBar *self)
{
    gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_set_margin_start(GTK_WIDGET(self), 4);
    gtk_widget_set_margin_end(GTK_WIDGET(self), 4);
    gtk_widget_set_margin_top(GTK_WIDGET(self), 2);
    gtk_widget_set_margin_bottom(GTK_WIDGET(self), 2);
    gtk_box_set_spacing(GTK_BOX(self), 4);
    
    /* 命令按钮容器 */
    self->button_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_box_append(GTK_BOX(self), self->button_box);
    
    /* 添加按钮 */
    self->add_btn = gtk_button_new_from_icon_name("list-add-symbolic");
    gtk_widget_set_tooltip_text(self->add_btn, "添加快捷命令");
    g_signal_connect(self->add_btn, "clicked", G_CALLBACK(on_add_clicked), self);
    gtk_box_append(GTK_BOX(self), self->add_btn);
}

/* 解析转义字符 */
static char *
unescape_command(const char *cmd)
{
    if (!cmd) return g_strdup("");
    
    GString *result = g_string_new("");
    for (const char *p = cmd; *p; p++) {
        if (*p == '\\' && *(p + 1)) {
            p++;
            switch (*p) {
                case 'n': g_string_append_c(result, '\n'); break;
                case 'r': g_string_append_c(result, '\r'); break;
                case 't': g_string_append_c(result, '\t'); break;
                case '\\': g_string_append_c(result, '\\'); break;
                default: 
                    g_string_append_c(result, '\\');
                    g_string_append_c(result, *p);
                    break;
            }
        } else {
            g_string_append_c(result, *p);
        }
    }
    return g_string_free(result, FALSE);
}

/* 点击命令按钮 */
static void
on_command_clicked(GtkButton *button, gpointer user_data)
{
    QuickCommandBar *self = QUICK_COMMAND_BAR(user_data);
    if (!self->target) return;
    
    const char *cmd = g_object_get_data(G_OBJECT(button), "command");
    if (!cmd) return;
    
    char *unescaped = unescape_command(cmd);
    terminal_tab_send_data(self->target, (const guint8 *)unescaped, strlen(unescaped));
    g_free(unescaped);
}

/* 右键菜单 - 删除命令 */
static void
on_delete_command(GSimpleAction *action G_GNUC_UNUSED, GVariant *parameter G_GNUC_UNUSED, gpointer user_data)
{
    GtkWidget *button = GTK_WIDGET(user_data);
    QuickCommandBar *bar = QUICK_COMMAND_BAR(gtk_widget_get_ancestor(button, QUICK_COMMAND_BAR_TYPE));
    
    int index = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "index"));
    
    AppConfig *config = my_terminal_app_get_config(MY_TERMINAL_APP(g_application_get_default()));
    app_config_remove_quick_command(config, index);
    app_config_save(config);
    
    rebuild_buttons(bar);
}

/* Idle callback to clean up popover after event processing completes */
static gboolean
cleanup_popover_idle(gpointer user_data)
{
    GtkWidget *popover = GTK_WIDGET(user_data);
    if (GTK_IS_WIDGET(popover) && gtk_widget_get_parent(popover) != NULL) {
        gtk_widget_unparent(popover);
    }
    return G_SOURCE_REMOVE;
}

/* Callback to clean up popover when closed */
static void
on_popover_closed(GtkPopover *popover, gpointer user_data G_GNUC_UNUSED)
{
    /* Defer cleanup to idle to let GTK finish processing events */
    g_idle_add(cleanup_popover_idle, popover);
}

/* 右键菜单事件 */
static void
on_button_right_click(GtkGestureClick *gesture G_GNUC_UNUSED,
                      int n_press G_GNUC_UNUSED,
                      double x G_GNUC_UNUSED,
                      double y G_GNUC_UNUSED,
                      gpointer user_data)
{
    GtkWidget *button = GTK_WIDGET(user_data);
    
    /* 创建简单菜单 */
    GMenu *menu = g_menu_new();
    g_menu_append(menu, "删除", "popup.delete");
    
    GtkWidget *popover = gtk_popover_menu_new_from_model(G_MENU_MODEL(menu));
    gtk_widget_set_parent(popover, button);
    
    /* 添加动作到 popover */
    GSimpleActionGroup *action_group = g_simple_action_group_new();
    GSimpleAction *delete_action = g_simple_action_new("delete", NULL);
    g_signal_connect(delete_action, "activate", G_CALLBACK(on_delete_command), button);
    g_action_map_add_action(G_ACTION_MAP(action_group), G_ACTION(delete_action));
    gtk_widget_insert_action_group(popover, "popup", G_ACTION_GROUP(action_group));
    
    /* Clean up when closed */
    g_signal_connect(popover, "closed", G_CALLBACK(on_popover_closed), NULL);
    
    gtk_popover_popup(GTK_POPOVER(popover));
    
    g_object_unref(delete_action);
    g_object_unref(action_group);
    g_object_unref(menu);
}

/* 重建按钮 */
static void
rebuild_buttons(QuickCommandBar *self)
{
    /* 清空现有按钮 */
    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(self->button_box)) != NULL) {
        gtk_box_remove(GTK_BOX(self->button_box), child);
    }
    
    /* 从配置加载 */
    AppConfig *config = my_terminal_app_get_config(MY_TERMINAL_APP(g_application_get_default()));
    GPtrArray *commands = app_config_get_quick_commands(config);
    
    if (!commands) return;
    
    for (guint i = 0; i < commands->len; i++) {
        QuickCommand *cmd = g_ptr_array_index(commands, i);
        
        GtkWidget *btn = gtk_button_new_with_label(cmd->name);
        gtk_widget_set_tooltip_text(btn, cmd->command);
        g_object_set_data_full(G_OBJECT(btn), "command", g_strdup(cmd->command), g_free);
        g_object_set_data(G_OBJECT(btn), "index", GINT_TO_POINTER(i));
        
        g_signal_connect(btn, "clicked", G_CALLBACK(on_command_clicked), self);
        
        /* 右键菜单 */
        GtkGesture *right_click = gtk_gesture_click_new();
        gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(right_click), GDK_BUTTON_SECONDARY);
        g_signal_connect(right_click, "pressed", G_CALLBACK(on_button_right_click), btn);
        gtk_widget_add_controller(btn, GTK_EVENT_CONTROLLER(right_click));
        
        gtk_box_append(GTK_BOX(self->button_box), btn);
    }
}

/* 添加命令对话框回调 */
static void
on_add_dialog_response(GtkDialog *dialog, int response, gpointer user_data)
{
    QuickCommandBar *self = QUICK_COMMAND_BAR(user_data);
    
    if (response == GTK_RESPONSE_OK) {
        GtkWidget *name_entry = g_object_get_data(G_OBJECT(dialog), "name_entry");
        GtkWidget *cmd_entry = g_object_get_data(G_OBJECT(dialog), "cmd_entry");
        
        const char *name = gtk_editable_get_text(GTK_EDITABLE(name_entry));
        const char *command = gtk_editable_get_text(GTK_EDITABLE(cmd_entry));
        
        if (name && strlen(name) > 0 && command && strlen(command) > 0) {
            AppConfig *config = my_terminal_app_get_config(MY_TERMINAL_APP(g_application_get_default()));
            app_config_add_quick_command(config, name, command);
            app_config_save(config);
            rebuild_buttons(self);
        }
    }
    
    gtk_window_destroy(GTK_WINDOW(dialog));
}

typedef struct {
    QuickCommandBar *self;
    GtkWidget *name_entry;
    GtkWidget *cmd_entry;
    GtkWidget *window;
} AddDialogData;

static void
on_add_ok_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    AddDialogData *d = user_data;
    const char *name = gtk_editable_get_text(GTK_EDITABLE(d->name_entry));
    const char *command = gtk_editable_get_text(GTK_EDITABLE(d->cmd_entry));
    if (name && strlen(name) > 0 && command && strlen(command) > 0) {
        AppConfig *config = my_terminal_app_get_config(MY_TERMINAL_APP(g_application_get_default()));
        app_config_add_quick_command(config, name, command);
        app_config_save(config);
        rebuild_buttons(d->self);
    }
    gtk_window_destroy(GTK_WINDOW(d->window));
    g_free(d);
}

static void
on_add_cancel_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    AddDialogData *d = user_data;
    gtk_window_destroy(GTK_WINDOW(d->window));
    g_free(d);
}

/* 点击添加按钮 */
static void
on_add_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    QuickCommandBar *self = QUICK_COMMAND_BAR(user_data);
    
    GtkWidget *dialog = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(dialog), "添加快捷命令");
    gtk_window_set_transient_for(GTK_WINDOW(dialog),
        GTK_WINDOW(gtk_widget_get_root(GTK_WIDGET(self))));
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(dialog), 300, -1);
    
    GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(content, 12);
    gtk_widget_set_margin_end(content, 12);
    gtk_widget_set_margin_top(content, 12);
    gtk_widget_set_margin_bottom(content, 12);
    gtk_window_set_child(GTK_WINDOW(dialog), content);
    
    /* 名称输入 */
    GtkWidget *name_label = gtk_label_new("按钮名称:");
    gtk_widget_set_halign(name_label, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(content), name_label);
    
    GtkWidget *name_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(name_entry), "例如: 重启");
    gtk_box_append(GTK_BOX(content), name_entry);
    
    /* 命令输入 */
    GtkWidget *cmd_label = gtk_label_new("发送内容 (支持 \\n \\r):");
    gtk_widget_set_halign(cmd_label, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(content), cmd_label);
    
    GtkWidget *cmd_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(cmd_entry), "例如: reboot\\n");
    gtk_box_append(GTK_BOX(content), cmd_entry);
    
    /* 按钮行 */
    GtkWidget *btn_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(btn_box, GTK_ALIGN_END);
    gtk_box_append(GTK_BOX(content), btn_box);
    
    AddDialogData *d = g_new0(AddDialogData, 1);
    d->self = self;
    d->name_entry = name_entry;
    d->cmd_entry = cmd_entry;
    d->window = dialog;
    
    GtkWidget *cancel_btn = gtk_button_new_with_label("取消");
    g_signal_connect(cancel_btn, "clicked", G_CALLBACK(on_add_cancel_clicked), d);
    gtk_box_append(GTK_BOX(btn_box), cancel_btn);
    
    GtkWidget *ok_btn = gtk_button_new_with_label("添加");
    gtk_widget_add_css_class(ok_btn, "suggested-action");
    g_signal_connect(ok_btn, "clicked", G_CALLBACK(on_add_ok_clicked), d);
    gtk_box_append(GTK_BOX(btn_box), ok_btn);
    
    gtk_window_present(GTK_WINDOW(dialog));
}

/* Idle callback to rebuild buttons after main loop starts */
static gboolean
deferred_rebuild_buttons(gpointer user_data)
{
    QuickCommandBar *bar = QUICK_COMMAND_BAR(user_data);
    rebuild_buttons(bar);
    return G_SOURCE_REMOVE;
}

/* 公共 API */
GtkWidget *
quick_command_bar_new(TerminalTab *target)
{
    QuickCommandBar *bar = g_object_new(QUICK_COMMAND_BAR_TYPE, NULL);
    bar->target = target;
    /* Defer rebuild to avoid accessing config during early init */
    g_idle_add(deferred_rebuild_buttons, bar);
    return GTK_WIDGET(bar);
}

void
quick_command_bar_reload(QuickCommandBar *bar)
{
    if (bar) {
        rebuild_buttons(bar);
    }
}

void
quick_command_bar_set_target(QuickCommandBar *bar, TerminalTab *target)
{
    if (bar) {
        bar->target = target;
    }
}
