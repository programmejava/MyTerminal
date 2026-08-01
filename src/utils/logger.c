/*
 * MyTerminal - 串口终端程序
 * logger.c - 日志工具实现
 */

#include "logger.h"
#include "hex_utils.h"
#include "../i18n.h"
#include <stdio.h>

struct _Logger {
    FILE *file;
    LogFormat format;
    gboolean include_timestamp;
};

Logger *
logger_new(const char *filename)
{
    if (!filename) return NULL;
    
    Logger *logger = g_new0(Logger, 1);
    logger->file = fopen(filename, "a");
    
    if (!logger->file) {
        g_free(logger);
        return NULL;
    }
    
    logger->format = LOG_FORMAT_MIXED;
    logger->include_timestamp = TRUE;
    
    /* 写入日志头 */
    GDateTime *now = g_date_time_new_now_local();
    char *time_str = g_date_time_format(now, "%Y-%m-%d %H:%M:%S");
    fprintf(logger->file, "\n=== %s: %s ===\n", _("Session started"), time_str);
    g_free(time_str);
    g_date_time_unref(now);
    
    return logger;
}

void
logger_free(Logger *logger)
{
    if (logger) {
        if (logger->file) {
            GDateTime *now = g_date_time_new_now_local();
            char *time_str = g_date_time_format(now, "%Y-%m-%d %H:%M:%S");
            fprintf(logger->file, "=== %s: %s ===\n\n", _("Session ended"), time_str);
            g_free(time_str);
            g_date_time_unref(now);
            
            fclose(logger->file);
        }
        g_free(logger);
    }
}

void
logger_set_format(Logger *logger, LogFormat format)
{
    if (logger) logger->format = format;
}

void
logger_set_include_timestamp(Logger *logger, gboolean include)
{
    if (logger) logger->include_timestamp = include;
}

static void
write_timestamp(Logger *logger)
{
    if (!logger || !logger->include_timestamp) return;
    
    GDateTime *now = g_date_time_new_now_local();
    char *time_str = g_date_time_format(now, "[%H:%M:%S.%f] ");
    fprintf(logger->file, "%s", time_str);
    g_free(time_str);
    g_date_time_unref(now);
}

static void
log_data(Logger *logger, const char *direction, const guint8 *data, gsize len)
{
    if (!logger || !logger->file || !data || len == 0) return;
    
    write_timestamp(logger);
    fprintf(logger->file, "%s: ", direction);
    
    if (logger->format == LOG_FORMAT_HEX) {
        char *hex = bytes_to_hex_string(data, len);
        fprintf(logger->file, "%s\n", hex);
        g_free(hex);
    } else if (logger->format == LOG_FORMAT_TEXT) {
        fwrite(data, 1, len, logger->file);
        fprintf(logger->file, "\n");
    } else {
        /* MIXED: 先HEX再文本 */
        char *hex = bytes_to_hex_string(data, len);
        fprintf(logger->file, "%s | ", hex);
        g_free(hex);
        
        for (gsize i = 0; i < len; i++) {
            guint8 c = data[i];
            fputc((c >= 32 && c < 127) ? c : '.', logger->file);
        }
        fprintf(logger->file, "\n");
    }
}

void
logger_log_rx(Logger *logger, const guint8 *data, gsize len)
{
    log_data(logger, "RX", data, len);
}

void
logger_log_tx(Logger *logger, const guint8 *data, gsize len)
{
    log_data(logger, "TX", data, len);
}

void
logger_log_message(Logger *logger, const char *message)
{
    if (!logger || !logger->file || !message) return;
    
    write_timestamp(logger);
    fprintf(logger->file, "MSG: %s\n", message);
}

void
logger_flush(Logger *logger)
{
    if (logger && logger->file) {
        fflush(logger->file);
    }
}
