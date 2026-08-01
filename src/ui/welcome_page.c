/*
 * MyTerminal - 串口终端程序
 * welcome_page.c - 欢迎页面实现
 */

#include "welcome_page.h"
#include "../i18n.h"

static gboolean
welcome_page_should_use_compact_mode(void)
{
    GdkDisplay *display = gdk_display_get_default();
    if (!display) return FALSE;

    GListModel *monitors = gdk_display_get_monitors(display);
    if (!monitors || g_list_model_get_n_items(monitors) == 0) return FALSE;

    GdkMonitor *monitor = GDK_MONITOR(g_list_model_get_item(monitors, 0));
    if (!GDK_IS_MONITOR(monitor)) return FALSE;

    GdkRectangle geometry;
    gdk_monitor_get_geometry(monitor, &geometry);
    g_object_unref(monitor);

    return geometry.width < 800 || geometry.height < 600;
}

static void
welcome_page_update_label_by_name(GtkWidget *root, const char *name, const char *text)
{
    if (!root || !name || !text) return;

    GtkWidget *child = gtk_widget_get_first_child(root);
    while (child) {
        if (g_strcmp0(gtk_widget_get_name(child), name) == 0 && GTK_IS_LABEL(child)) {
            gtk_label_set_text(GTK_LABEL(child), text);
            return;
        }

        welcome_page_update_label_by_name(child, name, text);
        child = gtk_widget_get_next_sibling(child);
    }
}

GtkWidget *
welcome_page_new(void)
{
    gboolean compact_mode = welcome_page_should_use_compact_mode();

    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, compact_mode ? 8 : 16);
    gtk_widget_set_halign(page, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(page, compact_mode ? GTK_ALIGN_START : GTK_ALIGN_CENTER);
    gtk_widget_set_margin_start(page, compact_mode ? 10 : 20);
    gtk_widget_set_margin_end(page, compact_mode ? 10 : 20);
    gtk_widget_set_margin_top(page, compact_mode ? 10 : 20);
    gtk_widget_set_margin_bottom(page, compact_mode ? 10 : 20);
    
    /* 添加CSS样式 - 使用硬编码颜色确保AppImage兼容性 */
    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_string(provider,
        ".welcome-title {"
        "    font-size: 1.5em;"
        "    font-weight: bold;"
        "    color: #e95420;"  /* Ubuntu Orange / Accent color */
        "}"
        ".welcome-subtitle {"
        "    font-size: 1.1em;"
        "    color: #333333;"  /* Dark gray for readability */
        "}"
        ".welcome-tips {"
        "    color: #666666;"  /* Medium gray */
        "}");
    
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
    
    /* Logo / 图标 */
    GtkWidget *icon = gtk_image_new_from_icon_name("utilities-terminal");
    gtk_image_set_pixel_size(GTK_IMAGE(icon), compact_mode ? 40 : 64);
    gtk_widget_set_margin_bottom(icon, compact_mode ? 6 : 12);
    gtk_box_append(GTK_BOX(page), icon);
    
    /* 标题 */
    GtkWidget *title = gtk_label_new(_("Welcome to MyTerminal"));
    gtk_widget_set_name(title, "welcome-title-label");
    gtk_widget_add_css_class(title, "welcome-title");
    gtk_box_append(GTK_BOX(page), title);
    
    /* 副标题 */
    GtkWidget *subtitle = gtk_label_new(_("Open the File menu and create a new connection to start a terminal session."));
    gtk_widget_set_name(subtitle, "welcome-subtitle-label");
    gtk_widget_add_css_class(subtitle, "welcome-subtitle");
    gtk_label_set_wrap(GTK_LABEL(subtitle), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(subtitle), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(subtitle), 56);
    gtk_widget_set_halign(subtitle, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(subtitle, compact_mode ? 4 : 8);
    gtk_box_append(GTK_BOX(page), subtitle);
    
    /* 分隔线 */
    GtkWidget *separator = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_set_margin_top(separator, compact_mode ? 8 : 20);
    gtk_widget_set_margin_bottom(separator, compact_mode ? 8 : 20);
    gtk_widget_set_hexpand(separator, TRUE);
    gtk_widget_set_visible(separator, !compact_mode);
    gtk_box_append(GTK_BOX(page), separator);
    
    /* 快捷操作区 */
    GtkWidget *actions_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    gtk_widget_set_halign(actions_box, GTK_ALIGN_CENTER);
    
    /* 新建串口按钮 */
    GtkWidget *serial_btn = gtk_button_new();
    GtkWidget *serial_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *serial_icon = gtk_image_new_from_icon_name("preferences-other-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(serial_icon), compact_mode ? 28 : 48);
    GtkWidget *serial_label = gtk_label_new(_("Serial"));
    gtk_widget_set_name(serial_label, "welcome-serial-label");
    gtk_box_append(GTK_BOX(serial_box), serial_icon);
    gtk_box_append(GTK_BOX(serial_box), serial_label);
    gtk_button_set_child(GTK_BUTTON(serial_btn), serial_box);
    gtk_actionable_set_action_name(GTK_ACTIONABLE(serial_btn), "win.new-serial");
    gtk_box_append(GTK_BOX(actions_box), serial_btn);
    
    /* SSH连接按钮 */
    GtkWidget *ssh_btn = gtk_button_new();
    GtkWidget *ssh_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *ssh_icon = gtk_image_new_from_icon_name("network-server-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(ssh_icon), compact_mode ? 28 : 48);
    GtkWidget *ssh_label = gtk_label_new(_("SSH"));
    gtk_widget_set_name(ssh_label, "welcome-ssh-label");
    gtk_box_append(GTK_BOX(ssh_box), ssh_icon);
    gtk_box_append(GTK_BOX(ssh_box), ssh_label);
    gtk_button_set_child(GTK_BUTTON(ssh_btn), ssh_box);
    gtk_actionable_set_action_name(GTK_ACTIONABLE(ssh_btn), "win.new-ssh");
    gtk_box_append(GTK_BOX(actions_box), ssh_btn);
    
    /* 网络串口按钮 */
    GtkWidget *net_btn = gtk_button_new();
    GtkWidget *net_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *net_icon = gtk_image_new_from_icon_name("network-wired-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(net_icon), compact_mode ? 28 : 48);
    GtkWidget *net_label = gtk_label_new(_("Network Serial"));
    gtk_widget_set_name(net_label, "welcome-net-label");
    gtk_box_append(GTK_BOX(net_box), net_icon);
    gtk_box_append(GTK_BOX(net_box), net_label);
    gtk_button_set_child(GTK_BUTTON(net_btn), net_box);
    gtk_actionable_set_action_name(GTK_ACTIONABLE(net_btn), "win.net-serial");
    gtk_box_append(GTK_BOX(actions_box), net_btn);
    
    gtk_box_append(GTK_BOX(page), actions_box);
    
    /* 提示信息 */
    GtkWidget *tips = gtk_label_new(_("Shortcuts: Ctrl+N for serial, Ctrl+Shift+S for SSH, Ctrl+W to close the current tab"));
    gtk_widget_set_name(tips, "welcome-tips-label");
    gtk_widget_add_css_class(tips, "welcome-tips");
    gtk_label_set_wrap(GTK_LABEL(tips), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(tips), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(tips), 60);
    gtk_widget_set_halign(tips, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(tips, compact_mode ? 8 : 20);
    gtk_widget_set_visible(tips, !compact_mode);
    gtk_box_append(GTK_BOX(page), tips);

    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), FALSE);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 1);
    gtk_widget_set_hexpand(scroll, TRUE);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), page);

    g_object_set_data(G_OBJECT(page), "myterminal-welcome-page", GINT_TO_POINTER(1));
    g_object_set_data(G_OBJECT(scroll), "myterminal-welcome-page", GINT_TO_POINTER(1));

    return scroll;
}

void
welcome_page_refresh_ui(GtkWidget *page)
{
    if (!page) return;

    welcome_page_update_label_by_name(page, "welcome-title-label", _("Welcome to MyTerminal"));
    welcome_page_update_label_by_name(page, "welcome-subtitle-label", _("Open the File menu and create a new connection to start a terminal session."));
    welcome_page_update_label_by_name(page, "welcome-serial-label", _("Serial"));
    welcome_page_update_label_by_name(page, "welcome-ssh-label", _("SSH"));
    welcome_page_update_label_by_name(page, "welcome-net-label", _("Network Serial"));
    welcome_page_update_label_by_name(page, "welcome-tips-label", _("Shortcuts: Ctrl+N for serial, Ctrl+Shift+S for SSH, Ctrl+W to close the current tab"));
}
