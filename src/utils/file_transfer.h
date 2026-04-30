/*
 * MyTerminal - 串口终端程序
 * file_transfer.h - 文件传送功能头文件
 */

#ifndef MY_TERMINAL_FILE_TRANSFER_H
#define MY_TERMINAL_FILE_TRANSFER_H

#include <gtk/gtk.h>

/* 传输协议枚举 */
typedef enum {
    FILE_TRANSFER_RAW,      /* 原始模式 - 直接发送文件内容 */
    FILE_TRANSFER_XMODEM,   /* XMODEM协议 (保留，暂未实现) */
} FileTransferProtocol;

/* 传输状态枚举 */
typedef enum {
    FILE_TRANSFER_IDLE,
    FILE_TRANSFER_SENDING,
    FILE_TRANSFER_COMPLETE,
    FILE_TRANSFER_ERROR,
} FileTransferStatus;

/* 进度回调类型 */
typedef void (*FileTransferProgressCallback)(gsize bytes_sent, gsize total_bytes, gpointer user_data);

/* 发送文件 (原始模式) */
gboolean file_transfer_send_raw(const char *filepath,
                                 void (*send_func)(const guint8 *data, gsize len, gpointer user_data),
                                 gpointer user_data,
                                 FileTransferProgressCallback progress_cb,
                                 gpointer progress_data,
                                 GError **error);

/* ZMODEM 发送 (调用 sz) */
gboolean file_transfer_send_zmodem(const char *filepath,
                                    void (*send_func)(const guint8 *data, gsize len, gpointer user_data),
                                    gpointer user_data,
                                    GError **error);

/* ZMODEM 接收 (调用 rz) */
/* 需要提供一个写入函数以将数据从 rz 写入到文件，但实际上 rz 自己写文件到当前目录 
   我们需要做的是将串口数据写入 rz 的 stdin 
   这里我们需要返回一个 PID 或者结构体，以便 TerminalTab 可以将输入重定向给 rz */

typedef struct _FileTransferState FileTransferState;

/* 启动 ZMODEM 接收 */
FileTransferState *file_transfer_start_receive_zmodem(const char *save_dir,
                                                       void (*send_func)(const guint8 *data, gsize len, gpointer user_data),
                                                       gpointer user_data,
                                                       GError **error);

/* 启动 ZMODEM 发送 */
FileTransferState *file_transfer_start_send_zmodem(const char *filepath,
                                                    void (*send_func)(const guint8 *data, gsize len, gpointer user_data),
                                                    gpointer user_data,
                                                    GError **error);

/* 将数据写入传输进程 (用于接收串口数据并转发给 sz/rz) */
void file_transfer_feed_data(FileTransferState *state, const guint8 *data, gsize len);

/* 停止/清理传输 */
void file_transfer_stop(FileTransferState *state);

/* 获取文件大小 */
gsize file_transfer_get_file_size(const char *filepath);

#endif /* MY_TERMINAL_FILE_TRANSFER_H */
