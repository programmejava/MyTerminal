/*
 * MyTerminal - 串口终端程序
 * menubar.c - 菜单栏实现
 */

#include "menubar.h"

GMenuModel *
menubar_create_model(void)
{
    GMenu *menubar = g_menu_new();
    
    /* 文件菜单 */
    GMenu *file_menu = g_menu_new();
    
    GMenu *file_section1 = g_menu_new();
    g_menu_append(file_section1, "新建串口连接(_N)", "win.new-serial");
    g_menu_append(file_section1, "连接SSH服务器(_S)", "win.new-ssh");
    g_menu_append(file_section1, "连接网络串口转发", "win.net-serial");
    g_menu_append(file_section1, "启动串口网络转发", "win.start-forward");
    g_menu_append(file_section1, "发送文件(_E)", "win.send-file");
    g_menu_append_section(file_menu, NULL, G_MENU_MODEL(file_section1));
    g_object_unref(file_section1);
    
    GMenu *file_section2 = g_menu_new();
    g_menu_append(file_section2, "退出(_X)", "app.quit");
    g_menu_append_section(file_menu, NULL, G_MENU_MODEL(file_section2));
    g_object_unref(file_section2);
    
    g_menu_append_submenu(menubar, "文件(_F)", G_MENU_MODEL(file_menu));
    g_object_unref(file_menu);
    
    /* 设置菜单 */
    GMenu *settings_menu = g_menu_new();
    g_menu_append(settings_menu, "串口参数模板(_P)", "win.serial-templates");
    g_menu_append(settings_menu, "关键词告警(_K)...", "win.keyword-alerts");
    g_menu_append(settings_menu, "警报记录(_L)...", "win.alert-log");
    
    GMenu *log_section = g_menu_new();
    g_menu_append(log_section, "启用自动日志", "app.toggle-auto-log");
    g_menu_append(log_section, "设置日志路径...", "win.log-settings");
    g_menu_append_section(settings_menu, NULL, G_MENU_MODEL(log_section));
    g_object_unref(log_section);

    g_menu_append(settings_menu, "外观(_A)", "win.settings");
    
    g_menu_append_submenu(menubar, "设置(_S)", G_MENU_MODEL(settings_menu));
    g_object_unref(settings_menu);
    
    /* 视图菜单 (View) */
    GMenu *view_menu = g_menu_new();
    g_menu_append(view_menu, "水平分屏(_H)", "win.split-horizontal");
    g_menu_append(view_menu, "垂直分屏(_V)", "win.split-vertical");
    g_menu_append(view_menu, "取消分屏(_U)", "win.unsplit");
    
    g_menu_append_submenu(menubar, "视图(_V)", G_MENU_MODEL(view_menu));
    g_object_unref(view_menu);
    
    /* 工具菜单 (Tools) */
    GMenu *tools_menu = g_menu_new();
    g_menu_append(tools_menu, "多终端执行(_M)", "win.toggle-multi-exec");
    g_menu_append(tools_menu, "SFTP 文件浏览器(_F)", "win.toggle-sftp");
    g_menu_append(tools_menu, "SSH 端口转发(_P)...", "win.ssh-tunnel");
    
    g_menu_append_submenu(menubar, "工具(_T)", G_MENU_MODEL(tools_menu));
    g_object_unref(tools_menu);
    
    /* 窗口菜单 */
    GMenu *window_menu = g_menu_new();
    g_menu_append(window_menu, "关闭当前标签页", "win.close-tab");
    g_menu_append(window_menu, "下一个标签页", "win.next-tab");
    g_menu_append(window_menu, "上一个标签页", "win.prev-tab");
    
    g_menu_append_submenu(menubar, "窗口(_W)", G_MENU_MODEL(window_menu));
    g_object_unref(window_menu);
    
    /* 帮助菜单 */
    GMenu *help_menu = g_menu_new();
    g_menu_append(help_menu, "关于(_A)", "app.about");
    
    g_menu_append_submenu(menubar, "帮助(_H)", G_MENU_MODEL(help_menu));
    g_object_unref(help_menu);
    
    return G_MENU_MODEL(menubar);
}
