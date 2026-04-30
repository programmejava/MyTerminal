/*
 * MyTerminal - 串口终端程序
 * terminal_tab.c - 终端Tab基类实现
 */

#include "terminal_tab.h"
#include "../utils/hex_utils.h"
#include "../utils/file_transfer.h"
#include "../ui/quick_command_bar.h"
#include "../config/app_config.h"
#include "../app/application.h"
#include "../app/window.h"
#include "../ui/dialogs/alert_log_dialog.h"

#include "../ui/widgets/serial_plotter.h"

#include <gio/gio.h>

#ifdef HAVE_VTE
#include <vte/vte.h>
#endif

typedef struct {
    GtkWidget *toolbar;
    GtkWidget *hex_toggle;
    GtkWidget *clear_btn;
    GtkWidget *log_toggle;
    GtkWidget *plotter_btn;
    
    GtkWidget *stack;
    GtkWidget *vte;         /* VTE终端控件 */
    GtkWidget *text_view;   /* 普通/HEX显示控件 */
    GtkWidget *plotter;     /* 绘图控件 */
    GtkTextBuffer *buffer;
    
    GtkWidget *send_entry;
    GtkWidget *send_hex_check;
    GtkWidget *send_btn;
    
    gboolean hex_mode;
    gboolean logging;
    GOutputStream *log_stream; /* 自动日志流 */
    
    /* 示波器相关 */
    gboolean plot_mode;
    GString *plot_buffer;
    
    char *connection_id;    /* 连接标识用于保存配置 */
    
    /* 数据接收回调 - 用于转发等场景 */
    TerminalTabDataCallback data_callback;
    gpointer data_callback_user_data;
    
    /* 用户输入回调 - 用于转发 */
    TerminalTabUserInputCallback user_input_callback;
    gpointer user_input_callback_user_data;
    
    /* 搜索功能 */
    GtkWidget *search_bar;
    GtkWidget *search_entry;
    GtkWidget *search_prev_btn;
    GtkWidget *search_next_btn;
    VteRegex *search_regex;
    
    gboolean local_echo;    /* 本地回显开关 */
    
    /* 文件传输状态 */
    gpointer ft_state;      /* Cast to FileTransferState* */
    
    /* 关键词检测缓冲区 - 用于累积数据以检测跨包的关键词 */
    GString *keyword_buffer;  /* 滚动缓冲区 */
} TerminalTabPrivate;

static void start_auto_logging(TerminalTab *self, gboolean force);
static void stop_auto_logging(TerminalTab *self);
static void on_log_toggled(GtkToggleButton *button, gpointer user_data);



G_DEFINE_TYPE_WITH_PRIVATE(TerminalTab, terminal_tab, GTK_TYPE_BOX)

/* 搜索内容变化回调 */
static void
on_search_changed(GtkSearchEntry *entry, gpointer user_data)
{
    TerminalTab *self = TERMINAL_TAB(user_data);
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    
#ifdef HAVE_VTE
    if (!priv->vte) return;
    
    const char *text = gtk_editable_get_text(GTK_EDITABLE(entry));
    
    /* 清除旧的搜索 */
    if (priv->search_regex) {
        vte_regex_unref(priv->search_regex);
        priv->search_regex = NULL;
    }
    vte_terminal_search_set_regex(VTE_TERMINAL(priv->vte), NULL, 0);
    
    if (!text || strlen(text) == 0) return;
    
    /* 创建正则表达式 (简单转义) */
    GError *error = NULL;
    char *escaped = g_regex_escape_string(text, -1);
    priv->search_regex = vte_regex_new_for_search(escaped, -1, 0x00000008u, &error); /* PCRE2_CASELESS */
    g_free(escaped);
    
    if (priv->search_regex) {
        vte_terminal_search_set_regex(VTE_TERMINAL(priv->vte), priv->search_regex, 0);
        vte_terminal_search_find_next(VTE_TERMINAL(priv->vte));
    } else if (error) {
        g_warning("搜索正则表达式错误: %s", error->message);
        g_error_free(error);
    }
#endif
}

/* 搜索上一个 */
static void
on_search_prev(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    TerminalTab *self = TERMINAL_TAB(user_data);
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    
#ifdef HAVE_VTE
    if (priv->vte) {
        vte_terminal_search_find_previous(VTE_TERMINAL(priv->vte));
    }
#endif
}

/* 搜索下一个 */
static void
on_search_next(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    TerminalTab *self = TERMINAL_TAB(user_data);
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    
#ifdef HAVE_VTE
    if (priv->vte) {
        vte_terminal_search_find_next(VTE_TERMINAL(priv->vte));
    }
#endif
}

static void
on_clear_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    TerminalTab *self = TERMINAL_TAB(user_data);
    terminal_tab_clear(self);
}

static void
on_hex_toggled(GtkToggleButton *button, gpointer user_data)
{
    TerminalTab *self = TERMINAL_TAB(user_data);
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    priv->hex_mode = gtk_toggle_button_get_active(button);
    
    if (priv->stack) {
        if (priv->hex_mode) {
            gtk_stack_set_visible_child_name(GTK_STACK(priv->stack), "hex");
        } else {
#ifdef HAVE_VTE
            gtk_stack_set_visible_child_name(GTK_STACK(priv->stack), "vte");
            if (priv->vte) {
                gtk_widget_grab_focus(priv->vte);
            }
#else
            gtk_stack_set_visible_child_name(GTK_STACK(priv->stack), "hex");
#endif
        }
    }
}


static void
on_plotter_toggled(GtkToggleButton *button, gpointer user_data)
{
    TerminalTab *self = TERMINAL_TAB(user_data);
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    priv->plot_mode = gtk_toggle_button_get_active(button);
    
    if (priv->plot_mode) {
        gtk_stack_set_visible_child_name(GTK_STACK(priv->stack), "plotter");
        /* 关闭 HEX */
        if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(priv->hex_toggle)))
             gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(priv->hex_toggle), FALSE);
    } else {
        if (priv->hex_mode) {
             gtk_stack_set_visible_child_name(GTK_STACK(priv->stack), "hex");
        } else {
#ifdef HAVE_VTE
             gtk_stack_set_visible_child_name(GTK_STACK(priv->stack), "vte");
#else
             gtk_stack_set_visible_child_name(GTK_STACK(priv->stack), "hex");
#endif
        }
    }
}

static void
on_log_toggled(GtkToggleButton *button, gpointer user_data)
{
    TerminalTab *self = TERMINAL_TAB(user_data);
    if (gtk_toggle_button_get_active(button)) {
        start_auto_logging(self, TRUE);
    } else {
        stop_auto_logging(self);
    }
}

static void
on_send_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    TerminalTab *self = TERMINAL_TAB(user_data);
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    
    const char *text = gtk_editable_get_text(GTK_EDITABLE(priv->send_entry));
    if (!text || !*text) return;
    
    if (gtk_check_button_get_active(GTK_CHECK_BUTTON(priv->send_hex_check))) {
        terminal_tab_send_hex(self, text);
        
        /* 触发用户输入回调 - 用于转发 */
        size_t len = 0;
        guint8 *data = hex_string_to_bytes(text, &len);
        if (data) {
            terminal_tab_notify_user_input(self, data, len);
            g_free(data);
        }
        
        /* 本地回显 (HEX模式) */
        char *echo = g_strdup_printf("TX(HEX): %s\n", text);
        terminal_tab_append_text(self, echo);
        g_free(echo);
    } else {
        terminal_tab_send_text(self, text);
        
        /* 触发用户输入回调 - 用于转发 */
        terminal_tab_notify_user_input(self, (const guint8 *)text, strlen(text));
        
        /* 本地回显 (文本模式) */
        terminal_tab_append_text(self, text);
    }
    
    gtk_editable_set_text(GTK_EDITABLE(priv->send_entry), "");
}

static void
on_entry_activate(GtkEntry *entry G_GNUC_UNUSED, gpointer user_data)
{
    on_send_clicked(NULL, user_data);
}

#ifdef HAVE_VTE
static void
on_vte_commit(VteTerminal *terminal G_GNUC_UNUSED,
              gchar       *text,
              guint        size,
              gpointer     user_data)
{
    TerminalTab *self = TERMINAL_TAB(user_data);
    
    /* 将VTE捕获的用户输入发送到后端 */
    if (size > 0) {
        terminal_tab_send_data(self, (guint8 *)text, size);
        
        /* 本地回显 (直接输入模式) */
        /* 仅当 local_echo 为 TRUE 时才回显 (SSH不需要，串口需要) */
        TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
        if (priv->local_echo) {
            terminal_tab_append_data(self, (const guint8 *)text, size, FALSE);
        }
        
        /* 触发用户输入回调 - 用于转发 */
        terminal_tab_notify_user_input(self, (const guint8 *)text, size);
    }
}
#endif

static void
terminal_tab_init(TerminalTab *self)
{
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    priv->logging = TRUE;
    priv->hex_mode = FALSE;
    priv->local_echo = TRUE; /* 默认为 TRUE (适应串口) */
    priv->keyword_buffer = g_string_new("");  /* 初始化关键词检测缓冲区 */
    
    gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_VERTICAL);
    gtk_widget_set_margin_start(GTK_WIDGET(self), 4);
    gtk_widget_set_margin_end(GTK_WIDGET(self), 4);
    gtk_widget_set_margin_top(GTK_WIDGET(self), 4);
    gtk_widget_set_margin_bottom(GTK_WIDGET(self), 4);
    
    /* 工具栏 */
    priv->toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_margin_bottom(priv->toolbar, 4);
    
    /* 搜索按钮 - 新增 */
    GtkWidget *search_btn = gtk_button_new_with_label("搜索");
    gtk_widget_set_tooltip_text(search_btn, "显示搜索栏 (Ctrl+F)");
    g_signal_connect_swapped(search_btn, "clicked", G_CALLBACK(terminal_tab_toggle_search), self);
    gtk_box_append(GTK_BOX(priv->toolbar), search_btn);
    
    priv->hex_toggle = gtk_toggle_button_new_with_label("HEX");
    gtk_widget_set_tooltip_text(priv->hex_toggle, "HEX显示模式");
    g_signal_connect(priv->hex_toggle, "toggled", G_CALLBACK(on_hex_toggled), self);
    gtk_box_append(GTK_BOX(priv->toolbar), priv->hex_toggle);
    
    priv->plotter_btn = gtk_toggle_button_new_with_label("📈 绘图");
    gtk_widget_set_tooltip_text(priv->plotter_btn, "实时数据绘图 (CSV格式)");
    g_signal_connect(priv->plotter_btn, "toggled", G_CALLBACK(on_plotter_toggled), self);
    gtk_box_append(GTK_BOX(priv->toolbar), priv->plotter_btn);
    
    priv->clear_btn = gtk_button_new_with_label("清屏");
    g_signal_connect(priv->clear_btn, "clicked", G_CALLBACK(on_clear_clicked), self);
    gtk_box_append(GTK_BOX(priv->toolbar), priv->clear_btn);
    
    priv->log_toggle = gtk_toggle_button_new_with_label("日志");
    gtk_widget_set_tooltip_text(priv->log_toggle, "开启/关闭日志记录");
    g_signal_connect(priv->log_toggle, "toggled", G_CALLBACK(on_log_toggled), self);
    gtk_box_append(GTK_BOX(priv->toolbar), priv->log_toggle);
    
    gtk_box_append(GTK_BOX(self), priv->toolbar);
    
    /* 快捷键控制器 (Ctrl+F) */
    GtkShortcutTrigger *trigger = gtk_shortcut_trigger_parse_string("<Control>f");
    GtkShortcutAction *action = gtk_callback_action_new((GtkShortcutFunc)terminal_tab_toggle_search, NULL, NULL);
    GtkShortcut *shortcut = gtk_shortcut_new(trigger, action);
    GtkEventController *shortcut_controller = gtk_shortcut_controller_new();
    gtk_shortcut_controller_add_shortcut(GTK_SHORTCUT_CONTROLLER(shortcut_controller), shortcut);
    gtk_widget_add_controller(GTK_WIDGET(self), shortcut_controller);
    
    /* 显示堆栈 */
    priv->stack = gtk_stack_new();
    gtk_widget_set_vexpand(priv->stack, TRUE);
    gtk_widget_set_hexpand(priv->stack, TRUE);
    
    /* 1. VTE页面 (如果有) */
#ifdef HAVE_VTE
    priv->vte = vte_terminal_new();
    gtk_widget_set_hexpand(priv->vte, TRUE);
    gtk_widget_set_vexpand(priv->vte, TRUE);
    /* 默认设置 */
    vte_terminal_set_scrollback_lines(VTE_TERMINAL(priv->vte), 10000);
    vte_terminal_set_mouse_autohide(VTE_TERMINAL(priv->vte), TRUE);
    /* 输入信号 */
    g_signal_connect(priv->vte, "commit", G_CALLBACK(on_vte_commit), self);
    
    gtk_stack_add_named(GTK_STACK(priv->stack), priv->vte, "vte");
#else
    priv->vte = NULL;
#endif

    /* 2. 普通/HEX文本页面 */
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                    GTK_POLICY_AUTOMATIC,
                                    GTK_POLICY_AUTOMATIC);
    
    priv->text_view = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(priv->text_view), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(priv->text_view), TRUE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(priv->text_view), GTK_WRAP_CHAR);
    priv->buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(priv->text_view));
    
    /* 样式 */
    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_string(provider,
        "textview {"
        "    background-color: #1e1e1e;"
        "    color: #d4d4d4;"
        "    font-family: 'Monospace';"
        "    font-size: 11pt;"
        "}"
        "textview text {"
        "    background-color: #1e1e1e;"
        "}");
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
    
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), priv->text_view);
    gtk_stack_add_named(GTK_STACK(priv->stack), scroll, "hex");
    
    /* 示波器 */
    priv->plotter = serial_plotter_new();
    gtk_stack_add_named(GTK_STACK(priv->stack), priv->plotter, "plotter");
    
    gtk_box_append(GTK_BOX(self), priv->stack);
    
    /* 默认显示页面 */
#ifdef HAVE_VTE
    gtk_stack_set_visible_child_name(GTK_STACK(priv->stack), "vte");
#else
    gtk_stack_set_visible_child_name(GTK_STACK(priv->stack), "hex");
#endif

    /* 搜索栏 */
    priv->search_bar = gtk_search_bar_new();
    gtk_search_bar_set_show_close_button(GTK_SEARCH_BAR(priv->search_bar), TRUE);
    
    GtkWidget *search_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    
    priv->search_entry = gtk_search_entry_new();
    gtk_widget_set_hexpand(priv->search_entry, TRUE);
    g_signal_connect(priv->search_entry, "search-changed", G_CALLBACK(on_search_changed), self);
    g_signal_connect(priv->search_entry, "activate", G_CALLBACK(on_search_next), self);
    gtk_box_append(GTK_BOX(search_box), priv->search_entry);
    
    priv->search_prev_btn = gtk_button_new_from_icon_name("go-up-symbolic");
    gtk_widget_set_tooltip_text(priv->search_prev_btn, "上一个");
    g_signal_connect(priv->search_prev_btn, "clicked", G_CALLBACK(on_search_prev), self);
    gtk_box_append(GTK_BOX(search_box), priv->search_prev_btn);
    
    priv->search_next_btn = gtk_button_new_from_icon_name("go-down-symbolic");
    gtk_widget_set_tooltip_text(priv->search_next_btn, "下一个");
    g_signal_connect(priv->search_next_btn, "clicked", G_CALLBACK(on_search_next), self);
    gtk_box_append(GTK_BOX(search_box), priv->search_next_btn);
    
    gtk_search_bar_set_child(GTK_SEARCH_BAR(priv->search_bar), search_box);
    gtk_search_bar_connect_entry(GTK_SEARCH_BAR(priv->search_bar), GTK_EDITABLE(priv->search_entry));
    gtk_box_append(GTK_BOX(self), priv->search_bar);
    
    priv->search_regex = NULL;

    /* 快速命令栏 */
    GtkWidget *quick_bar = quick_command_bar_new(self);
    gtk_box_append(GTK_BOX(self), quick_bar);
    
    /* 发送区 */
    GtkWidget *send_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_top(send_box, 4);
    
    priv->send_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(priv->send_entry), "输入发送内容...");
    gtk_widget_set_hexpand(priv->send_entry, TRUE);
    g_signal_connect(priv->send_entry, "activate", G_CALLBACK(on_entry_activate), self);
    gtk_box_append(GTK_BOX(send_box), priv->send_entry);
    
    priv->send_hex_check = gtk_check_button_new_with_label("HEX");
    gtk_widget_set_tooltip_text(priv->send_hex_check, "以HEX格式发送");
    gtk_box_append(GTK_BOX(send_box), priv->send_hex_check);
    
    priv->send_btn = gtk_button_new_with_label("发送");
    g_signal_connect(priv->send_btn, "clicked", G_CALLBACK(on_send_clicked), self);
    gtk_box_append(GTK_BOX(send_box), priv->send_btn);
    
    gtk_box_append(GTK_BOX(self), send_box);
    
    priv->hex_mode = FALSE;
    priv->hex_mode = FALSE;
    priv->logging = FALSE;
    priv->log_stream = NULL;
}

static void
stop_auto_logging(TerminalTab *self)
{
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    if (priv->log_stream) {
        g_output_stream_close(priv->log_stream, NULL, NULL);
        g_object_unref(priv->log_stream);
        priv->log_stream = NULL;
    }
    
    if (priv->log_toggle) {
        g_signal_handlers_block_by_func(priv->log_toggle, on_log_toggled, self);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(priv->log_toggle), FALSE);
        g_signal_handlers_unblock_by_func(priv->log_toggle, on_log_toggled, self);
    }
}

static void
start_auto_logging(TerminalTab *self, gboolean force)
{
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    AppConfig *config = my_terminal_app_get_config(MY_TERMINAL_APP(g_application_get_default()));
    
    /* 先关闭可能的旧日志 */
    stop_auto_logging(self);
    
    if (!priv->connection_id) return;
    if (!force && !app_config_get_auto_log_enabled(config)) return;
    
    const char *log_root = app_config_get_log_save_path(config);
    if (!log_root) return;
    
    /* 创建日期目录: Logs/YYYY-MM-DD/ */
    GDateTime *now = g_date_time_new_now_local();
    char *date_str = g_date_time_format(now, "%Y-%m-%d");
    char *log_dir = g_build_filename(log_root, date_str, NULL);
    g_mkdir_with_parents(log_dir, 0755);
    
    /* 对 connection_id 进行文件名清洗 */
    char *safe_id = g_strdup(priv->connection_id);
    g_strdelimit(safe_id, "/\\:*?\"<>|", '_');
    
    char *time_str = g_date_time_format(now, "%H-%M-%S");
    char *filename = g_strdup_printf("%s_%s.log", safe_id, time_str);
    char *full_path = g_build_filename(log_dir, filename, NULL);
    
    GFile *file = g_file_new_for_path(full_path);
    /* Append 模式 */
    GFileOutputStream *stream = g_file_append_to(file, G_FILE_CREATE_NONE, NULL, NULL);
    
    if (!stream) {
        /* 如果 append 失败，尝试 create */
        stream = g_file_create(file, G_FILE_CREATE_NONE, NULL, NULL);
    }
    
    if (stream) {
        priv->log_stream = G_OUTPUT_STREAM(stream);
        g_debug("开始自动日志: %s", full_path);
        
        if (priv->log_toggle) {
            g_signal_handlers_block_by_func(priv->log_toggle, on_log_toggled, self);
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(priv->log_toggle), TRUE);
            g_signal_handlers_unblock_by_func(priv->log_toggle, on_log_toggled, self);
        }
    } else {
        g_warning("无法创建日志文件: %s", full_path);
    }

    g_object_unref(file);
    g_free(full_path);
    g_free(filename);
    g_free(time_str);
    g_free(safe_id);
    g_free(log_dir);
    g_free(date_str);
    g_date_time_unref(now);
}

static void
terminal_tab_dispose(GObject *object)
{
    TerminalTab *self = TERMINAL_TAB(object);
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);

    stop_auto_logging(self);
    
    if (priv->keyword_buffer) {
        g_string_free(priv->keyword_buffer, TRUE);
        priv->keyword_buffer = NULL;
    }
    
    if (priv->plot_buffer) {
        g_string_free(priv->plot_buffer, TRUE);
        priv->plot_buffer = NULL;
    }
    
    /* 释放其他资源 */
    if (priv->search_regex) {
    #ifdef HAVE_VTE
        vte_regex_unref(priv->search_regex);
    #endif
        priv->search_regex = NULL;
    }
    g_free(priv->connection_id);
    priv->connection_id = NULL;

    G_OBJECT_CLASS(terminal_tab_parent_class)->dispose(object);
}

static void
terminal_tab_class_init(TerminalTabClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->dispose = terminal_tab_dispose;

    klass->connect = NULL;
    klass->disconnect = NULL;
    klass->send_data = NULL;
    klass->is_connected = NULL;
}

gboolean
terminal_tab_connect(TerminalTab *self)
{
    TerminalTabClass *klass = TERMINAL_TAB_GET_CLASS(self);
    if (klass->connect) {
        return klass->connect(self);
    }
    return FALSE;
}

void
terminal_tab_disconnect(TerminalTab *self)
{
    TerminalTabClass *klass = TERMINAL_TAB_GET_CLASS(self);
    if (klass->disconnect) {
        klass->disconnect(self);
    }
}

void
terminal_tab_send_data(TerminalTab *self, const guint8 *data, gsize len)
{
    TerminalTabClass *klass = TERMINAL_TAB_GET_CLASS(self);
    if (klass->send_data) {
        klass->send_data(self, data, len);
    }
}

void
terminal_tab_send_text(TerminalTab *self, const char *text)
{
    if (text) {
        terminal_tab_send_data(self, (const guint8 *)text, strlen(text));
    }
}

void
terminal_tab_send_hex(TerminalTab *self, const char *hex_str)
{
    gsize len;
    guint8 *data = hex_string_to_bytes(hex_str, &len);
    if (data) {
        terminal_tab_send_data(self, data, len);
        g_free(data);
    }
}

gboolean
terminal_tab_is_connected(TerminalTab *self)
{
    TerminalTabClass *klass = TERMINAL_TAB_GET_CLASS(self);
    if (klass->is_connected) {
        return klass->is_connected(self);
    }
    return FALSE;
}

/* 检查关键词警告并发送通知，返回是否找到匹配 */
static gboolean
check_keyword_alerts(TerminalTab *self, const char *text)
{
    if (!text || !*text) return FALSE;
    
    GApplication *app = g_application_get_default();
    if (!app) return FALSE;
    
    AppConfig *config = my_terminal_app_get_config(MY_TERMINAL_APP(app));
    if (!config) return FALSE;
    
    GPtrArray *alerts = app_config_get_keyword_alerts(config);
    if (!alerts || alerts->len == 0) return FALSE;
    
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    gboolean found = FALSE;
    
    for (guint i = 0; i < alerts->len; i++) {
        KeywordAlert *alert = g_ptr_array_index(alerts, i);
        if (!alert || !alert->keyword) continue;
        
        /* 检查文本中是否包含关键词 */
        if (g_strstr_len(text, -1, alert->keyword)) {
            /* 找到匹配的关键词 */
            const char *conn_id = terminal_tab_get_connection_id(self);
            found = TRUE;
            
            /* 控制台输出警告 (始终输出，作为反馈) */
            g_message("⚠️ 关键词告警: 在 [%s] 中检测到关键词 '%s'", 
                     conn_id ? conn_id : "终端", alert->keyword);
            
            /* 记录到警报日志 */
            alert_log_add(conn_id, alert->keyword, NULL);
            
            /* 在应用窗口显示 Toast 通知 */
            {
                GtkRoot *root = gtk_widget_get_root(GTK_WIDGET(self));
                if (root && MY_TERMINAL_IS_WINDOW(root)) {
                    char *toast_msg = g_strdup_printf("⚠️ 关键词告警: 在 [%s] 中检测到 '%s'",
                                                      conn_id ? conn_id : "终端", alert->keyword);
                    my_terminal_window_show_toast(MY_TERMINAL_WINDOW(root), toast_msg);
                    g_free(toast_msg);
                }
            }
            
            /* 发送桌面通知 (需要 freedesktop notifications 服务) */
            if (alert->notify) {
                char *title = g_strdup_printf("关键词告警: %s", alert->keyword);
                char *body = g_strdup_printf("在 %s 中检测到关键词", 
                                             conn_id ? conn_id : "终端");
                
                GNotification *notification = g_notification_new(title);
                g_notification_set_body(notification, body);
                g_notification_set_priority(notification, G_NOTIFICATION_PRIORITY_HIGH);
                
                /* 使用唯一ID避免重复通知刷屏 */
                char *notif_id = g_strdup_printf("keyword-%s-%u", alert->keyword, (guint)(g_get_monotonic_time() / 1000000));
                g_application_send_notification(app, notif_id, notification);
                
                g_free(notif_id);
                g_object_unref(notification);
                g_free(title);
                g_free(body);
            }
            
            /* 播放提示音 */
            if (alert->sound) {
                /* 使用系统默认提示音 */
                GdkDisplay *display = gdk_display_get_default();
                if (display) {
                    gdk_display_beep(display);
                }
                /* 备用：向终端输出 BEL 字符 */
                g_print("\a");
                fflush(stdout);
            }
        }
    }
    return found;
}

void
terminal_tab_append_text(TerminalTab *self, const char *text)
{
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    
#ifdef HAVE_VTE
    if (!priv->hex_mode && priv->vte && GTK_IS_WIDGET(priv->vte)) {
        /* 如果在VTE模式，直接feed text */
        if (VTE_IS_TERMINAL(priv->vte)) {
            vte_terminal_feed(VTE_TERMINAL(priv->vte), text, -1);
        }
        return;
    }
#endif

    /* 检查 TextView 和 Buffer 是否有效 */
    if (!priv->buffer || !GTK_IS_TEXT_BUFFER(priv->buffer) || 
        !priv->text_view || !GTK_IS_TEXT_VIEW(priv->text_view)) {
        return;
    }

    GtkTextIter end;
    gtk_text_buffer_get_end_iter(priv->buffer, &end);
    gtk_text_buffer_insert(priv->buffer, &end, text, -1);
    
    /* 滚动到底部 */
    gtk_text_buffer_get_end_iter(priv->buffer, &end);
    GtkTextMark *mark = gtk_text_buffer_create_mark(priv->buffer, NULL, &end, FALSE);
    gtk_text_view_scroll_to_mark(GTK_TEXT_VIEW(priv->text_view), mark, 0.0, FALSE, 0.0, 1.0);
    gtk_text_buffer_delete_mark(priv->buffer, mark);
}

void
terminal_tab_append_data(TerminalTab *self, const guint8 *data, gsize len, gboolean is_hex)
{
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    
    /* 自动日志写入 */
    if (priv->log_stream && len > 0) {
        /* 异步写入，不处理错误以提高性能，忽略回调 */
        g_output_stream_write_async(priv->log_stream, data, len, G_PRIORITY_LOW, NULL, NULL, NULL);
    }
    
    /* 示波器数据解析 */
    if (priv->plot_mode && priv->plotter) {
        if (!priv->plot_buffer) priv->plot_buffer = g_string_new("");
        
        g_string_append_len(priv->plot_buffer, (const char *)data, len);
        
        char *p;
        while ((p = strchr(priv->plot_buffer->str, '\n')) != NULL) {
            *p = '\0'; // Terminate line
            
            char *line = priv->plot_buffer->str;
            if (strlen(line) > 0) {
                char **tokens = g_regex_split_simple("[,\\s]+", line, 0, 0);
                GArray *vals = g_array_new(FALSE, FALSE, sizeof(double));
                
                for (int i = 0; tokens[i] != NULL; i++) {
                    if (strlen(tokens[i]) == 0) continue;
                    char *endptr;
                    double v = g_ascii_strtod(tokens[i], &endptr);
                    if (endptr != tokens[i]) {
                        g_array_append_val(vals, v);
                    }
                }
                g_strfreev(tokens);
                
                if (vals->len > 0) {
                    serial_plotter_add_values(MY_SERIAL_PLOTTER(priv->plotter), 
                                              (double*)vals->data, vals->len);
                }
                g_array_free(vals, TRUE);
            }
            g_string_erase(priv->plot_buffer, 0, (p - priv->plot_buffer->str) + 1);
        }
    }
    
    /* 先检查关键词警告（在非HEX模式下） - 使用滚动缓冲区累积数据 */
    if (!is_hex && !priv->hex_mode && len > 0 && priv->keyword_buffer) {
        /* 先直接在新数据中检测关键词（处理大块数据） */
        char *new_text = g_strndup((const char *)data, len);
        gboolean found_in_new = check_keyword_alerts(self, new_text);
        g_free(new_text);
        
        /* 如果在新数据中找到了关键词，清空缓冲区重新开始 */
        if (found_in_new) {
            g_string_truncate(priv->keyword_buffer, 0);
        } else {
            /* 追加新数据到缓冲区，用于检测跨包的关键词 */
            g_string_append_len(priv->keyword_buffer, (const char *)data, len);
            
            /* 限制缓冲区大小为 256 字节，防止无限增长 */
            #define KEYWORD_BUFFER_MAX_SIZE 256
            if (priv->keyword_buffer->len > KEYWORD_BUFFER_MAX_SIZE) {
                gsize trim = priv->keyword_buffer->len - KEYWORD_BUFFER_MAX_SIZE;
                g_string_erase(priv->keyword_buffer, 0, trim);
            }
            
            /* 在累积的缓冲区中检测跨包关键词 */
            if (check_keyword_alerts(self, priv->keyword_buffer->str)) {
                /* 找到关键词后清空缓冲区，防止重复告警 */
                g_string_truncate(priv->keyword_buffer, 0);
            }
        }
    }
    
    if (is_hex || priv->hex_mode) {
        char *hex = bytes_to_hex_string(data, len);
        terminal_tab_append_text(self, hex);
        terminal_tab_append_text(self, "\n");
        g_free(hex);
    } else {
#ifdef HAVE_VTE
        /* 检查是否处于文件传输模式 */
        if (priv->ft_state) {
            file_transfer_feed_data((FileTransferState *)priv->ft_state, data, len);
            /* 在传输期间仍然显示数据到 VTE? 通常 ZMODEM 数据是乱码 */
            /* 最好是屏蔽显示，或者只显示一点点进度字符 */
            return;
        }

        /* ZMODEM 下载自动检测 (简易版) */
        /* rz 启动发送: **\x18B00... */
        if (len >= 4 && data[0] == '*' && data[1] == '*' && data[2] == '\x18' && data[3] == 'B') {
            /* 检测到 ZMODEM 下载请求 */
            /* 这里的逻辑比较复杂，因为我们需要弹窗选择保存路径 */
            /* 但这是一个异步回调，不能阻塞 */
            /* TODO: 发出信号或异步调用 Window 来处理 */
            g_message("检测到 ZMODEM 下载请求");
            
            /* 临时：通知用户，但还没有完全实现自动接收流程 */
            /* 因为需要获取 save_dir，这需要 UI 交互 */
            /* 可以在这里触发一个 GSignal "download-requested" */
        }

        if (priv->vte && GTK_IS_WIDGET(priv->vte) && VTE_IS_TERMINAL(priv->vte)) {
            vte_terminal_feed(VTE_TERMINAL(priv->vte), (const char *)data, len);
            return;
        }
#endif
        char *text = g_strndup((const char *)data, len);
        terminal_tab_append_text(self, text);
        g_free(text);
    }
}

void
terminal_tab_clear(TerminalTab *self)
{
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    
#ifdef HAVE_VTE
    if (priv->vte) {
        /* VTE reset */
        vte_terminal_reset(VTE_TERMINAL(priv->vte), TRUE, TRUE);
    }
#endif
    gtk_text_buffer_set_text(priv->buffer, "", 0);
}

void
terminal_tab_set_hex_mode(TerminalTab *self, gboolean hex_mode)
{
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    priv->hex_mode = hex_mode;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(priv->hex_toggle), hex_mode);
    on_hex_toggled(GTK_TOGGLE_BUTTON(priv->hex_toggle), self);
}

gboolean
terminal_tab_get_hex_mode(TerminalTab *self)
{
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    return priv->hex_mode;
}

void
terminal_tab_set_font(TerminalTab *self, const char *font_desc)
{
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    if (!font_desc) return;
    
    /* 解析Pango字体描述以提取CSS属性 */
    PangoFontDescription *desc = pango_font_description_from_string(font_desc);
    const char *family = pango_font_description_get_family(desc);
    int size_pt = pango_font_description_get_size(desc) / PANGO_SCALE;
    
    /* 更新 TextView 字体 (CSS) */
    if (family && size_pt > 0) {
        GtkCssProvider *provider = gtk_css_provider_new();
        char *css = g_strdup_printf("textview { font-family: '%s'; font-size: %dpt; }", 
                                    family, size_pt);
        gtk_css_provider_load_from_string(provider, css);
        g_free(css);
        
        gtk_style_context_add_provider(gtk_widget_get_style_context(priv->text_view),
                                       GTK_STYLE_PROVIDER(provider),
                                       GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
        g_object_unref(provider);
    }
    
#ifdef HAVE_VTE
    /* 更新 VTE 字体 */
    if (priv->vte) {
        vte_terminal_set_font(VTE_TERMINAL(priv->vte), desc);
    }
#endif
    
    pango_font_description_free(desc);
}

void
terminal_tab_set_scrollback(TerminalTab *self, int lines)
{
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    
#ifdef HAVE_VTE
    if (priv->vte) {
        vte_terminal_set_scrollback_lines(VTE_TERMINAL(priv->vte), lines);
    }
#endif
    /* TextView 没有直接的 scrollback limit API，通常需要手动清理 buffer，这里暂略 */
}

/* VTE外观设置 */
void
terminal_tab_set_colors(TerminalTab *self, const char *bg_color, const char *fg_color,
                        const char *cursor_color, const char *selection_color G_GNUC_UNUSED)
{
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    
#ifdef HAVE_VTE
    if (!priv->vte) return;
    
    GdkRGBA bg, fg, cursor;
    
    if (bg_color && gdk_rgba_parse(&bg, bg_color) &&
        fg_color && gdk_rgba_parse(&fg, fg_color)) {
        vte_terminal_set_colors(VTE_TERMINAL(priv->vte), &fg, &bg, NULL, 0);
    }
    
    if (cursor_color && gdk_rgba_parse(&cursor, cursor_color)) {
        vte_terminal_set_color_cursor(VTE_TERMINAL(priv->vte), &cursor);
    }
#endif
    
    /* 更新TextView样式 */
    if (priv->text_view && bg_color && fg_color) {
        GtkCssProvider *provider = gtk_css_provider_new();
        char *css = g_strdup_printf(
            "textview { background-color: %s; color: %s; }"
            "textview text { background-color: %s; color: %s; }",
            bg_color, fg_color, bg_color, fg_color);
        gtk_css_provider_load_from_string(provider, css);
        g_free(css);
        
        gtk_style_context_add_provider(gtk_widget_get_style_context(priv->text_view),
                                       GTK_STYLE_PROVIDER(provider),
                                       GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
        g_object_unref(provider);
    }
}

void
terminal_tab_set_cursor_shape(TerminalTab *self, int shape)
{
#ifdef HAVE_VTE
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    if (priv->vte) {
        vte_terminal_set_cursor_shape(VTE_TERMINAL(priv->vte), (VteCursorShape)shape);
    }
#else
    (void)self;
    (void)shape;
#endif
}

void
terminal_tab_set_cursor_blink(TerminalTab *self, gboolean blink)
{
#ifdef HAVE_VTE
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    if (priv->vte) {
        vte_terminal_set_cursor_blink_mode(VTE_TERMINAL(priv->vte),
            blink ? VTE_CURSOR_BLINK_ON : VTE_CURSOR_BLINK_OFF);
    }
#else
    (void)self;
    (void)blink;
#endif
}

GtkWidget *
terminal_tab_get_vte(TerminalTab *self)
{
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    return priv->vte;
}

const char *
terminal_tab_get_connection_id(TerminalTab *self)
{
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    return priv->connection_id;
}

void
terminal_tab_set_connection_id(TerminalTab *self, const char *id)
{
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    g_free(priv->connection_id);
    priv->connection_id = g_strdup(id);
    
    /* 设置连接ID通常意味着连接已建立或重新连接，尝试启动日志 */
    /* 设置连接ID通常意味着连接已建立或重新连接，尝试启动日志 */
    start_auto_logging(self, FALSE);
}

/* 数据接收回调相关函数 */
void
terminal_tab_set_data_callback(TerminalTab *self, TerminalTabDataCallback callback, gpointer user_data)
{
    g_return_if_fail(TERMINAL_IS_TAB(self));
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    priv->data_callback = callback;
    priv->data_callback_user_data = user_data;
}

void
terminal_tab_remove_data_callback(TerminalTab *self)
{
    g_return_if_fail(TERMINAL_IS_TAB(self));
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    priv->data_callback = NULL;
    priv->data_callback_user_data = NULL;
}

void
terminal_tab_notify_data_received(TerminalTab *self, const guint8 *data, gsize len)
{
    g_return_if_fail(TERMINAL_IS_TAB(self));
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    if (priv->data_callback) {
        priv->data_callback(self, data, len, priv->data_callback_user_data);
    }
}

/* 用户输入回调相关函数 */
void
terminal_tab_set_user_input_callback(TerminalTab *self, TerminalTabUserInputCallback callback, gpointer user_data)
{
    g_return_if_fail(TERMINAL_IS_TAB(self));
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    priv->user_input_callback = callback;
    priv->user_input_callback_user_data = user_data;
}

void
terminal_tab_remove_user_input_callback(TerminalTab *self)
{
    g_return_if_fail(TERMINAL_IS_TAB(self));
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    priv->user_input_callback = NULL;
    priv->user_input_callback_user_data = NULL;
}

void
terminal_tab_notify_user_input(TerminalTab *self, const guint8 *data, gsize len)
{
    g_return_if_fail(TERMINAL_IS_TAB(self));
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    if (priv->user_input_callback) {
        priv->user_input_callback(self, data, len, priv->user_input_callback_user_data);
    }
}

void
terminal_tab_set_local_echo(TerminalTab *self, gboolean enabled)
{
    g_return_if_fail(TERMINAL_IS_TAB(self));
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    priv->local_echo = enabled;
}

gboolean
terminal_tab_get_local_echo(TerminalTab *self)
{
    g_return_val_if_fail(TERMINAL_IS_TAB(self), FALSE);
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    return priv->local_echo;
}

void
terminal_tab_toggle_search(TerminalTab *self)
{
    g_return_if_fail(TERMINAL_IS_TAB(self));
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    
    if (priv->search_bar) {
        gboolean visible = gtk_search_bar_get_search_mode(GTK_SEARCH_BAR(priv->search_bar));
        gtk_search_bar_set_search_mode(GTK_SEARCH_BAR(priv->search_bar), !visible);
        
        if (!visible && priv->search_entry) {
            gtk_widget_grab_focus(priv->search_entry);
        }
    }
}

void
terminal_tab_set_file_transfer_state(TerminalTab *self, gpointer state)
{
    g_return_if_fail(TERMINAL_IS_TAB(self));
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    priv->ft_state = state;
}

gpointer
terminal_tab_get_file_transfer_state(TerminalTab *self)
{
    g_return_val_if_fail(TERMINAL_IS_TAB(self), NULL);
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    return priv->ft_state;
}
