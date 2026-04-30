/*
 * MyTerminal - 串口终端程序
 * welcome_page.c - 欢迎页面实现
 */

#include "welcome_page.h"

GtkWidget *
welcome_page_new(void)
{
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    gtk_widget_set_halign(page, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(page, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_start(page, 48);
    gtk_widget_set_margin_end(page, 48);
    gtk_widget_set_margin_top(page, 48);
    gtk_widget_set_margin_bottom(page, 48);
    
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
    gtk_image_set_pixel_size(GTK_IMAGE(icon), 96);
    gtk_widget_set_margin_bottom(icon, 24);
    gtk_box_append(GTK_BOX(page), icon);
    
    /* 标题 */
    GtkWidget *title = gtk_label_new("欢迎使用多标签串口终端程序!");
    gtk_widget_add_css_class(title, "welcome-title");
    gtk_box_append(GTK_BOX(page), title);
    
    /* 副标题 */
    GtkWidget *subtitle = gtk_label_new("请从[文件]菜单选择[新建连接]打开一个新的串口终端。");
    gtk_widget_add_css_class(subtitle, "welcome-subtitle");
    gtk_widget_set_margin_top(subtitle, 8);
    gtk_box_append(GTK_BOX(page), subtitle);
    
    /* 分隔线 */
    GtkWidget *separator = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_set_margin_top(separator, 32);
    gtk_widget_set_margin_bottom(separator, 32);
    gtk_widget_set_size_request(separator, 400, -1);
    gtk_box_append(GTK_BOX(page), separator);
    
    /* 快捷操作区 */
    GtkWidget *actions_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    gtk_widget_set_halign(actions_box, GTK_ALIGN_CENTER);
    
    /* 新建串口按钮 */
    GtkWidget *serial_btn = gtk_button_new();
    GtkWidget *serial_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *serial_icon = gtk_image_new_from_icon_name("preferences-other-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(serial_icon), 48);
    GtkWidget *serial_label = gtk_label_new("串口连接");
    gtk_box_append(GTK_BOX(serial_box), serial_icon);
    gtk_box_append(GTK_BOX(serial_box), serial_label);
    gtk_button_set_child(GTK_BUTTON(serial_btn), serial_box);
    gtk_widget_set_size_request(serial_btn, 120, 100);
    gtk_actionable_set_action_name(GTK_ACTIONABLE(serial_btn), "win.new-serial");
    gtk_box_append(GTK_BOX(actions_box), serial_btn);
    
    /* SSH连接按钮 */
    GtkWidget *ssh_btn = gtk_button_new();
    GtkWidget *ssh_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *ssh_icon = gtk_image_new_from_icon_name("network-server-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(ssh_icon), 48);
    GtkWidget *ssh_label = gtk_label_new("SSH连接");
    gtk_box_append(GTK_BOX(ssh_box), ssh_icon);
    gtk_box_append(GTK_BOX(ssh_box), ssh_label);
    gtk_button_set_child(GTK_BUTTON(ssh_btn), ssh_box);
    gtk_widget_set_size_request(ssh_btn, 120, 100);
    gtk_actionable_set_action_name(GTK_ACTIONABLE(ssh_btn), "win.new-ssh");
    gtk_box_append(GTK_BOX(actions_box), ssh_btn);
    
    /* 网络串口按钮 */
    GtkWidget *net_btn = gtk_button_new();
    GtkWidget *net_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *net_icon = gtk_image_new_from_icon_name("network-wired-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(net_icon), 48);
    GtkWidget *net_label = gtk_label_new("网络串口");
    gtk_box_append(GTK_BOX(net_box), net_icon);
    gtk_box_append(GTK_BOX(net_box), net_label);
    gtk_button_set_child(GTK_BUTTON(net_btn), net_box);
    gtk_widget_set_size_request(net_btn, 120, 100);
    gtk_actionable_set_action_name(GTK_ACTIONABLE(net_btn), "win.net-serial");
    gtk_box_append(GTK_BOX(actions_box), net_btn);
    
    gtk_box_append(GTK_BOX(page), actions_box);
    
    /* 提示信息 */
    GtkWidget *tips = gtk_label_new("快捷键: Ctrl+N 新建串口 | Ctrl+Shift+S 新建SSH | Ctrl+W 关闭标签页");
    gtk_widget_add_css_class(tips, "welcome-tips");
    gtk_widget_set_margin_top(tips, 32);
    gtk_box_append(GTK_BOX(page), tips);
    
    return page;
}
