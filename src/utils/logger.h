/*
 * MyTerminal - 串口终端程序
 * logger.h - 日志工具头文件
 */

#ifndef MY_TERMINAL_LOGGER_H
#define MY_TERMINAL_LOGGER_H

#include <glib.h>

G_BEGIN_DECLS

typedef struct _Logger Logger;

typedef enum {
    LOG_FORMAT_TEXT,
    LOG_FORMAT_HEX,
    LOG_FORMAT_MIXED
} LogFormat;

Logger *logger_new(const char *filename);
void logger_free(Logger *logger);

void logger_set_format(Logger *logger, LogFormat format);
void logger_set_include_timestamp(Logger *logger, gboolean include);

void logger_log_rx(Logger *logger, const guint8 *data, gsize len);
void logger_log_tx(Logger *logger, const guint8 *data, gsize len);
void logger_log_message(Logger *logger, const char *message);

void logger_flush(Logger *logger);

G_END_DECLS

#endif /* MY_TERMINAL_LOGGER_H */
