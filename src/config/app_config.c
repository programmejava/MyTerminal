/*
 * MyTerminal - 串口终端程序
 * app_config.c - 应用配置实现
 */

#include "app_config.h"
#include "../i18n.h"
#include <json-glib/json-glib.h>
#include <string.h>
#include <sys/stat.h>
#include <errno.h>

struct _AppConfig {
    char *config_path;
    char *ui_language;
    
    /* 串口模板 */
    SerialTemplate serial_template;
    
    /* 外观 - 基础 (默认值) */
    char *font;
    char *theme;
    double opacity;
    int scrollback_lines;
    
    /* 外观 - 颜色 (默认值) */
    char *bg_color;
    char *fg_color;
    char *cursor_color;
    char *selection_color;
    
    /* 外观 - 光标 (默认值) */
    int cursor_shape;
    gboolean cursor_blink;
    
    /* 外观 - 终端尺寸 */
    int terminal_rows;
    int terminal_cols;
    
    /* 日志 */
    char *log_dir;
    gboolean auto_log;
    
    /* 每个连接的终端外观配置 (connection_id -> TerminalAppearance*) */
    GHashTable *terminal_appearances;
    
    /* 快速命令列表 */
    GPtrArray *quick_commands;
    
    /* 保存的会话列表 */
    GPtrArray *saved_sessions;
    
    /* 关键字告警列表 */
    GPtrArray *keyword_alerts;
};

static void
sanitize_serial_template(SerialTemplate *tmpl)
{
    if (!tmpl) return;

    if (tmpl->baud_rate <= 0) tmpl->baud_rate = 115200;
    /* 数据位默认 8（8N1），避免初次运行时出现乱码 */
    if (tmpl->data_bits < 5 || tmpl->data_bits > 8) tmpl->data_bits = 8;
    tmpl->parity = CLAMP(tmpl->parity, 0, 4);
    tmpl->stop_bits = (tmpl->stop_bits == 2) ? 2 : 1;
    tmpl->flow_control = CLAMP(tmpl->flow_control, 0, 2);
    tmpl->read_buffer = MAX(tmpl->read_buffer, 256);
    tmpl->write_buffer = MAX(tmpl->write_buffer, 256);
    tmpl->read_timeout = MAX(tmpl->read_timeout, 0);
    tmpl->write_timeout = MAX(tmpl->write_timeout, 0);

    if (!tmpl->encoding || tmpl->encoding[0] == '\0') {
        g_free(tmpl->encoding);
        tmpl->encoding = g_strdup("UTF-8");
    }
}

static char *
get_config_path(void)
{
    const char *config_dir = g_get_user_config_dir();
    char *app_dir = g_build_filename(config_dir, "myterminal", NULL);
    g_mkdir_with_parents(app_dir, 0755);
    
    char *path = g_build_filename(app_dir, "settings.json", NULL);
    g_free(app_dir);
    return path;
}

static void
sanitize_ui_language(AppConfig *config)
{
    if (!config) return;

    if (!config->ui_language || config->ui_language[0] == '\0') {
        g_clear_pointer(&config->ui_language, g_free);
        config->ui_language = g_strdup("system");
    }
}

AppConfig *
app_config_new(void)
{
    AppConfig *config = g_new0(AppConfig, 1);
    config->config_path = get_config_path();
    config->ui_language = g_strdup("system");
    
    /* 串口默认参数模板：115200 8N1（初次运行、未手动配置时使用） */
    config->serial_template.baud_rate = 115200;
    config->serial_template.data_bits = 8;
    config->serial_template.parity = 0;         /* None */
    config->serial_template.stop_bits = 1;
    config->serial_template.flow_control = 0;   /* None */
    config->serial_template.encoding = g_strdup("UTF-8");
    config->serial_template.enable_dtr = TRUE;
    config->serial_template.enable_rts = TRUE;
    config->serial_template.read_buffer = 4096;
    config->serial_template.write_buffer = 4096;
    config->serial_template.read_timeout = 500;
    config->serial_template.write_timeout = 500;
    sanitize_serial_template(&config->serial_template);
    
    /* 外观默认值 */
    config->font = g_strdup("Monospace 12");
    config->theme = g_strdup("Solarized Dark");
    config->opacity = 1.0;
    config->scrollback_lines = 10000;
    
    /* 颜色默认值 (Solarized Dark) */
    config->bg_color = g_strdup("#002B36");
    config->fg_color = g_strdup("#839496");
    config->cursor_color = g_strdup("#93A1A1");
    config->selection_color = g_strdup("#073642");
    
    /* 光标默认值 */
    config->cursor_shape = 0; /* block */
    config->cursor_blink = TRUE;
    
    /* 终端尺寸默认值 */
    config->terminal_rows = 24;
    config->terminal_cols = 80;
    
    /* 日志默认值 */
    config->log_dir = g_build_filename(g_get_home_dir(), "myterminal_logs", NULL);
    config->auto_log = FALSE;
    
    /* 终端外观配置哈希表 */
    config->terminal_appearances = g_hash_table_new_full(
        g_str_hash, g_str_equal, g_free, (GDestroyNotify)terminal_appearance_free);
    
    /* 快速命令列表 */
    config->quick_commands = g_ptr_array_new_with_free_func((GDestroyNotify)quick_command_free);
    
    /* 保存的会话列表 */
    config->saved_sessions = g_ptr_array_new_with_free_func((GDestroyNotify)saved_session_free);
    
    /* 关键字告警列表 */
    config->keyword_alerts = g_ptr_array_new_with_free_func((GDestroyNotify)keyword_alert_free);
    
    return config;
}

void
app_config_free(AppConfig *config)
{
    if (config) {
        g_free(config->config_path);
        g_free(config->ui_language);
        g_free(config->serial_template.encoding);
        g_free(config->font);
        g_free(config->theme);
        g_free(config->bg_color);
        g_free(config->fg_color);
        g_free(config->cursor_color);
        g_free(config->selection_color);
        g_free(config->log_dir);
        if (config->terminal_appearances) {
            g_hash_table_destroy(config->terminal_appearances);
        }
        if (config->quick_commands) {
            g_ptr_array_free(config->quick_commands, TRUE);
        }
        if (config->saved_sessions) {
            g_ptr_array_free(config->saved_sessions, TRUE);
        }
        if (config->keyword_alerts) {
            g_ptr_array_free(config->keyword_alerts, TRUE);
        }
        g_free(config);
    }
}

gboolean
app_config_load(AppConfig *config)
{
    if (!config || !config->config_path) return FALSE;
    
    if (!g_file_test(config->config_path, G_FILE_TEST_EXISTS)) {
        return TRUE; /* 使用默认值 */
    }

    /* 加载时立即收紧权限，保护可能已存在的敏感配置 */
    if (chmod(config->config_path, 0600) != 0) {
        g_warning("Failed to set config file permissions: %s", g_strerror(errno));
    }
    
    JsonParser *parser = json_parser_new();
    GError *error = NULL;
    
    if (!json_parser_load_from_file(parser, config->config_path, &error)) {
        g_warning("Failed to load configuration: %s", error->message);
        g_error_free(error);
        g_object_unref(parser);
        return FALSE;
    }
    
    JsonNode *root = json_parser_get_root(parser);
    if (!JSON_NODE_HOLDS_OBJECT(root)) {
        g_object_unref(parser);
        return FALSE;
    }
    
    JsonObject *obj = json_node_get_object(root);

    if (json_object_has_member(obj, "ui")) {
        JsonObject *ui = json_object_get_object_member(obj, "ui");

        if (json_object_has_member(ui, "language")) {
            g_free(config->ui_language);
            config->ui_language = g_strdup(json_object_get_string_member(ui, "language"));
            sanitize_ui_language(config);
        }
    }
    
    /* 读取串口模板 */
    if (json_object_has_member(obj, "serial_template")) {
        JsonObject *tmpl = json_object_get_object_member(obj, "serial_template");
        
        if (json_object_has_member(tmpl, "baud_rate"))
            config->serial_template.baud_rate = json_object_get_int_member(tmpl, "baud_rate");
        if (json_object_has_member(tmpl, "data_bits"))
            config->serial_template.data_bits = json_object_get_int_member(tmpl, "data_bits");
        if (json_object_has_member(tmpl, "parity"))
            config->serial_template.parity = json_object_get_int_member(tmpl, "parity");
        if (json_object_has_member(tmpl, "stop_bits"))
            config->serial_template.stop_bits = json_object_get_int_member(tmpl, "stop_bits");
        if (json_object_has_member(tmpl, "flow_control"))
            config->serial_template.flow_control = json_object_get_int_member(tmpl, "flow_control");
        if (json_object_has_member(tmpl, "encoding")) {
            g_free(config->serial_template.encoding);
            config->serial_template.encoding = g_strdup(json_object_get_string_member(tmpl, "encoding"));
        }
        if (json_object_has_member(tmpl, "enable_dtr"))
            config->serial_template.enable_dtr = json_object_get_boolean_member(tmpl, "enable_dtr");
        if (json_object_has_member(tmpl, "enable_rts"))
            config->serial_template.enable_rts = json_object_get_boolean_member(tmpl, "enable_rts");
        if (json_object_has_member(tmpl, "read_buffer"))
            config->serial_template.read_buffer = json_object_get_int_member(tmpl, "read_buffer");
        if (json_object_has_member(tmpl, "write_buffer"))
            config->serial_template.write_buffer = json_object_get_int_member(tmpl, "write_buffer");
        if (json_object_has_member(tmpl, "read_timeout"))
            config->serial_template.read_timeout = json_object_get_int_member(tmpl, "read_timeout");
        if (json_object_has_member(tmpl, "write_timeout"))
            config->serial_template.write_timeout = json_object_get_int_member(tmpl, "write_timeout");
        sanitize_serial_template(&config->serial_template);
    }
    
    /* 读取外观设置 */
    if (json_object_has_member(obj, "appearance")) {
        JsonObject *appearance = json_object_get_object_member(obj, "appearance");
        
        if (json_object_has_member(appearance, "font")) {
            g_free(config->font);
            config->font = g_strdup(json_object_get_string_member(appearance, "font"));
        }
        if (json_object_has_member(appearance, "theme")) {
            g_free(config->theme);
            config->theme = g_strdup(json_object_get_string_member(appearance, "theme"));
        }
        if (json_object_has_member(appearance, "opacity"))
            config->opacity = json_object_get_double_member(appearance, "opacity");
        if (json_object_has_member(appearance, "scrollback_lines"))
            config->scrollback_lines = json_object_get_int_member(appearance, "scrollback_lines");
        
        /* 颜色 */
        if (json_object_has_member(appearance, "bg_color")) {
            g_free(config->bg_color);
            config->bg_color = g_strdup(json_object_get_string_member(appearance, "bg_color"));
        }
        if (json_object_has_member(appearance, "fg_color")) {
            g_free(config->fg_color);
            config->fg_color = g_strdup(json_object_get_string_member(appearance, "fg_color"));
        }
        if (json_object_has_member(appearance, "cursor_color")) {
            g_free(config->cursor_color);
            config->cursor_color = g_strdup(json_object_get_string_member(appearance, "cursor_color"));
        }
        if (json_object_has_member(appearance, "selection_color")) {
            g_free(config->selection_color);
            config->selection_color = g_strdup(json_object_get_string_member(appearance, "selection_color"));
        }
        
        /* 光标 */
        if (json_object_has_member(appearance, "cursor_shape"))
            config->cursor_shape = json_object_get_int_member(appearance, "cursor_shape");
        if (json_object_has_member(appearance, "cursor_blink"))
            config->cursor_blink = json_object_get_boolean_member(appearance, "cursor_blink");
            
        /* 终端尺寸 */
        if (json_object_has_member(appearance, "terminal_rows"))
            config->terminal_rows = json_object_get_int_member(appearance, "terminal_rows");
        if (json_object_has_member(appearance, "terminal_cols"))
            config->terminal_cols = json_object_get_int_member(appearance, "terminal_cols");
    }
    
    /* 读取日志设置 */
    if (json_object_has_member(obj, "logging")) {
        JsonObject *logging = json_object_get_object_member(obj, "logging");
        
        if (json_object_has_member(logging, "auto_log"))
            config->auto_log = json_object_get_boolean_member(logging, "auto_log");
        if (json_object_has_member(logging, "log_dir")) {
            g_free(config->log_dir);
            config->log_dir = g_strdup(json_object_get_string_member(logging, "log_dir"));
        }
    }
    
    /* 读取日志设置 */
    if (json_object_has_member(obj, "logging")) {
        JsonObject *logging = json_object_get_object_member(obj, "logging");
        
        if (json_object_has_member(logging, "log_dir")) {
            g_free(config->log_dir);
            config->log_dir = g_strdup(json_object_get_string_member(logging, "log_dir"));
        }
        if (json_object_has_member(logging, "auto_log"))
            config->auto_log = json_object_get_boolean_member(logging, "auto_log");
    }
    
    /* 读取终端外观配置 */
    if (json_object_has_member(obj, "terminal_appearances")) {
        JsonObject *appearances = json_object_get_object_member(obj, "terminal_appearances");
        GList *members = json_object_get_members(appearances);
        
        for (GList *l = members; l != NULL; l = l->next) {
            const char *conn_id = (const char *)l->data;
            JsonObject *app_obj = json_object_get_object_member(appearances, conn_id);
            
            TerminalAppearance *a = terminal_appearance_new();
            
            if (json_object_has_member(app_obj, "bg_color")) {
                g_free(a->bg_color);
                a->bg_color = g_strdup(json_object_get_string_member(app_obj, "bg_color"));
            }
            if (json_object_has_member(app_obj, "fg_color")) {
                g_free(a->fg_color);
                a->fg_color = g_strdup(json_object_get_string_member(app_obj, "fg_color"));
            }
            if (json_object_has_member(app_obj, "cursor_color")) {
                g_free(a->cursor_color);
                a->cursor_color = g_strdup(json_object_get_string_member(app_obj, "cursor_color"));
            }
            if (json_object_has_member(app_obj, "selection_color")) {
                g_free(a->selection_color);
                a->selection_color = g_strdup(json_object_get_string_member(app_obj, "selection_color"));
            }
            if (json_object_has_member(app_obj, "font")) {
                g_free(a->font);
                a->font = g_strdup(json_object_get_string_member(app_obj, "font"));
            }
            if (json_object_has_member(app_obj, "cursor_shape"))
                a->cursor_shape = json_object_get_int_member(app_obj, "cursor_shape");
            if (json_object_has_member(app_obj, "cursor_blink"))
                a->cursor_blink = json_object_get_boolean_member(app_obj, "cursor_blink");
            
            g_hash_table_replace(config->terminal_appearances, g_strdup(conn_id), a);
        }
        
        g_list_free(members);
    }
    
    /* 读取快速命令 */
    if (json_object_has_member(obj, "quick_commands")) {
        JsonArray *cmds = json_object_get_array_member(obj, "quick_commands");
        guint len = json_array_get_length(cmds);
        for (guint i = 0; i < len; i++) {
            JsonObject *cmd_obj = json_array_get_object_element(cmds, i);
            const char *name = json_object_get_string_member(cmd_obj, "name");
            const char *command = json_object_get_string_member(cmd_obj, "command");
            app_config_add_quick_command(config, name, command);
        }
    }
    
    /* 读取保存的会话 */
    if (json_object_has_member(obj, "saved_sessions")) {
        JsonArray *sessions = json_object_get_array_member(obj, "saved_sessions");
        guint len = json_array_get_length(sessions);
        for (guint i = 0; i < len; i++) {
            JsonObject *session_obj = json_array_get_object_element(sessions, i);
            const char *name = json_object_get_string_member(session_obj, "name");
            const char *type = json_object_get_string_member(session_obj, "type");
            const char *params_json = json_object_get_string_member(session_obj, "params_json");
            app_config_add_saved_session(config, name, type, params_json);
        }
    }
    
    g_object_unref(parser);
    return TRUE;
}

gboolean
app_config_save(AppConfig *config)
{
    if (!config || !config->config_path) return FALSE;
    
    JsonBuilder *builder = json_builder_new();
    
    json_builder_begin_object(builder);

    json_builder_set_member_name(builder, "ui");
    json_builder_begin_object(builder);
    json_builder_set_member_name(builder, "language");
    json_builder_add_string_value(builder, config->ui_language ? config->ui_language : "system");
    json_builder_end_object(builder);
    
    /* 串口模板 */
    json_builder_set_member_name(builder, "serial_template");
    json_builder_begin_object(builder);
    json_builder_set_member_name(builder, "baud_rate");
    json_builder_add_int_value(builder, config->serial_template.baud_rate);
    json_builder_set_member_name(builder, "data_bits");
    json_builder_add_int_value(builder, config->serial_template.data_bits);
    json_builder_set_member_name(builder, "parity");
    json_builder_add_int_value(builder, config->serial_template.parity);
    json_builder_set_member_name(builder, "stop_bits");
    json_builder_add_int_value(builder, config->serial_template.stop_bits);
    json_builder_set_member_name(builder, "flow_control");
    json_builder_add_int_value(builder, config->serial_template.flow_control);
    json_builder_set_member_name(builder, "encoding");
    json_builder_add_string_value(builder, config->serial_template.encoding);
    json_builder_set_member_name(builder, "enable_dtr");
    json_builder_add_boolean_value(builder, config->serial_template.enable_dtr);
    json_builder_set_member_name(builder, "enable_rts");
    json_builder_add_boolean_value(builder, config->serial_template.enable_rts);
    json_builder_set_member_name(builder, "read_buffer");
    json_builder_add_int_value(builder, config->serial_template.read_buffer);
    json_builder_set_member_name(builder, "write_buffer");
    json_builder_add_int_value(builder, config->serial_template.write_buffer);
    json_builder_set_member_name(builder, "read_timeout");
    json_builder_add_int_value(builder, config->serial_template.read_timeout);
    json_builder_set_member_name(builder, "write_timeout");
    json_builder_add_int_value(builder, config->serial_template.write_timeout);
    json_builder_end_object(builder);
    
    /* 外观设置 */
    json_builder_set_member_name(builder, "appearance");
    json_builder_begin_object(builder);
    json_builder_set_member_name(builder, "font");
    json_builder_add_string_value(builder, config->font);
    json_builder_set_member_name(builder, "theme");
    json_builder_add_string_value(builder, config->theme);
    json_builder_set_member_name(builder, "opacity");
    json_builder_add_double_value(builder, config->opacity);
    json_builder_set_member_name(builder, "scrollback_lines");
    json_builder_add_int_value(builder, config->scrollback_lines);
    json_builder_set_member_name(builder, "bg_color");
    json_builder_add_string_value(builder, config->bg_color);
    json_builder_set_member_name(builder, "fg_color");
    json_builder_add_string_value(builder, config->fg_color);
    json_builder_set_member_name(builder, "cursor_color");
    json_builder_add_string_value(builder, config->cursor_color);
    json_builder_set_member_name(builder, "selection_color");
    json_builder_add_string_value(builder, config->selection_color);
    json_builder_set_member_name(builder, "cursor_shape");
    json_builder_add_int_value(builder, config->cursor_shape);
    json_builder_set_member_name(builder, "cursor_blink");
    json_builder_add_boolean_value(builder, config->cursor_blink);
    json_builder_set_member_name(builder, "terminal_rows");
    json_builder_add_int_value(builder, config->terminal_rows);
    json_builder_set_member_name(builder, "terminal_cols");
    json_builder_add_int_value(builder, config->terminal_cols);
    json_builder_end_object(builder);
    
    /* 日志设置 */
    json_builder_set_member_name(builder, "logging");
    json_builder_begin_object(builder);
    json_builder_set_member_name(builder, "log_dir");
    json_builder_add_string_value(builder, config->log_dir);
    json_builder_set_member_name(builder, "auto_log");
    json_builder_add_boolean_value(builder, config->auto_log);
    json_builder_end_object(builder);
    
    /* 终端外观配置 */
    if (config->terminal_appearances && g_hash_table_size(config->terminal_appearances) > 0) {
        json_builder_set_member_name(builder, "terminal_appearances");
        json_builder_begin_object(builder);
        
        GHashTableIter iter;
        gpointer key, value;
        g_hash_table_iter_init(&iter, config->terminal_appearances);
        while (g_hash_table_iter_next(&iter, &key, &value)) {
            const char *conn_id = (const char *)key;
            TerminalAppearance *a = (TerminalAppearance *)value;
            
            json_builder_set_member_name(builder, conn_id);
            json_builder_begin_object(builder);
            json_builder_set_member_name(builder, "bg_color");
            json_builder_add_string_value(builder, a->bg_color ? a->bg_color : "#002B36");
            json_builder_set_member_name(builder, "fg_color");
            json_builder_add_string_value(builder, a->fg_color ? a->fg_color : "#839496");
            json_builder_set_member_name(builder, "cursor_color");
            json_builder_add_string_value(builder, a->cursor_color ? a->cursor_color : "#93A1A1");
            json_builder_set_member_name(builder, "selection_color");
            json_builder_add_string_value(builder, a->selection_color ? a->selection_color : "#073642");
            json_builder_set_member_name(builder, "font");
            json_builder_add_string_value(builder, a->font ? a->font : "Monospace 12");
            json_builder_set_member_name(builder, "cursor_shape");
            json_builder_add_int_value(builder, a->cursor_shape);
            json_builder_set_member_name(builder, "cursor_blink");
            json_builder_add_boolean_value(builder, a->cursor_blink);
            json_builder_end_object(builder);
        }
        
        json_builder_end_object(builder);
    }
    
    /* 快速命令 */
    if (config->quick_commands && config->quick_commands->len > 0) {
        json_builder_set_member_name(builder, "quick_commands");
        json_builder_begin_array(builder);
        for (guint i = 0; i < config->quick_commands->len; i++) {
            QuickCommand *cmd = g_ptr_array_index(config->quick_commands, i);
            json_builder_begin_object(builder);
            json_builder_set_member_name(builder, "name");
            json_builder_add_string_value(builder, cmd->name ? cmd->name : "");
            json_builder_set_member_name(builder, "command");
            json_builder_add_string_value(builder, cmd->command ? cmd->command : "");
            json_builder_end_object(builder);
        }
        json_builder_end_array(builder);
    }
    
    /* 保存的会话 */
    if (config->saved_sessions && config->saved_sessions->len > 0) {
        json_builder_set_member_name(builder, "saved_sessions");
        json_builder_begin_array(builder);
        for (guint i = 0; i < config->saved_sessions->len; i++) {
            SavedSession *session = g_ptr_array_index(config->saved_sessions, i);
            json_builder_begin_object(builder);
            json_builder_set_member_name(builder, "name");
            json_builder_add_string_value(builder, session->name ? session->name : "");
            json_builder_set_member_name(builder, "type");
            json_builder_add_string_value(builder, session->type ? session->type : "");
            json_builder_set_member_name(builder, "params_json");
            json_builder_add_string_value(builder, session->params_json ? session->params_json : "{}");
            json_builder_end_object(builder);
        }
        json_builder_end_array(builder);
    }
    
    json_builder_end_object(builder);
    
    JsonNode *root = json_builder_get_root(builder);
    JsonGenerator *generator = json_generator_new();
    json_generator_set_root(generator, root);
    json_generator_set_pretty(generator, TRUE);
    
    GError *error = NULL;
    gboolean result = json_generator_to_file(generator, config->config_path, &error);
    
    if (!result) {
        g_warning("Failed to save configuration: %s", error->message);
        g_error_free(error);
    } else {
        /* 收紧配置文件权限为 600 (仅当前用户可读写)，
         * 防止同组/其他用户读取其中的敏感信息 */
        if (chmod(config->config_path, 0600) != 0) {
            g_warning("Failed to set config file permissions: %s", g_strerror(errno));
        }
    }
    
    json_node_unref(root);
    g_object_unref(generator);
    g_object_unref(builder);
    
    return result;
}

const char *
app_config_get_ui_language(AppConfig *config)
{
    return config ? config->ui_language : "system";
}

void
app_config_set_ui_language(AppConfig *config, const char *language)
{
    if (!config) return;

    g_free(config->ui_language);
    config->ui_language = g_strdup(language);
    sanitize_ui_language(config);
}

/* 串口模板 Getter/Setter */
SerialTemplate *app_config_get_serial_template(AppConfig *config)
{
    return &config->serial_template;
}

void app_config_set_serial_template(AppConfig *config, const SerialTemplate *tmpl)
{
    if (!config || !tmpl) return;
    config->serial_template.baud_rate = tmpl->baud_rate;
    config->serial_template.data_bits = tmpl->data_bits;
    config->serial_template.parity = tmpl->parity;
    config->serial_template.stop_bits = tmpl->stop_bits;
    config->serial_template.flow_control = tmpl->flow_control;
    g_free(config->serial_template.encoding);
    config->serial_template.encoding = g_strdup(tmpl->encoding);
    config->serial_template.enable_dtr = tmpl->enable_dtr;
    config->serial_template.enable_rts = tmpl->enable_rts;
    config->serial_template.read_buffer = tmpl->read_buffer;
    config->serial_template.write_buffer = tmpl->write_buffer;
    config->serial_template.read_timeout = tmpl->read_timeout;
    config->serial_template.write_timeout = tmpl->write_timeout;
    sanitize_serial_template(&config->serial_template);
}

/* 外观 Getter/Setter */
const char *app_config_get_font(AppConfig *config) { return config->font; }
void app_config_set_font(AppConfig *config, const char *font) {
    g_free(config->font);
    config->font = g_strdup(font);
}

const char *app_config_get_theme(AppConfig *config) { return config->theme; }
void app_config_set_theme(AppConfig *config, const char *theme) {
    g_free(config->theme);
    config->theme = g_strdup(theme);
}

double app_config_get_opacity(AppConfig *config) { return config->opacity; }
void app_config_set_opacity(AppConfig *config, double opacity) { config->opacity = opacity; }

int app_config_get_scrollback_lines(AppConfig *config) { return config->scrollback_lines; }
void app_config_set_scrollback_lines(AppConfig *config, int lines) { config->scrollback_lines = lines; }

const char *app_config_get_bg_color(AppConfig *config) { return config->bg_color; }
void app_config_set_bg_color(AppConfig *config, const char *color) {
    g_free(config->bg_color);
    config->bg_color = g_strdup(color);
}

const char *app_config_get_fg_color(AppConfig *config) { return config->fg_color; }
void app_config_set_fg_color(AppConfig *config, const char *color) {
    g_free(config->fg_color);
    config->fg_color = g_strdup(color);
}

const char *app_config_get_cursor_color(AppConfig *config) { return config->cursor_color; }
void app_config_set_cursor_color(AppConfig *config, const char *color) {
    g_free(config->cursor_color);
    config->cursor_color = g_strdup(color);
}

const char *app_config_get_selection_color(AppConfig *config) { return config->selection_color; }
void app_config_set_selection_color(AppConfig *config, const char *color) {
    g_free(config->selection_color);
    config->selection_color = g_strdup(color);
}

int app_config_get_cursor_shape(AppConfig *config) { return config->cursor_shape; }
void app_config_set_cursor_shape(AppConfig *config, int shape) { config->cursor_shape = shape; }

gboolean app_config_get_cursor_blink(AppConfig *config) { return config->cursor_blink; }
void app_config_set_cursor_blink(AppConfig *config, gboolean blink) { config->cursor_blink = blink; }

int app_config_get_terminal_rows(AppConfig *config) { return config->terminal_rows; }
void app_config_set_terminal_rows(AppConfig *config, int rows) { config->terminal_rows = rows; }

int app_config_get_terminal_cols(AppConfig *config) { return config->terminal_cols; }
void app_config_set_terminal_cols(AppConfig *config, int cols) { config->terminal_cols = cols; }

const char *app_config_get_log_save_path(AppConfig *config) { return config->log_dir; }
void app_config_set_log_save_path(AppConfig *config, const char *dir) {
    g_free(config->log_dir);
    config->log_dir = g_strdup(dir);
}

gboolean app_config_get_auto_log_enabled(AppConfig *config) { return config->auto_log; }
void app_config_set_auto_log_enabled(AppConfig *config, gboolean enabled) { config->auto_log = enabled; }

/* TerminalAppearance 辅助函数 */
TerminalAppearance *
terminal_appearance_new(void)
{
    TerminalAppearance *a = g_new0(TerminalAppearance, 1);
    a->bg_color = g_strdup("#002B36");
    a->fg_color = g_strdup("#839496");
    a->cursor_color = g_strdup("#93A1A1");
    a->selection_color = g_strdup("#073642");
    a->font = g_strdup("Monospace 12");
    a->cursor_shape = 0;
    a->cursor_blink = TRUE;
    return a;
}

TerminalAppearance *
terminal_appearance_copy(const TerminalAppearance *src)
{
    if (!src) return NULL;
    TerminalAppearance *a = g_new0(TerminalAppearance, 1);
    a->bg_color = g_strdup(src->bg_color);
    a->fg_color = g_strdup(src->fg_color);
    a->cursor_color = g_strdup(src->cursor_color);
    a->selection_color = g_strdup(src->selection_color);
    a->font = g_strdup(src->font);
    a->cursor_shape = src->cursor_shape;
    a->cursor_blink = src->cursor_blink;
    return a;
}

void
terminal_appearance_free(TerminalAppearance *a)
{
    if (a) {
        g_free(a->bg_color);
        g_free(a->fg_color);
        g_free(a->cursor_color);
        g_free(a->selection_color);
        g_free(a->font);
        g_free(a);
    }
}

/* 按连接ID获取/设置终端外观 */
TerminalAppearance *
app_config_get_terminal_appearance(AppConfig *config, const char *connection_id)
{
    if (!config || !connection_id || !config->terminal_appearances) return NULL;
    
    TerminalAppearance *a = g_hash_table_lookup(config->terminal_appearances, connection_id);
    if (a) {
        return terminal_appearance_copy(a);
    }
    
    /* 返回默认配置 */
    a = terminal_appearance_new();
    a->bg_color = g_strdup(config->bg_color);
    a->fg_color = g_strdup(config->fg_color);
    a->cursor_color = g_strdup(config->cursor_color);
    a->selection_color = g_strdup(config->selection_color);
    a->font = g_strdup(config->font);
    a->cursor_shape = config->cursor_shape;
    a->cursor_blink = config->cursor_blink;
    return a;
}

void
app_config_set_terminal_appearance(AppConfig *config, const char *connection_id, const TerminalAppearance *appearance)
{
    if (!config || !connection_id || !appearance || !config->terminal_appearances) return;
    
    TerminalAppearance *copy = terminal_appearance_copy(appearance);
    g_hash_table_replace(config->terminal_appearances, g_strdup(connection_id), copy);
}

/* ==================== QuickCommand 辅助函数 ==================== */

QuickCommand *
quick_command_new(const char *name, const char *command)
{
    QuickCommand *cmd = g_new0(QuickCommand, 1);
    cmd->name = g_strdup(name ? name : "");
    cmd->command = g_strdup(command ? command : "");
    return cmd;
}

QuickCommand *
quick_command_copy(const QuickCommand *src)
{
    if (!src) return NULL;
    return quick_command_new(src->name, src->command);
}

void
quick_command_free(QuickCommand *cmd)
{
    if (cmd) {
        g_free(cmd->name);
        g_free(cmd->command);
        g_free(cmd);
    }
}

GPtrArray *
app_config_get_quick_commands(AppConfig *config)
{
    if (!config) return NULL;
    return config->quick_commands;
}

void
app_config_set_quick_commands(AppConfig *config, GPtrArray *commands)
{
    if (!config) return;
    if (config->quick_commands) {
        g_ptr_array_free(config->quick_commands, TRUE);
    }
    config->quick_commands = commands;
}

void
app_config_add_quick_command(AppConfig *config, const char *name, const char *command)
{
    if (!config || !config->quick_commands) return;
    QuickCommand *cmd = quick_command_new(name, command);
    g_ptr_array_add(config->quick_commands, cmd);
}

void
app_config_remove_quick_command(AppConfig *config, int index)
{
    if (!config || !config->quick_commands) return;
    if (index >= 0 && (guint)index < config->quick_commands->len) {
        g_ptr_array_remove_index(config->quick_commands, index);
    }
}

/* ==================== SavedSession 辅助函数 ==================== */

SavedSession *
saved_session_new(const char *name, const char *type, const char *params_json)
{
    SavedSession *session = g_new0(SavedSession, 1);
    session->name = g_strdup(name ? name : "");
    session->type = g_strdup(type ? type : "");
    session->params_json = g_strdup(params_json ? params_json : "{}");
    return session;
}

SavedSession *
saved_session_copy(const SavedSession *src)
{
    if (!src) return NULL;
    return saved_session_new(src->name, src->type, src->params_json);
}

void
saved_session_free(SavedSession *session)
{
    if (session) {
        g_free(session->name);
        g_free(session->type);
        g_free(session->params_json);
        g_free(session);
    }
}

GPtrArray *
app_config_get_saved_sessions(AppConfig *config)
{
    if (!config) return NULL;
    return config->saved_sessions;
}

void
app_config_set_saved_sessions(AppConfig *config, GPtrArray *sessions)
{
    if (!config) return;
    if (config->saved_sessions) {
        g_ptr_array_free(config->saved_sessions, TRUE);
    }
    config->saved_sessions = sessions;
}

void
app_config_add_saved_session(AppConfig *config, const char *name, const char *type, const char *params_json)
{
    if (!config || !config->saved_sessions) return;
    
    /* 检查重复 (类型和参数相同) */
    for (guint i = 0; i < config->saved_sessions->len; i++) {
        SavedSession *existing = g_ptr_array_index(config->saved_sessions, i);
        if (g_strcmp0(existing->type, type) == 0 &&
            g_strcmp0(existing->params_json, params_json) == 0) {
            /* 已存在相同的会话，更新名称并返回 */
            /* 也可以选择不更新名称，这里选择不重复添加 */
            g_debug("Session already exists: %s", name);
            return;
        }
    }
    
    SavedSession *session = saved_session_new(name, type, params_json);
    g_ptr_array_add(config->saved_sessions, session);
}

void
app_config_remove_saved_session(AppConfig *config, int index)
{
    if (!config || !config->saved_sessions) return;
    if (index >= 0 && (guint)index < config->saved_sessions->len) {
        g_ptr_array_remove_index(config->saved_sessions, index);
    }
}

/* KeywordAlert helpers */
KeywordAlert *
keyword_alert_new(const char *keyword, const char *color, gboolean notify, gboolean sound)
{
    KeywordAlert *alert = g_new0(KeywordAlert, 1);
    alert->keyword = g_strdup(keyword);
    alert->color = g_strdup(color ? color : "#FF0000");
    alert->notify = notify;
    alert->sound = sound;
    return alert;
}

KeywordAlert *
keyword_alert_copy(const KeywordAlert *src)
{
    if (!src) return NULL;
    return keyword_alert_new(src->keyword, src->color, src->notify, src->sound);
}

void
keyword_alert_free(KeywordAlert *alert)
{
    if (alert) {
        g_free(alert->keyword);
        g_free(alert->color);
        g_free(alert);
    }
}

GPtrArray *
app_config_get_keyword_alerts(AppConfig *config)
{
    if (!config) return NULL;
    return config->keyword_alerts;
}

void
app_config_add_keyword_alert(AppConfig *config, const char *keyword, const char *color, gboolean notify, gboolean sound)
{
    if (!config || !config->keyword_alerts || !keyword) return;
    KeywordAlert *alert = keyword_alert_new(keyword, color, notify, sound);
    g_ptr_array_add(config->keyword_alerts, alert);
}

void
app_config_remove_keyword_alert(AppConfig *config, int index)
{
    if (!config || !config->keyword_alerts) return;
    if (index >= 0 && (guint)index < config->keyword_alerts->len) {
        g_ptr_array_remove_index(config->keyword_alerts, index);
    }
}
