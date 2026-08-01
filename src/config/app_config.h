/*
 * MyTerminal - 串口终端程序
 * app_config.h - 应用配置头文件
 */

#ifndef MY_TERMINAL_APP_CONFIG_H
#define MY_TERMINAL_APP_CONFIG_H

#include <glib.h>

G_BEGIN_DECLS

typedef struct _AppConfig AppConfig;

/* 串口模板结构 */
typedef struct {
    int baud_rate;
    int data_bits;
    int parity;          /* 0=None, 1=Odd, 2=Even */
    int stop_bits;
    int flow_control;    /* 0=None, 1=Hardware, 2=Software */
    char *encoding;
    gboolean enable_dtr;
    gboolean enable_rts;
    int read_buffer;
    int write_buffer;
    int read_timeout;
    int write_timeout;
} SerialTemplate;

AppConfig *app_config_new(void);
void app_config_free(AppConfig *config);

gboolean app_config_load(AppConfig *config);
gboolean app_config_save(AppConfig *config);

const char *app_config_get_ui_language(AppConfig *config);
void app_config_set_ui_language(AppConfig *config, const char *language);

/* 串口模板 */
SerialTemplate *app_config_get_serial_template(AppConfig *config);
void app_config_set_serial_template(AppConfig *config, const SerialTemplate *tmpl);

/* 外观设置 - 基础 */
const char *app_config_get_font(AppConfig *config);
void app_config_set_font(AppConfig *config, const char *font);

const char *app_config_get_theme(AppConfig *config);
void app_config_set_theme(AppConfig *config, const char *theme);

double app_config_get_opacity(AppConfig *config);
void app_config_set_opacity(AppConfig *config, double opacity);

int app_config_get_scrollback_lines(AppConfig *config);
void app_config_set_scrollback_lines(AppConfig *config, int lines);

/* 外观设置 - 颜色 */
const char *app_config_get_bg_color(AppConfig *config);
void app_config_set_bg_color(AppConfig *config, const char *color);

const char *app_config_get_fg_color(AppConfig *config);
void app_config_set_fg_color(AppConfig *config, const char *color);

/* 自动日志设置 */
gboolean app_config_get_auto_log_enabled(AppConfig *config);
void app_config_set_auto_log_enabled(AppConfig *config, gboolean enabled);

const char *app_config_get_log_save_path(AppConfig *config);
void app_config_set_log_save_path(AppConfig *config, const char *path);

const char *app_config_get_cursor_color(AppConfig *config);
void app_config_set_cursor_color(AppConfig *config, const char *color);

const char *app_config_get_selection_color(AppConfig *config);
void app_config_set_selection_color(AppConfig *config, const char *color);

/* 外观设置 - 光标 */
int app_config_get_cursor_shape(AppConfig *config);  /* 0=block, 1=underline, 2=ibeam */
void app_config_set_cursor_shape(AppConfig *config, int shape);

gboolean app_config_get_cursor_blink(AppConfig *config);
void app_config_set_cursor_blink(AppConfig *config, gboolean blink);

/* 外观设置 - 终端尺寸 */
int app_config_get_terminal_rows(AppConfig *config);
void app_config_set_terminal_rows(AppConfig *config, int rows);

int app_config_get_terminal_cols(AppConfig *config);
void app_config_set_terminal_cols(AppConfig *config, int cols);

/* 日志设置 */
const char *app_config_get_log_dir(AppConfig *config);
void app_config_set_log_dir(AppConfig *config, const char *dir);

gboolean app_config_get_auto_log(AppConfig *config);
void app_config_set_auto_log(AppConfig *config, gboolean enabled);

/* 单个终端的外观配置 */
typedef struct {
    char *bg_color;
    char *fg_color;
    char *cursor_color;
    char *selection_color;
    char *font;
    int cursor_shape;
    gboolean cursor_blink;
} TerminalAppearance;

TerminalAppearance *terminal_appearance_new(void);
TerminalAppearance *terminal_appearance_copy(const TerminalAppearance *src);
void terminal_appearance_free(TerminalAppearance *appearance);

/* 按连接ID保存/加载终端外观 */
TerminalAppearance *app_config_get_terminal_appearance(AppConfig *config, const char *connection_id);
void app_config_set_terminal_appearance(AppConfig *config, const char *connection_id, const TerminalAppearance *appearance);

/* 快速命令结构 */
typedef struct {
    char *name;       /* 按钮显示名称 */
    char *command;    /* 发送内容 (支持 \n \r 转义) */
} QuickCommand;

QuickCommand *quick_command_new(const char *name, const char *command);
QuickCommand *quick_command_copy(const QuickCommand *src);
void quick_command_free(QuickCommand *cmd);

GPtrArray *app_config_get_quick_commands(AppConfig *config);
void app_config_set_quick_commands(AppConfig *config, GPtrArray *commands);
void app_config_add_quick_command(AppConfig *config, const char *name, const char *command);
void app_config_remove_quick_command(AppConfig *config, int index);

/* 保存的会话结构 */
typedef struct {
    char *name;       /* 显示名称 */
    char *type;       /* "serial", "ssh", "network" */
    char *params_json; /* 连接参数 (JSON字符串) */
} SavedSession;

SavedSession *saved_session_new(const char *name, const char *type, const char *params_json);
SavedSession *saved_session_copy(const SavedSession *src);
void saved_session_free(SavedSession *session);

GPtrArray *app_config_get_saved_sessions(AppConfig *config);
void app_config_set_saved_sessions(AppConfig *config, GPtrArray *sessions);
void app_config_add_saved_session(AppConfig *config, const char *name, const char *type, const char *params_json);
void app_config_remove_saved_session(AppConfig *config, int index);

/* 关键字告警结构 */
typedef struct {
    char *keyword;      /* 匹配的关键字 */
    char *color;        /* 高亮颜色 (CSS格式) */
    gboolean notify;    /* 是否弹出通知 */
    gboolean sound;     /* 是否播放声音 */
} KeywordAlert;

KeywordAlert *keyword_alert_new(const char *keyword, const char *color, gboolean notify, gboolean sound);
KeywordAlert *keyword_alert_copy(const KeywordAlert *src);
void keyword_alert_free(KeywordAlert *alert);

GPtrArray *app_config_get_keyword_alerts(AppConfig *config);
void app_config_add_keyword_alert(AppConfig *config, const char *keyword, const char *color, gboolean notify, gboolean sound);
void app_config_remove_keyword_alert(AppConfig *config, int index);

G_END_DECLS

#endif /* MY_TERMINAL_APP_CONFIG_H */
