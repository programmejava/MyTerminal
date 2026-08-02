/*
 * MyTerminal - 串口终端程序
 * keyword_dialog.c - 关键词告警配置对话框实现
 */

#include "keyword_dialog.h"
#include "../../config/app_config.h"
#include "../../app/application.h"
#include "../../i18n.h"

typedef struct {
    GtkWidget *list_box;
    GtkWidget *entry;
    GtkWidget *color_btn;
    GtkWidget *notify_check;
    GtkWidget *sound_check;
    GtkWindow *dialog;
} KeywordDialogData;

static void rebuild_list(KeywordDialogData *data);

/* 删除按钮回调 */
static void
on_delete_clicked(GtkButton *btn G_GNUC_UNUSED, gpointer user_data)
{
    GtkWidget *row = GTK_WIDGET(user_data);
    int index = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "index"));
    
    /* Remove from config */
    AppConfig *config = my_terminal_app_get_config(MY_TERMINAL_APP(g_application_get_default()));
    app_config_remove_keyword_alert(config, index);
    app_config_save(config);
    
    /* Find parent listbox/dialog data and rebuild */
    /* Accessing data via row is tricky if not stored. 
       Let's store data pointer in row for easy access or just find parent listbox. */
    GtkWidget *list_box = gtk_widget_get_ancestor(row, GTK_TYPE_LIST_BOX);
    KeywordDialogData *data = g_object_get_data(G_OBJECT(list_box), "dialog_data");
    
    if (data) {
        rebuild_list(data);
    }
}

/* 重建列表 */
static void
rebuild_list(KeywordDialogData *data)
{
    /* 清空 */
    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(data->list_box)) != NULL) {
        gtk_list_box_remove(GTK_LIST_BOX(data->list_box), child);
    }
    
    AppConfig *config = my_terminal_app_get_config(MY_TERMINAL_APP(g_application_get_default()));
    GPtrArray *alerts = app_config_get_keyword_alerts(config);
    
    if (!alerts || alerts->len == 0) {
        GtkWidget *row = gtk_list_box_row_new();
        GtkWidget *label = gtk_label_new(_("No keyword alerts yet"));
        gtk_widget_set_opacity(label, 0.5);
        gtk_widget_set_margin_top(label, 10);
        gtk_widget_set_margin_bottom(label, 10);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
        gtk_list_box_append(GTK_LIST_BOX(data->list_box), row);
        return;
    }
    
    for (guint i = 0; i < alerts->len; i++) {
        KeywordAlert *alert = g_ptr_array_index(alerts, i);
        
        GtkWidget *row = gtk_list_box_row_new();
        g_object_set_data(G_OBJECT(row), "index", GINT_TO_POINTER(i));
        
        GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        gtk_widget_set_margin_start(box, 8);
        gtk_widget_set_margin_end(box, 8);
        gtk_widget_set_margin_top(box, 6);
        gtk_widget_set_margin_bottom(box, 6);
        
        /* 颜色块 */
        GtkWidget *color_swatch = gtk_label_new("  ");
        /* 使用唯一类名限定作用域，避免全局 label 背景被修改 */
        gtk_widget_add_css_class(color_swatch, "keyword-color-swatch");
        GdkRGBA rgba;
        if (gdk_rgba_parse(&rgba, alert->color)) {
            char *css = g_strdup_printf(".keyword-color-swatch { background-color: %s; border-radius: 4px; }", alert->color);
            GtkCssProvider *provider = gtk_css_provider_new();
            gtk_css_provider_load_from_string(provider, css);
            gtk_style_context_add_provider_for_display(
                                           gtk_widget_get_display(color_swatch),
                                           GTK_STYLE_PROVIDER(provider),
                                           GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
            g_free(css);
            g_object_unref(provider);
        }
        gtk_box_append(GTK_BOX(box), color_swatch);
        
        /* 关键词 */
        GtkWidget *label = gtk_label_new(alert->keyword);
        gtk_widget_set_hexpand(label, TRUE);
        gtk_label_set_xalign(GTK_LABEL(label), 0);
        gtk_box_append(GTK_BOX(box), label);
        
        /* 图标 */
        if (alert->notify) {
            gtk_box_append(GTK_BOX(box), gtk_label_new("🔔"));
        }
        if (alert->sound) {
            gtk_box_append(GTK_BOX(box), gtk_label_new("🔊"));
        }
        
        /* 删除按钮 */
        GtkWidget *del_btn = gtk_button_new_from_icon_name("user-trash-symbolic");
        gtk_widget_add_css_class(del_btn, "flat");
        g_signal_connect(del_btn, "clicked", G_CALLBACK(on_delete_clicked), row);
        gtk_box_append(GTK_BOX(box), del_btn);
        
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
        gtk_list_box_append(GTK_LIST_BOX(data->list_box), row);
    }
}

/* 添加按钮回调 */
static void
on_add_clicked(GtkButton *btn G_GNUC_UNUSED, gpointer user_data)
{
    KeywordDialogData *data = (KeywordDialogData *)user_data;
    
    const char *text = gtk_editable_get_text(GTK_EDITABLE(data->entry));
    if (!text || strlen(text) == 0) return;
    
    /* 获取颜色 */
    const GdkRGBA *rgba = gtk_color_dialog_button_get_rgba(GTK_COLOR_DIALOG_BUTTON(data->color_btn));
    char *color_str = gdk_rgba_to_string(rgba);
    
    gboolean notify = gtk_check_button_get_active(GTK_CHECK_BUTTON(data->notify_check));
    gboolean sound = gtk_check_button_get_active(GTK_CHECK_BUTTON(data->sound_check));
    
    AppConfig *config = my_terminal_app_get_config(MY_TERMINAL_APP(g_application_get_default()));
    app_config_add_keyword_alert(config, text, color_str, notify, sound);
    app_config_save(config);
    
    g_free(color_str);
    
    /* 清空输入 */
    gtk_editable_set_text(GTK_EDITABLE(data->entry), "");
    
    rebuild_list(data);
}

void
show_keyword_dialog(GtkWindow *parent)
{
    GtkWidget *dialog = gtk_window_new();
    gtk_window_set_transient_for(GTK_WINDOW(dialog), parent);
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_title(GTK_WINDOW(dialog), _("Keyword Alert Configuration"));
    gtk_window_set_default_size(GTK_WINDOW(dialog), 400, 500);
    
    KeywordDialogData *data = g_new0(KeywordDialogData, 1);
    data->dialog = GTK_WINDOW(dialog);
    g_object_set_data_full(G_OBJECT(dialog), "dialog_data", data, g_free);
    
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_start(vbox, 18);
    gtk_widget_set_margin_end(vbox, 18);
    gtk_widget_set_margin_top(vbox, 18);
    gtk_widget_set_margin_bottom(vbox, 18);
    
    /* 列表区域 */
    GtkWidget *scrolled = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(scrolled, TRUE);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    
    GtkWidget *frame = gtk_frame_new(NULL);
    data->list_box = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(data->list_box), GTK_SELECTION_NONE);
    gtk_list_box_set_show_separators(GTK_LIST_BOX(data->list_box), TRUE);
    
    /* Store data in listbox for delete callback to find it */
    g_object_set_data(G_OBJECT(data->list_box), "dialog_data", data);
    
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), data->list_box);
    gtk_frame_set_child(GTK_FRAME(frame), scrolled);
    gtk_box_append(GTK_BOX(vbox), frame);
    
    /* 添加区域 (底部) */
    GtkWidget *add_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    
    GtkWidget *lbl = gtk_label_new(_("Add a new keyword:"));
    gtk_label_set_xalign(GTK_LABEL(lbl), 0);
    gtk_widget_add_css_class(lbl, "heading");
    gtk_box_append(GTK_BOX(add_box), lbl);
    
    /* 行1: 输入 + 颜色 */
    GtkWidget *row1 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    data->entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(data->entry), _("Enter a keyword (for example: Error, Fail)..."));
    gtk_widget_set_hexpand(data->entry, TRUE);
    
    GtkColorDialog *cd = gtk_color_dialog_new();
    data->color_btn = gtk_color_dialog_button_new(cd);
    GdkRGBA red = {1.0, 0.2, 0.2, 1.0};
    gtk_color_dialog_button_set_rgba(GTK_COLOR_DIALOG_BUTTON(data->color_btn), &red);
    /* Note: GtkColorDialogButton takes ownership of the GtkColorDialog,
       so we should NOT unref it here. It will be freed when the button is destroyed. */
    
    gtk_box_append(GTK_BOX(row1), data->entry);
    gtk_box_append(GTK_BOX(row1), data->color_btn);
    gtk_box_append(GTK_BOX(add_box), row1);
    
    /* 行2: 选项 + 添加按钮 */
    GtkWidget *row2 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    
    data->notify_check = gtk_check_button_new_with_label(_("Desktop notification"));
    gtk_check_button_set_active(GTK_CHECK_BUTTON(data->notify_check), TRUE);
    
    data->sound_check = gtk_check_button_new_with_label(_("Play sound"));
    
    GtkWidget *add_btn = gtk_button_new_with_label(_("Add"));
    gtk_widget_add_css_class(add_btn, "suggested-action");
    g_signal_connect(add_btn, "clicked", G_CALLBACK(on_add_clicked), data);
    
    gtk_box_append(GTK_BOX(row2), data->notify_check);
    gtk_box_append(GTK_BOX(row2), data->sound_check);
    gtk_widget_set_hexpand(row2, TRUE); // Spacer logic
    GtkWidget *spacer = gtk_label_new("");
    gtk_widget_set_hexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(row2), spacer);
    
    gtk_box_append(GTK_BOX(row2), add_btn);
    gtk_box_append(GTK_BOX(add_box), row2);
    
    gtk_box_append(GTK_BOX(vbox), add_box);
    
    gtk_window_set_child(GTK_WINDOW(dialog), vbox);
    
    rebuild_list(data);
    
    gtk_window_present(GTK_WINDOW(dialog));
}
