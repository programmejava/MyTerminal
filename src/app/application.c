/*
 * MyTerminal - 串口终端程序
 * application.c - 应用程序类实现
 */

#include "application.h"
#include "window.h"
#include "../i18n.h"
#include "../config/app_config.h"

struct _MyTerminalApp {
    AdwApplication parent_instance;
    
    AppConfig *config;
};

G_DEFINE_TYPE(MyTerminalApp, my_terminal_app, ADW_TYPE_APPLICATION)

static void
apply_language_selection(MyTerminalApp *self, const char *language)
{
    if (!self || !self->config) return;

    app_config_set_ui_language(self->config, language);
    app_config_save(self->config);

    my_terminal_i18n_apply_language(language);

    GtkWindow *window = gtk_application_get_active_window(GTK_APPLICATION(self));
    if (window) {
        MyTerminalWindow *win = MY_TERMINAL_WINDOW(window);
        if (MY_TERMINAL_IS_WINDOW(win)) {
            my_terminal_window_refresh_ui(win);
        }
    }
}

static void
my_terminal_app_activate(GApplication *app)
{
    MyTerminalWindow *window;
    
    window = my_terminal_window_new(MY_TERMINAL_APP(app));
    gtk_window_present(GTK_WINDOW(window));
}

static void
my_terminal_app_startup(GApplication *app)
{
    MyTerminalApp *self = MY_TERMINAL_APP(app);
    
    G_APPLICATION_CLASS(my_terminal_app_parent_class)->startup(app);
    
    /* 加载配置 */
    self->config = app_config_new();
    app_config_load(self->config);

    /* 在创建窗口前应用语言设置 */
    my_terminal_i18n_apply_language(app_config_get_ui_language(self->config));
    
    /* 同步 Action 状态 */
    GAction *al_action = g_action_map_lookup_action(G_ACTION_MAP(app), "toggle-auto-log");
    g_simple_action_set_state(G_SIMPLE_ACTION(al_action), 
                              g_variant_new_boolean(app_config_get_auto_log_enabled(self->config)));
    
    /* 设置快捷键 */
    const char *quit_accels[] = {"<Ctrl>q", NULL};
    const char *new_serial_accels[] = {"<Ctrl>n", NULL};
    const char *new_ssh_accels[] = {"<Ctrl><Shift>s", NULL};
    const char *close_tab_accels[] = {"<Ctrl>w", NULL};
    const char *next_tab_accels[] = {"<Ctrl>Tab", NULL};
    const char *prev_tab_accels[] = {"<Ctrl><Shift>Tab", NULL};
    
    gtk_application_set_accels_for_action(GTK_APPLICATION(app), "app.quit", quit_accels);
    gtk_application_set_accels_for_action(GTK_APPLICATION(app), "win.new-serial", new_serial_accels);
    gtk_application_set_accels_for_action(GTK_APPLICATION(app), "win.new-ssh", new_ssh_accels);
    gtk_application_set_accels_for_action(GTK_APPLICATION(app), "win.close-tab", close_tab_accels);
    gtk_application_set_accels_for_action(GTK_APPLICATION(app), "win.next-tab", next_tab_accels);
    gtk_application_set_accels_for_action(GTK_APPLICATION(app), "win.prev-tab", prev_tab_accels);

    GAction *language_action = g_action_map_lookup_action(G_ACTION_MAP(app), "set-language");
    if (language_action) {
        g_simple_action_set_state(G_SIMPLE_ACTION(language_action),
                                  g_variant_new_string(app_config_get_ui_language(self->config)));
    }
}

static void
my_terminal_app_shutdown(GApplication *app)
{
    MyTerminalApp *self = MY_TERMINAL_APP(app);
    
    /* 保存配置 */
    if (self->config) {
        app_config_save(self->config);
        app_config_free(self->config);
        self->config = NULL;
    }
    
    G_APPLICATION_CLASS(my_terminal_app_parent_class)->shutdown(app);
}

static void
quit_activated(GSimpleAction *action G_GNUC_UNUSED,
               GVariant *parameter G_GNUC_UNUSED,
               gpointer user_data)
{
    GApplication *app = G_APPLICATION(user_data);
    g_application_quit(app);
}

static void
about_activated(GSimpleAction *action G_GNUC_UNUSED,
                GVariant *parameter G_GNUC_UNUSED,
                gpointer user_data)
{
    GtkApplication *app = GTK_APPLICATION(user_data);
    GtkWindow *window = gtk_application_get_active_window(app);
    
    const char *developers[] = {
        "MyTerminal Developers",
        NULL
    };
    
    adw_show_about_window(window,
                          "application-name", _("MyTerminal"),
                          "application-icon", "utilities-terminal",
                          "version", "0.1.0",
                          "copyright", "© 2026",
                          "license-type", GTK_LICENSE_GPL_3_0,
                          "developers", developers,
                          "comments", _("Multi-protocol terminal application with support for serial, SSH, and network serial connections."),
                          NULL);
}

static void
set_language_activated(GSimpleAction *action,
                       GVariant *parameter,
                       gpointer user_data)
{
    MyTerminalApp *self = MY_TERMINAL_APP(user_data);

    if (!parameter) return;

    g_simple_action_set_state(action, parameter);
    apply_language_selection(self, g_variant_get_string(parameter, NULL));
}

static void
toggle_auto_log(GSimpleAction *action,
                GVariant      *value,
                gpointer       user_data)
{
    MyTerminalApp *self = MY_TERMINAL_APP(user_data);
    g_simple_action_set_state(action, value);
    
    gboolean enabled = g_variant_get_boolean(value);
    if (self->config) {
        app_config_set_auto_log_enabled(self->config, enabled);
        app_config_save(self->config);
    }
}

static void
my_terminal_app_init(MyTerminalApp *self)
{
    /* 注册应用级别的动作 */
    static const GActionEntry app_entries[] = {
        {
            .name = "quit",
            .activate = quit_activated,
            .parameter_type = NULL,
            .state = NULL,
            .change_state = NULL,
            .padding = {0, 0, 0},
        },
        {
            .name = "about",
            .activate = about_activated,
            .parameter_type = NULL,
            .state = NULL,
            .change_state = NULL,
            .padding = {0, 0, 0},
        },
        {
            .name = "toggle-auto-log",
            .activate = NULL,
            .parameter_type = NULL,
            .state = "false",
            .change_state = toggle_auto_log,
            .padding = {0, 0, 0},
        },
        {
            .name = "set-language",
            .activate = set_language_activated,
            .parameter_type = "s",
            .state = "'system'",
            .change_state = NULL,
            .padding = {0, 0, 0},
        },
    };
    
    g_action_map_add_action_entries(G_ACTION_MAP(self),
                                    app_entries,
                                    G_N_ELEMENTS(app_entries),
                                    self);
}

static void
my_terminal_app_class_init(MyTerminalAppClass *klass)
{
    GApplicationClass *app_class = G_APPLICATION_CLASS(klass);
    
    app_class->activate = my_terminal_app_activate;
    app_class->startup = my_terminal_app_startup;
    app_class->shutdown = my_terminal_app_shutdown;
}

MyTerminalApp *
my_terminal_app_new(void)
{
    return g_object_new(MY_TERMINAL_TYPE_APP,
                        "application-id", "com.github.myterminal",
                        "flags", G_APPLICATION_DEFAULT_FLAGS,
                        NULL);
}

AppConfig *
my_terminal_app_get_config(MyTerminalApp *self)
{
    return self->config;
}
