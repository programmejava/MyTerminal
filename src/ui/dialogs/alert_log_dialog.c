/*
 * MyTerminal - 串口终端程序
 * alert_log_dialog.c - 警报日志对话框实现
 */

#include "alert_log_dialog.h"
#include <adwaita.h>
#include "../../i18n.h"

/* 全局警报日志存储 */
static GPtrArray *alert_entries = NULL;
#define MAX_ALERT_ENTRIES 200  /* 最多保存200条记录 */

/* 释放单条警报记录 */
static void
alert_log_entry_free(AlertLogEntry *entry)
{
    if (entry) {
        g_free(entry->timestamp);
        g_free(entry->connection);
        g_free(entry->keyword);
        g_free(entry->context);
        g_free(entry);
    }
}

void
alert_log_init(void)
{
    if (!alert_entries) {
        alert_entries = g_ptr_array_new_with_free_func((GDestroyNotify)alert_log_entry_free);
    }
}

void
alert_log_cleanup(void)
{
    if (alert_entries) {
        g_ptr_array_free(alert_entries, TRUE);
        alert_entries = NULL;
    }
}

void
alert_log_add(const char *connection, const char *keyword, const char *context)
{
    if (!alert_entries) {
        alert_log_init();
    }
    
    /* 限制记录数量 */
    while (alert_entries->len >= MAX_ALERT_ENTRIES) {
        g_ptr_array_remove_index(alert_entries, 0);  /* 移除最旧的 */
    }
    
    AlertLogEntry *entry = g_new0(AlertLogEntry, 1);
    
    /* 生成时间戳 */
    GDateTime *now = g_date_time_new_now_local();
    entry->timestamp = g_date_time_format(now, "%Y-%m-%d %H:%M:%S");
    g_date_time_unref(now);
    
    entry->connection = g_strdup(connection ? connection : _("Unknown"));
    entry->keyword = g_strdup(keyword ? keyword : "");
    entry->context = g_strdup(context ? context : "");
    
    g_ptr_array_add(alert_entries, entry);
}

GPtrArray *
alert_log_get_entries(void)
{
    return alert_entries;
}

void
alert_log_clear(void)
{
    if (alert_entries) {
        g_ptr_array_set_size(alert_entries, 0);
    }
}

/* 重建列表 */
static void
rebuild_log_list(GtkListBox *list_box)
{
    /* 清空现有内容 */
    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(GTK_WIDGET(list_box))) != NULL) {
        gtk_list_box_remove(list_box, child);
    }
    
    GPtrArray *entries = alert_log_get_entries();
    if (!entries || entries->len == 0) {
        GtkWidget *row = gtk_list_box_row_new();
        GtkWidget *label = gtk_label_new(_("No alert history yet"));
        gtk_widget_set_opacity(label, 0.5);
        gtk_widget_set_margin_top(label, 20);
        gtk_widget_set_margin_bottom(label, 20);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
        gtk_list_box_append(list_box, row);
        return;
    }
    
    /* 倒序显示（最新的在前面） */
    for (gint i = entries->len - 1; i >= 0; i--) {
        AlertLogEntry *entry = g_ptr_array_index(entries, i);
        
        GtkWidget *row = gtk_list_box_row_new();
        
        GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        gtk_widget_set_margin_start(box, 8);
        gtk_widget_set_margin_end(box, 8);
        gtk_widget_set_margin_top(box, 6);
        gtk_widget_set_margin_bottom(box, 6);
        
        /* 第一行：时间戳 + 关键词 */
        GtkWidget *top_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        
        GtkWidget *time_label = gtk_label_new(entry->timestamp);
        gtk_widget_add_css_class(time_label, "dim-label");
        gtk_label_set_xalign(GTK_LABEL(time_label), 0);
        gtk_box_append(GTK_BOX(top_box), time_label);
        
        char *keyword_text = g_strdup_printf("🔔 %s", entry->keyword);
        GtkWidget *keyword_label = gtk_label_new(keyword_text);
        gtk_widget_add_css_class(keyword_label, "accent");
        gtk_widget_set_hexpand(keyword_label, TRUE);
        gtk_label_set_xalign(GTK_LABEL(keyword_label), 1);
        gtk_box_append(GTK_BOX(top_box), keyword_label);
        g_free(keyword_text);
        
        gtk_box_append(GTK_BOX(box), top_box);
        
        /* 第二行：连接名称 */
        GtkWidget *conn_label = gtk_label_new(entry->connection);
        gtk_label_set_xalign(GTK_LABEL(conn_label), 0);
        gtk_label_set_ellipsize(GTK_LABEL(conn_label), PANGO_ELLIPSIZE_END);
        gtk_box_append(GTK_BOX(box), conn_label);
        
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
        gtk_list_box_append(list_box, row);
    }
}

/* 清空按钮回调 */
static void
on_clear_clicked(GtkButton *btn G_GNUC_UNUSED, gpointer user_data)
{
    GtkListBox *list_box = GTK_LIST_BOX(user_data);
    alert_log_clear();
    rebuild_log_list(list_box);
}

void
show_alert_log_dialog(GtkWindow *parent)
{
    GtkWidget *dialog = gtk_window_new();
    gtk_window_set_transient_for(GTK_WINDOW(dialog), parent);
    gtk_window_set_modal(GTK_WINDOW(dialog), FALSE);  /* 非模态 */
    gtk_window_set_title(GTK_WINDOW(dialog), _("Keyword Alert History"));
    gtk_window_set_default_size(GTK_WINDOW(dialog), 450, 500);
    
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(vbox, 12);
    gtk_widget_set_margin_end(vbox, 12);
    gtk_widget_set_margin_top(vbox, 12);
    gtk_widget_set_margin_bottom(vbox, 12);
    
    /* 标题栏 */
    GtkWidget *header_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    
    GPtrArray *entries = alert_log_get_entries();
    char *count_text = g_strdup_printf(_("%d entries"), entries ? entries->len : 0);
    GtkWidget *count_label = gtk_label_new(count_text);
    gtk_widget_set_hexpand(count_label, TRUE);
    gtk_label_set_xalign(GTK_LABEL(count_label), 0);
    gtk_box_append(GTK_BOX(header_box), count_label);
    g_free(count_text);
    
    gtk_box_append(GTK_BOX(vbox), header_box);
    
    /* 列表区域 */
    GtkWidget *scrolled = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(scrolled, TRUE);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled), 
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    
    GtkWidget *frame = gtk_frame_new(NULL);
    GtkWidget *list_box = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list_box), GTK_SELECTION_NONE);
    gtk_list_box_set_show_separators(GTK_LIST_BOX(list_box), TRUE);
    
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), list_box);
    gtk_frame_set_child(GTK_FRAME(frame), scrolled);
    gtk_box_append(GTK_BOX(vbox), frame);
    
    /* 底部按钮 */
    GtkWidget *btn_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(btn_box, GTK_ALIGN_END);
    
    GtkWidget *clear_btn = gtk_button_new_with_label(_("Clear History"));
    gtk_widget_add_css_class(clear_btn, "destructive-action");
    g_signal_connect(clear_btn, "clicked", G_CALLBACK(on_clear_clicked), list_box);
    gtk_box_append(GTK_BOX(btn_box), clear_btn);
    
    GtkWidget *close_btn = gtk_button_new_with_label(_("Close"));
    g_signal_connect_swapped(close_btn, "clicked", G_CALLBACK(gtk_window_destroy), dialog);
    gtk_box_append(GTK_BOX(btn_box), close_btn);
    
    gtk_box_append(GTK_BOX(vbox), btn_box);
    
    gtk_window_set_child(GTK_WINDOW(dialog), vbox);
    
    rebuild_log_list(GTK_LIST_BOX(list_box));
    
    gtk_window_present(GTK_WINDOW(dialog));
}
