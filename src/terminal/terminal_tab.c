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

#include "../i18n.h"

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
    
    GtkWidget *send_box;    /* 底部发送栏（窗口全局挂载） */
    GtkWidget *send_entry;
    GtkWidget *send_hex_check;
    GtkWidget *send_btn;

    GtkWidget *quick_bar;   /* 快速命令栏（窗口全局挂载） */
    
    /* 标题栏（平铺模式显示） */
    GtkWidget *title_bar;
    GtkWidget *title_label;
    GtkWidget *title_status_label;
    GtkWidget *title_close_btn;
    gboolean tiled_mode;    /* 是否处于平铺模式 */
    
    /* 标题栏关闭按钮回调（由窗口设置） */
    void (*title_close_cb)(TerminalTab *self, gpointer user_data);
    gpointer title_close_cb_data;
    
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
    
    /* 命令历史 */
    GPtrArray *history;         /* 历史命令数组 */
    int history_index;          /* 当前浏览位置，-1 表示最新 */
    char *history_temp;         /* 保存正在输入的临时内容 */

    /* 定时发送 */
    guint timer_source_id;      /* 定时器 source id，0 表示未启动 */
    GtkWidget *timer_spin;      /* 间隔输入控件 (ms) */
    GtkWidget *timer_toggle;    /* 定时开关按钮 */

    /* 编码 */
    char *encoding;             /* 接收数据编码，默认 "UTF-8" */
    GtkWidget *encoding_combo;  /* 编码选择下拉框 */

    /* 收发字节统计 */
    guint64 rx_bytes;
    guint64 tx_bytes;
    
    /* 文件传输状态 */
    gpointer ft_state;      /* Cast to FileTransferState* */
    
    /* 关键词检测缓冲区 - 用于累积数据以检测跨包的关键词 */
    GString *keyword_buffer;  /* 滚动缓冲区 */

    gboolean compact_mode;
} TerminalTabPrivate;

static void start_auto_logging(TerminalTab *self, gboolean force);
static void stop_auto_logging(TerminalTab *self);
static void on_log_toggled(GtkToggleButton *button, gpointer user_data);

static gboolean
terminal_tab_should_use_compact_mode(void)
{
    GdkDisplay *display = gdk_display_get_default();
    if (!display) return FALSE;

    GdkMonitor *monitor = NULL;
    GListModel *monitors = gdk_display_get_monitors(display);
    if (monitors && g_list_model_get_n_items(monitors) > 0) {
        monitor = GDK_MONITOR(g_list_model_get_item(monitors, 0));
    }

    if (!GDK_IS_MONITOR(monitor)) return FALSE;

    GdkRectangle geometry;
    gdk_monitor_get_geometry(monitor, &geometry);
    g_object_unref(monitor);

    return geometry.width < 800 || geometry.height < 600;
}

static gboolean
on_search_shortcut(GtkWidget *widget,
                   GVariant  *args G_GNUC_UNUSED,
                   gpointer   user_data G_GNUC_UNUSED)
{
    if (TERMINAL_IS_TAB(widget)) {
        terminal_tab_toggle_search(TERMINAL_TAB(widget));
        return TRUE;
    }

    return FALSE;
}



G_DEFINE_TYPE_WITH_PRIVATE(TerminalTab, terminal_tab, GTK_TYPE_BOX)

/* 标题栏关闭按钮 */
static void
on_title_close_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    TerminalTab *self = TERMINAL_TAB(user_data);
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    if (priv->title_close_cb) {
        priv->title_close_cb(self, priv->title_close_cb_data);
    }
}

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
        g_warning("Search regex error: %s", error->message);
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
        /* 关闭绘图时清空缓冲与已有波形 */
        if (priv->plot_buffer) {
            g_string_truncate(priv->plot_buffer, 0);
        }
        if (priv->plotter) {
            serial_plotter_clear(MY_SERIAL_PLOTTER(priv->plotter));
        }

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
on_encoding_changed(TerminalTab *self)
{
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    guint idx = gtk_drop_down_get_selected(GTK_DROP_DOWN(priv->encoding_combo));
    const char *encodings[] = {"UTF-8", "GBK", "GB2312", "GB18030", "ISO-8859-1"};
    if (idx < G_N_ELEMENTS(encodings)) {
        g_free(priv->encoding);
        priv->encoding = g_strdup(encodings[idx]);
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

static void on_send_clicked(GtkButton *button, gpointer user_data);

/* 定时发送回调 */
static gboolean
on_timer_send(gpointer user_data)
{
    TerminalTab *self = TERMINAL_TAB(user_data);
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    
    /* 如果定时器已被禁用，停止 */
    if (priv->timer_source_id == 0) return G_SOURCE_REMOVE;
    
    on_send_clicked(NULL, user_data);
    return G_SOURCE_CONTINUE;
}

static void
on_timer_toggle_clicked(GtkToggleButton *button, gpointer user_data)
{
    TerminalTab *self = TERMINAL_TAB(user_data);
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    
    if (gtk_toggle_button_get_active(button)) {
        /* 启动定时器 */
        int interval_ms = (int)gtk_spin_button_get_value(GTK_SPIN_BUTTON(priv->timer_spin));
        if (interval_ms < 10) interval_ms = 10;
        priv->timer_source_id = g_timeout_add(interval_ms, on_timer_send, self);
        gtk_button_set_label(GTK_BUTTON(button), _("Stop"));
        gtk_widget_set_sensitive(priv->timer_spin, FALSE);
    } else {
        /* 停止定时器 */
        if (priv->timer_source_id) {
            g_source_remove(priv->timer_source_id);
            priv->timer_source_id = 0;
        }
        gtk_button_set_label(GTK_BUTTON(button), _("Timer"));
        gtk_widget_set_sensitive(priv->timer_spin, TRUE);
    }
}

static void
on_send_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    TerminalTab *self = TERMINAL_TAB(user_data);
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    
    const char *text = gtk_editable_get_text(GTK_EDITABLE(priv->send_entry));
    if (!text || !*text) return;
    
    /* 保存到历史（去重：不与最后一条相同） */
#define MAX_HISTORY 100
    if (priv->history->len == 0 ||
        g_strcmp0(g_ptr_array_index(priv->history, priv->history->len - 1), text) != 0) {
        g_ptr_array_add(priv->history, g_strdup(text));
        if (priv->history->len > MAX_HISTORY)
            g_ptr_array_remove_index(priv->history, 0);
    }
    priv->history_index = -1;
    g_clear_pointer(&priv->history_temp, g_free);
    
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

/* 命令历史键盘导航 (上/下键) */
static gboolean
on_send_entry_key(GtkEventControllerKey *controller G_GNUC_UNUSED,
                  guint keyval,
                  guint keycode G_GNUC_UNUSED,
                  GdkModifierType state G_GNUC_UNUSED,
                  gpointer user_data)
{
    TerminalTab *self = TERMINAL_TAB(user_data);
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    
    if (!priv->history || priv->history->len == 0) return FALSE;
    
    if (keyval == GDK_KEY_Up) {
        /* 第一次按上键时保存当前输入 */
        if (priv->history_index == -1) {
            g_free(priv->history_temp);
            priv->history_temp = g_strdup(
                gtk_editable_get_text(GTK_EDITABLE(priv->send_entry)));
            priv->history_index = (int)priv->history->len - 1;
        } else if (priv->history_index > 0) {
            priv->history_index--;
        }
        gtk_editable_set_text(GTK_EDITABLE(priv->send_entry),
                              g_ptr_array_index(priv->history, priv->history_index));
        /* 光标移到末尾 */
        gtk_editable_set_position(GTK_EDITABLE(priv->send_entry), -1);
        return TRUE;
    } else if (keyval == GDK_KEY_Down) {
        if (priv->history_index == -1) return FALSE;
        
        if (priv->history_index < (int)priv->history->len - 1) {
            priv->history_index++;
            gtk_editable_set_text(GTK_EDITABLE(priv->send_entry),
                                  g_ptr_array_index(priv->history, priv->history_index));
        } else {
            /* 回到最新输入 */
            priv->history_index = -1;
            gtk_editable_set_text(GTK_EDITABLE(priv->send_entry),
                                  priv->history_temp ? priv->history_temp : "");
        }
        gtk_editable_set_position(GTK_EDITABLE(priv->send_entry), -1);
        return TRUE;
    }
    
    return FALSE;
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
    gboolean compact_mode = terminal_tab_should_use_compact_mode();
    priv->logging = TRUE;
    priv->hex_mode = FALSE;
    priv->local_echo = TRUE; /* 默认为 TRUE (适应串口) */
    priv->keyword_buffer = g_string_new("");  /* 初始化关键词检测缓冲区 */
    priv->history = g_ptr_array_new_with_free_func(g_free);
    priv->history_index = -1;
    priv->history_temp = NULL;
    priv->timer_source_id = 0;
    priv->timer_spin = NULL;
    priv->timer_toggle = NULL;
    priv->encoding = g_strdup("UTF-8");
    priv->encoding_combo = NULL;
    priv->rx_bytes = 0;
    priv->tx_bytes = 0;
    priv->compact_mode = compact_mode;
    
    gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_VERTICAL);
    gtk_widget_set_margin_start(GTK_WIDGET(self), compact_mode ? 2 : 4);
    gtk_widget_set_margin_end(GTK_WIDGET(self), compact_mode ? 2 : 4);
    gtk_widget_set_margin_top(GTK_WIDGET(self), compact_mode ? 2 : 4);
    gtk_widget_set_margin_bottom(GTK_WIDGET(self), compact_mode ? 2 : 4);
    gtk_widget_add_css_class(GTK_WIDGET(self), "terminal-tab-root");
    if (compact_mode) {
        gtk_widget_add_css_class(GTK_WIDGET(self), "terminal-tab-compact");
    }

    GtkCssProvider *controls_css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(controls_css,
        ".terminal-tab-root .terminal-title-bar {"
        "    min-height: 28px;"
        "    padding: 2px 6px;"
        "    background-color: alpha(@theme_fg_color, 0.06);"
        "    border-bottom: 1px solid alpha(@theme_fg_color, 0.12);"
        "}"
        ".terminal-tab-root .terminal-title-name {"
        "    font-weight: bold;"
        "    font-size: 0.92em;"
        "}"
        ".terminal-tab-root .terminal-title-status {"
        "    font-size: 0.82em;"
        "}"
        ".terminal-tab-root .terminal-title-connected {"
        "    color: #2ecc71;"
        "}"
        ".terminal-tab-root .terminal-title-disconnected {"
        "    color: #e74c3c;"
        "}"
        ".terminal-tab-root .terminal-tab-toolbar button,"
        ".terminal-tab-root .terminal-tab-toolbar dropdown,"
        ".terminal-tab-root .terminal-tab-toolbar togglebutton,"
        ".terminal-tab-root .terminal-send-box button,"
        ".terminal-tab-root .terminal-send-box spinbutton,"
        ".terminal-tab-root .terminal-send-box checkbutton {"
        "    min-height: 26px;"
        "    padding-top: 1px;"
        "    padding-bottom: 1px;"
        "}"
        ".terminal-tab-root .terminal-send-box entry {"
        "    min-height: 26px;"
        "}"
        ".terminal-tab-root.terminal-tab-compact .terminal-tab-toolbar button,"
        ".terminal-tab-root.terminal-tab-compact .terminal-tab-toolbar dropdown,"
        ".terminal-tab-root.terminal-tab-compact .terminal-tab-toolbar togglebutton {"
        "    min-height: 20px;"
        "    padding-top: 0;"
        "    padding-bottom: 0;"
        "}"
        ".terminal-tab-root.terminal-tab-compact .terminal-send-box button,"
        ".terminal-tab-root.terminal-tab-compact .terminal-send-box spinbutton,"
        ".terminal-tab-root.terminal-tab-compact .terminal-send-box checkbutton,"
        ".terminal-tab-root.terminal-tab-compact .terminal-send-box entry {"
        "    min-height: 24px;"
        "}");
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(),
        GTK_STYLE_PROVIDER(controls_css),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(controls_css);
    
    /* 工具栏 */
    priv->toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_margin_bottom(priv->toolbar, compact_mode ? 2 : 4);
    gtk_widget_add_css_class(priv->toolbar, "terminal-tab-toolbar");
    /* 持有引用：toolbar 不挂到自身，但需与终端同生命周期，
     * 避免终端 dispose 时其子控件已被全局容器销毁 */
    g_object_ref_sink(priv->toolbar);
    
    /* 搜索按钮 - 新增 */
    GtkWidget *search_btn = gtk_button_new_with_label(_("Search"));
    gtk_widget_set_tooltip_text(search_btn, _("Show search bar (Ctrl+F)"));
    g_signal_connect_swapped(search_btn, "clicked", G_CALLBACK(terminal_tab_toggle_search), self);
    gtk_box_append(GTK_BOX(priv->toolbar), search_btn);
    
    priv->hex_toggle = gtk_toggle_button_new_with_label("HEX");
    gtk_widget_set_tooltip_text(priv->hex_toggle, _("HEX display mode"));
    g_signal_connect(priv->hex_toggle, "toggled", G_CALLBACK(on_hex_toggled), self);
    gtk_box_append(GTK_BOX(priv->toolbar), priv->hex_toggle);
    
    priv->plotter_btn = gtk_toggle_button_new_with_label(_("📈 Plot"));
    gtk_widget_set_tooltip_text(priv->plotter_btn, _("Plot live data (CSV format)"));
    g_signal_connect(priv->plotter_btn, "toggled", G_CALLBACK(on_plotter_toggled), self);
    gtk_box_append(GTK_BOX(priv->toolbar), priv->plotter_btn);
    
    priv->clear_btn = gtk_button_new_with_label(_("Clear"));
    g_signal_connect(priv->clear_btn, "clicked", G_CALLBACK(on_clear_clicked), self);
    gtk_box_append(GTK_BOX(priv->toolbar), priv->clear_btn);
    
    priv->log_toggle = gtk_toggle_button_new_with_label(_("Log"));
    gtk_widget_set_tooltip_text(priv->log_toggle, _("Enable or disable logging"));
    g_signal_connect(priv->log_toggle, "toggled", G_CALLBACK(on_log_toggled), self);
    gtk_box_append(GTK_BOX(priv->toolbar), priv->log_toggle);

    /* 编码选择 */
    const char *encodings[] = {"UTF-8", "GBK", "GB2312", "GB18030", "ISO-8859-1", NULL};
    priv->encoding_combo = gtk_drop_down_new_from_strings(encodings);
    gtk_widget_set_tooltip_text(priv->encoding_combo, _("Incoming data encoding"));
    gtk_widget_set_size_request(priv->encoding_combo, compact_mode ? 86 : 96, -1);
    g_signal_connect_swapped(priv->encoding_combo, "notify::selected",
                              G_CALLBACK(on_encoding_changed), self);
    gtk_box_append(GTK_BOX(priv->toolbar), priv->encoding_combo);

    /* 工具栏不再挂载到自身，由窗口全局容器统一挂载当前聚焦终端的工具栏 */
    
    if (compact_mode) {
        /* 低分辨率精简模式：隐藏顶部快捷按钮栏 */
        gtk_widget_set_visible(priv->toolbar, FALSE);
    }
    
    /* 快捷键控制器 (Ctrl+F) */
    GtkShortcutTrigger *trigger = gtk_shortcut_trigger_parse_string("<Control>f");
    GtkShortcutAction *action = gtk_callback_action_new(on_search_shortcut, NULL, NULL);
    GtkShortcut *shortcut = gtk_shortcut_new(trigger, action);
    GtkEventController *shortcut_controller = gtk_shortcut_controller_new();
    gtk_shortcut_controller_add_shortcut(GTK_SHORTCUT_CONTROLLER(shortcut_controller), shortcut);
    gtk_widget_add_controller(GTK_WIDGET(self), shortcut_controller);

    /* 标题栏（平铺模式显示；置于顶部，先于终端内容追加） */
    priv->title_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_add_css_class(priv->title_bar, "terminal-title-bar");
    gtk_widget_set_visible(priv->title_bar, FALSE);

    priv->title_label = gtk_label_new(NULL);
    gtk_label_set_xalign(GTK_LABEL(priv->title_label), 0.0);
    gtk_widget_set_hexpand(priv->title_label, TRUE);
    gtk_widget_add_css_class(priv->title_label, "terminal-title-name");
    gtk_box_append(GTK_BOX(priv->title_bar), priv->title_label);

    priv->title_status_label = gtk_label_new(NULL);
    gtk_widget_add_css_class(priv->title_status_label, "terminal-title-status");
    gtk_box_append(GTK_BOX(priv->title_bar), priv->title_status_label);

    priv->title_close_btn = gtk_button_new_from_icon_name("window-close-symbolic");
    gtk_widget_add_css_class(priv->title_close_btn, "flat");
    gtk_widget_set_tooltip_text(priv->title_close_btn, _("Close terminal"));
    g_signal_connect(priv->title_close_btn, "clicked", G_CALLBACK(on_title_close_clicked), self);
    gtk_box_append(GTK_BOX(priv->title_bar), priv->title_close_btn);

    gtk_box_append(GTK_BOX(self), priv->title_bar);
    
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

    GtkWidget *vte_scroll = gtk_scrolled_window_new();
    gtk_widget_set_hexpand(vte_scroll, TRUE);
    gtk_widget_set_vexpand(vte_scroll, TRUE);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(vte_scroll),
                                    GTK_POLICY_AUTOMATIC,
                                    GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(vte_scroll), priv->vte);
    gtk_stack_add_named(GTK_STACK(priv->stack), vte_scroll, "vte");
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
    gtk_widget_set_tooltip_text(priv->search_prev_btn, _("Previous"));
    g_signal_connect(priv->search_prev_btn, "clicked", G_CALLBACK(on_search_prev), self);
    gtk_box_append(GTK_BOX(search_box), priv->search_prev_btn);
    
    priv->search_next_btn = gtk_button_new_from_icon_name("go-down-symbolic");
    gtk_widget_set_tooltip_text(priv->search_next_btn, _("Next"));
    g_signal_connect(priv->search_next_btn, "clicked", G_CALLBACK(on_search_next), self);
    gtk_box_append(GTK_BOX(search_box), priv->search_next_btn);
    
    gtk_search_bar_set_child(GTK_SEARCH_BAR(priv->search_bar), search_box);
    gtk_search_bar_connect_entry(GTK_SEARCH_BAR(priv->search_bar), GTK_EDITABLE(priv->search_entry));
    gtk_box_append(GTK_BOX(self), priv->search_bar);
    
    priv->search_regex = NULL;

    /* 快速命令栏（不挂到自身，由窗口全局容器挂载，作用于当前聚焦终端） */
    priv->quick_bar = quick_command_bar_new(self);
    g_object_ref_sink(priv->quick_bar);
    priv->tiled_mode = FALSE;

    /* 发送区 */
    priv->send_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *send_box = priv->send_box;
    gtk_widget_set_margin_top(send_box, compact_mode ? 2 : 4);
    gtk_widget_add_css_class(send_box, "terminal-send-box");
    /* 持有引用：send_box 不挂到自身，但需与终端同生命周期 */
    g_object_ref_sink(priv->send_box);
    
    priv->send_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(priv->send_entry), _("Enter data to send... (use Up/Down for history)"));
    gtk_widget_set_hexpand(priv->send_entry, TRUE);
    g_signal_connect(priv->send_entry, "activate", G_CALLBACK(on_entry_activate), self);
    
    /* 绑定上下键历史导航 */
    GtkEventController *key_ctrl = gtk_event_controller_key_new();
    g_signal_connect(key_ctrl, "key-pressed", G_CALLBACK(on_send_entry_key), self);
    gtk_widget_add_controller(priv->send_entry, key_ctrl);
    
    gtk_box_append(GTK_BOX(send_box), priv->send_entry);
    
    priv->send_hex_check = gtk_check_button_new_with_label("HEX");
    gtk_widget_set_tooltip_text(priv->send_hex_check, _("Send as HEX"));
    gtk_box_append(GTK_BOX(send_box), priv->send_hex_check);
    
    priv->send_btn = gtk_button_new_with_label(_("Send"));
    g_signal_connect(priv->send_btn, "clicked", G_CALLBACK(on_send_clicked), self);
    gtk_box_append(GTK_BOX(send_box), priv->send_btn);
    
    /* 定时发送控件 */
    GtkAdjustment *adj = gtk_adjustment_new(1000, 10, 60000, 10, 100, 0);
    priv->timer_spin = gtk_spin_button_new(adj, 1, 0);
    gtk_widget_set_tooltip_text(priv->timer_spin, _("Timer interval (ms)"));
    gtk_widget_set_size_request(priv->timer_spin, compact_mode ? 62 : 70, -1);
    gtk_box_append(GTK_BOX(send_box), priv->timer_spin);
    
    priv->timer_toggle = gtk_toggle_button_new_with_label(_("Timer"));
    gtk_widget_set_tooltip_text(priv->timer_toggle, _("Enable or disable timed sending"));
    g_signal_connect(priv->timer_toggle, "toggled", G_CALLBACK(on_timer_toggle_clicked), self);
    gtk_box_append(GTK_BOX(send_box), priv->timer_toggle);
    
    /* 发送栏不再挂载到自身，由窗口全局容器统一挂载当前聚焦终端的发送栏 */
    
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
    GApplication *app = g_application_get_default();
    if (!app || !MY_TERMINAL_IS_APP(app)) return;
    AppConfig *config = my_terminal_app_get_config(MY_TERMINAL_APP(app));
    if (!config) return;
    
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
        g_debug("Starting automatic log: %s", full_path);
        
        if (priv->log_toggle) {
            g_signal_handlers_block_by_func(priv->log_toggle, on_log_toggled, self);
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(priv->log_toggle), TRUE);
            g_signal_handlers_unblock_by_func(priv->log_toggle, on_log_toggled, self);
        }
    } else {
        g_warning("Unable to create log file: %s", full_path);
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

    /* 释放 toolbar/send_box 引用（它们不挂到自身，由窗口全局挂载） */
    if (priv->toolbar) {
        if (gtk_widget_get_parent(priv->toolbar)) {
            gtk_widget_unparent(priv->toolbar);
        }
        g_object_unref(priv->toolbar);
        priv->toolbar = NULL;
    }
    if (priv->send_box) {
        if (gtk_widget_get_parent(priv->send_box)) {
            gtk_widget_unparent(priv->send_box);
        }
        g_object_unref(priv->send_box);
        priv->send_box = NULL;
    }
    if (priv->quick_bar) {
        if (gtk_widget_get_parent(priv->quick_bar)) {
            gtk_widget_unparent(priv->quick_bar);
        }
        g_object_unref(priv->quick_bar);
        priv->quick_bar = NULL;
    }
    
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
    
    if (priv->history) {
        g_ptr_array_free(priv->history, TRUE);
        priv->history = NULL;
    }
    g_clear_pointer(&priv->history_temp, g_free);
    g_clear_pointer(&priv->encoding, g_free);

    if (priv->timer_source_id) {
        g_source_remove(priv->timer_source_id);
        priv->timer_source_id = 0;
    }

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
        TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
        priv->tx_bytes += len;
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
            g_message("Keyword alert: detected '%s' in [%s]",
                     alert->keyword, conn_id ? conn_id : "Terminal");
            
            /* 记录到警报日志 */
            alert_log_add(conn_id, alert->keyword, NULL);
            
            /* 在应用窗口显示 Toast 通知 */
            {
                GtkRoot *root = gtk_widget_get_root(GTK_WIDGET(self));
                if (root && MY_TERMINAL_IS_WINDOW(root)) {
                    char *toast_msg = g_strdup_printf(_("Keyword alert: detected '%s' in [%s]"),
                                                      alert->keyword, conn_id ? conn_id : _("Terminal"));
                    my_terminal_window_show_toast(MY_TERMINAL_WINDOW(root), toast_msg);
                    g_free(toast_msg);
                }
            }
            
            /* 发送桌面通知 (需要 freedesktop notifications 服务) */
            if (alert->notify) {
                char *title = g_strdup_printf(_("Keyword alert: %s"), alert->keyword);
                char *body = g_strdup_printf(_("Detected in %s"),
                                             conn_id ? conn_id : _("Terminal"));
                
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

    /* 统计接收字节数（使用原始长度） */
    priv->rx_bytes += len;

    /* 自动日志写入 */
    if (priv->log_stream && len > 0) {
        /* 异步写入，不处理错误以提高性能，忽略回调 */
        g_output_stream_write_async(priv->log_stream, data, len, G_PRIORITY_LOW, NULL, NULL, NULL);
    }
    
    /* 示波器数据解析 */
    if (priv->plot_mode && priv->plotter) {
        if (!priv->plot_buffer) priv->plot_buffer = g_string_new("");
        
        g_string_append_len(priv->plot_buffer, (const char *)data, len);
        
        /* 防止无换行的长数据流导致 plot_buffer 无限增长 */
        #define PLOT_BUFFER_MAX_SIZE 65536
        if (priv->plot_buffer->len > PLOT_BUFFER_MAX_SIZE) {
            gsize trim = priv->plot_buffer->len - PLOT_BUFFER_MAX_SIZE;
            g_string_erase(priv->plot_buffer, 0, trim);
        }
        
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

        /* 绘图模式下数据已被示波器消费，不再 feed 给终端/触发关键词告警，
         * 避免 CSV 数据在终端里刷屏。 */
        return;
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
        /* 编码转换：将接收数据从所选编码转为 UTF-8 再显示 */
        guint8 *enc_buf = NULL;
        const guint8 *display_data = data;
        gsize display_len = len;

        if (priv->encoding && g_strcmp0(priv->encoding, "UTF-8") != 0 && len > 0) {
            gsize bytes_read = 0, bytes_written = 0;
            GError *enc_err = NULL;
            char *converted = g_convert_with_fallback((const char *)data, (gssize)len,
                                                      "UTF-8", priv->encoding,
                                                      "?", &bytes_read, &bytes_written, &enc_err);
            if (converted) {
                enc_buf = (guint8 *)converted;
                display_data = enc_buf;
                display_len = bytes_written;
            }
            g_clear_error(&enc_err);
        }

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
            g_message("Detected ZMODEM download request");
            
            /* 临时：通知用户，但还没有完全实现自动接收流程 */
            /* 因为需要获取 save_dir，这需要 UI 交互 */
            /* 可以在这里触发一个 GSignal "download-requested" */
        }

        if (priv->vte && GTK_IS_WIDGET(priv->vte) && VTE_IS_TERMINAL(priv->vte)) {
            vte_terminal_feed(VTE_TERMINAL(priv->vte), (const char *)display_data, display_len);
            g_free(enc_buf);
            return;
        }
#endif
        char *text = g_strndup((const char *)display_data, display_len);
        g_free(enc_buf);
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
        
        gtk_style_context_add_provider_for_display(
                                       gtk_widget_get_display(priv->text_view),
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
        
        gtk_style_context_add_provider_for_display(
                                       gtk_widget_get_display(priv->text_view),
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

/* 工具栏访问 */
GtkWidget *
terminal_tab_get_toolbar(TerminalTab *self)
{
    g_return_val_if_fail(TERMINAL_IS_TAB(self), NULL);
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    return priv->toolbar;
}

/* 发送栏访问 */
GtkWidget *
terminal_tab_get_send_box(TerminalTab *self)
{
    g_return_val_if_fail(TERMINAL_IS_TAB(self), NULL);
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    return priv->send_box;
}

/* 快速命令栏访问（由窗口全局挂载） */
GtkWidget *
terminal_tab_get_quick_bar(TerminalTab *self)
{
    g_return_val_if_fail(TERMINAL_IS_TAB(self), NULL);
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    return priv->quick_bar;
}

/* 平铺模式：显示标题栏（子窗口标题 + 关闭按钮），
 * 同时保留工具按钮行（红框，由窗口全局挂载） */
void
terminal_tab_set_tiled_mode(TerminalTab *self, gboolean tiled)
{
    g_return_if_fail(TERMINAL_IS_TAB(self));
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);

    priv->tiled_mode = tiled;
    /* 标题栏：平铺时显示（子窗口标题 + 关闭按钮） */
    gtk_widget_set_visible(priv->title_bar, tiled);
    /* 工具按钮行：始终显示（平铺/非平铺都保留） */
    if (priv->toolbar) gtk_widget_set_visible(priv->toolbar, TRUE);
    if (priv->send_box) gtk_widget_set_visible(priv->send_box, !tiled);
    terminal_tab_update_title(self);
}

/* 更新标题栏内容（连接名 + 连接状态） */
void
terminal_tab_update_title(TerminalTab *self)
{
    g_return_if_fail(TERMINAL_IS_TAB(self));
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);

    const char *conn_id = priv->connection_id;
    gtk_label_set_text(GTK_LABEL(priv->title_label),
                       conn_id && *conn_id ? conn_id : _("Terminal"));

    gboolean connected = terminal_tab_is_connected(self);
    gtk_label_set_text(GTK_LABEL(priv->title_status_label),
                       connected ? _("● Connected") : _("○ Disconnected"));
    gtk_widget_add_css_class(priv->title_status_label,
                             connected ? "terminal-title-connected"
                                       : "terminal-title-disconnected");
    gtk_widget_remove_css_class(priv->title_status_label,
                             connected ? "terminal-title-disconnected"
                                       : "terminal-title-connected");
}

/* 设置标题栏关闭按钮回调 */
void
terminal_tab_set_title_close_callback(TerminalTab *self,
                                      void (*cb)(TerminalTab *, gpointer),
                                      gpointer user_data)
{
    g_return_if_fail(TERMINAL_IS_TAB(self));
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    priv->title_close_cb = cb;
    priv->title_close_cb_data = user_data;
}

/* 编码设置 */
void
terminal_tab_set_encoding(TerminalTab *self, const char *encoding)
{
    g_return_if_fail(TERMINAL_IS_TAB(self));
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    g_free(priv->encoding);
    priv->encoding = g_strdup(encoding ? encoding : "UTF-8");
}

const char *
terminal_tab_get_encoding(TerminalTab *self)
{
    g_return_val_if_fail(TERMINAL_IS_TAB(self), "UTF-8");
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    return priv->encoding ? priv->encoding : "UTF-8";
}

/* 收发字节统计 */
guint64
terminal_tab_get_rx_bytes(TerminalTab *self)
{
    g_return_val_if_fail(TERMINAL_IS_TAB(self), 0);
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    return priv->rx_bytes;
}

guint64
terminal_tab_get_tx_bytes(TerminalTab *self)
{
    g_return_val_if_fail(TERMINAL_IS_TAB(self), 0);
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    return priv->tx_bytes;
}

void
terminal_tab_reset_bytes(TerminalTab *self)
{
    g_return_if_fail(TERMINAL_IS_TAB(self));
    TerminalTabPrivate *priv = terminal_tab_get_instance_private(self);
    priv->rx_bytes = 0;
    priv->tx_bytes = 0;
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
