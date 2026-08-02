/*
 * MyTerminal - 串口终端程序
 * menubar.c - 菜单栏实现
 */

#include "menubar.h"
#include "../i18n.h"

GMenuModel *
menubar_create_model(void)
{
    GMenu *menubar = g_menu_new();
    
    /* 文件菜单 */
    GMenu *file_menu = g_menu_new();
    
    GMenu *file_section1 = g_menu_new();
    g_menu_append(file_section1, _("New Serial Connection"), "win.new-serial");
    g_menu_append(file_section1, _("Connect to SSH Server"), "win.new-ssh");
    g_menu_append(file_section1, _("Connect Network Serial Forwarder"), "win.net-serial");
    g_menu_append(file_section1, _("Start Serial Network Forwarding"), "win.start-forward");
    g_menu_append(file_section1, _("Send File"), "win.send-file");
    g_menu_append_section(file_menu, NULL, G_MENU_MODEL(file_section1));
    g_object_unref(file_section1);
    
    GMenu *file_section2 = g_menu_new();
    g_menu_append(file_section2, _("Quit"), "app.quit");
    g_menu_append_section(file_menu, NULL, G_MENU_MODEL(file_section2));
    g_object_unref(file_section2);
    
    g_menu_append_submenu(menubar, _("File"), G_MENU_MODEL(file_menu));
    g_object_unref(file_menu);
    
    /* 设置菜单 */
    GMenu *settings_menu = g_menu_new();
    g_menu_append(settings_menu, _("Serial Parameter Template"), "win.serial-templates");
    g_menu_append(settings_menu, _("Keyword Alerts..."), "win.keyword-alerts");
    g_menu_append(settings_menu, _("Alert Log..."), "win.alert-log");
    
    GMenu *log_section = g_menu_new();
    g_menu_append(log_section, _("Enable Automatic Logging"), "app.toggle-auto-log");
    g_menu_append(log_section, _("Set Log Path..."), "win.log-settings");
    g_menu_append_section(settings_menu, NULL, G_MENU_MODEL(log_section));
    g_object_unref(log_section);

    GMenu *language_menu = g_menu_new();
    GMenuItem *system_item = g_menu_item_new(_("Follow System"), NULL);
    g_menu_item_set_action_and_target(system_item, "app.set-language", "s", "system");
    g_menu_append_item(language_menu, system_item);
    g_object_unref(system_item);

    GMenuItem *english_item = g_menu_item_new(_("English"), NULL);
    g_menu_item_set_action_and_target(english_item, "app.set-language", "s", "en_US");
    g_menu_append_item(language_menu, english_item);
    g_object_unref(english_item);

    GMenuItem *chinese_item = g_menu_item_new(_("Simplified Chinese"), NULL);
    g_menu_item_set_action_and_target(chinese_item, "app.set-language", "s", "zh_CN");
    g_menu_append_item(language_menu, chinese_item);
    g_object_unref(chinese_item);

    GMenuItem *traditional_chinese_item = g_menu_item_new(_("Traditional Chinese"), NULL);
    g_menu_item_set_action_and_target(traditional_chinese_item, "app.set-language", "s", "zh_TW");
    g_menu_append_item(language_menu, traditional_chinese_item);
    g_object_unref(traditional_chinese_item);

    GMenuItem *japanese_item = g_menu_item_new(_("Japanese"), NULL);
    g_menu_item_set_action_and_target(japanese_item, "app.set-language", "s", "ja");
    g_menu_append_item(language_menu, japanese_item);
    g_object_unref(japanese_item);

    g_menu_append_submenu(settings_menu, _("Language"), G_MENU_MODEL(language_menu));
    g_object_unref(language_menu);

    g_menu_append(settings_menu, _("Appearance"), "win.settings");
    
    g_menu_append_submenu(menubar, _("Settings"), G_MENU_MODEL(settings_menu));
    g_object_unref(settings_menu);
    
    /* 视图菜单 (View) */
    GMenu *view_menu = g_menu_new();
    g_menu_append(view_menu, _("Horizontal Split"), "win.split-horizontal");
    g_menu_append(view_menu, _("Vertical Split"), "win.split-vertical");
    g_menu_append(view_menu, _("Remove Split"), "win.unsplit");
    
    /* 网格平铺 */
    GMenu *tile_submenu = g_menu_new();
    g_menu_append(tile_submenu, _("2×2 Grid"), "win.tile-2x2");
    g_menu_append(tile_submenu, _("2×3 Grid"), "win.tile-2x3");
    g_menu_append(tile_submenu, _("3×2 Grid"), "win.tile-3x2");
    g_menu_append(tile_submenu, _("3×3 Grid"), "win.tile-3x3");
    g_menu_append_submenu(view_menu, _("Tile Grid"), G_MENU_MODEL(tile_submenu));
    g_object_unref(tile_submenu);
    
    g_menu_append_submenu(menubar, _("View"), G_MENU_MODEL(view_menu));
    g_object_unref(view_menu);
    
    /* 工具菜单 (Tools) */
    GMenu *tools_menu = g_menu_new();
    g_menu_append(tools_menu, _("Multi-Terminal Execution"), "win.toggle-multi-exec");
    g_menu_append(tools_menu, _("SFTP File Browser"), "win.toggle-sftp");
    g_menu_append(tools_menu, _("SSH Port Forwarding..."), "win.ssh-tunnel");
    
    g_menu_append_submenu(menubar, _("Tools"), G_MENU_MODEL(tools_menu));
    g_object_unref(tools_menu);
    
    /* 窗口菜单 */
    GMenu *window_menu = g_menu_new();
    g_menu_append(window_menu, _("Close Current Tab"), "win.close-tab");
    g_menu_append(window_menu, _("Next Tab"), "win.next-tab");
    g_menu_append(window_menu, _("Previous Tab"), "win.prev-tab");
    
    g_menu_append_submenu(menubar, _("Window"), G_MENU_MODEL(window_menu));
    g_object_unref(window_menu);
    
    /* 帮助菜单 */
    GMenu *help_menu = g_menu_new();
    g_menu_append(help_menu, _("About"), "app.about");
    
    g_menu_append_submenu(menubar, _("Help"), G_MENU_MODEL(help_menu));
    g_object_unref(help_menu);
    
    return G_MENU_MODEL(menubar);
}
