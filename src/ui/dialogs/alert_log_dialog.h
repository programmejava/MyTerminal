/*
 * MyTerminal - 串口终端程序
 * alert_log_dialog.h - 警报日志对话框
 */

#ifndef ALERT_LOG_DIALOG_H
#define ALERT_LOG_DIALOG_H

#include <gtk/gtk.h>

/* 警报记录结构 */
typedef struct {
    char *timestamp;    /* 时间戳 */
    char *connection;   /* 连接名称 */
    char *keyword;      /* 匹配的关键词 */
    char *context;      /* 上下文(可选) */
} AlertLogEntry;

/* 初始化警报日志系统 */
void alert_log_init(void);

/* 清理警报日志系统 */
void alert_log_cleanup(void);

/* 添加警报记录 */
void alert_log_add(const char *connection, const char *keyword, const char *context);

/* 获取警报记录列表 */
GPtrArray *alert_log_get_entries(void);

/* 清空警报记录 */
void alert_log_clear(void);

/* 显示警报日志对话框 */
void show_alert_log_dialog(GtkWindow *parent);

#endif /* ALERT_LOG_DIALOG_H */
