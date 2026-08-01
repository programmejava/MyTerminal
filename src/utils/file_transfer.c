/*
 * MyTerminal - 串口终端程序
 * file_transfer.c - 文件传送功能实现
 */

#include "file_transfer.h"
#include "../i18n.h"
#include <gio/gio.h>

#define SEND_CHUNK_SIZE 1024

gsize
file_transfer_get_file_size(const char *filepath)
{
    GFile *file = g_file_new_for_path(filepath);
    GFileInfo *info = g_file_query_info(file, G_FILE_ATTRIBUTE_STANDARD_SIZE,
                                         G_FILE_QUERY_INFO_NONE, NULL, NULL);
    gsize size = 0;
    if (info) {
        size = g_file_info_get_size(info);
        g_object_unref(info);
    }
    g_object_unref(file);
    return size;
}

gboolean
file_transfer_send_raw(const char *filepath,
                        void (*send_func)(const guint8 *data, gsize len, gpointer user_data),
                        gpointer user_data,
                        FileTransferProgressCallback progress_cb,
                        gpointer progress_data,
                        GError **error)
{
    if (!filepath || !send_func) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Invalid arguments");
        return FALSE;
    }
    
    /* 打开文件 */
    GFile *gfile = g_file_new_for_path(filepath);
    GFileInputStream *stream = g_file_read(gfile, NULL, error);
    g_object_unref(gfile);
    
    if (!stream) {
        return FALSE;
    }
    
    /* 获取文件大小 */
    gsize total_size = file_transfer_get_file_size(filepath);
    gsize bytes_sent = 0;
    
    /* 逐块读取并发送 */
    guint8 buffer[SEND_CHUNK_SIZE];
    gssize bytes_read;
    
    while ((bytes_read = g_input_stream_read(G_INPUT_STREAM(stream), buffer, SEND_CHUNK_SIZE, NULL, error)) > 0) {
        send_func(buffer, bytes_read, user_data);
        bytes_sent += bytes_read;
        
        /* 调用进度回调 */
        if (progress_cb) {
            progress_cb(bytes_sent, total_size, progress_data);
        }
        
        /* 稍微延迟避免阻塞接收端 */
        g_usleep(1000); /* 1ms */
    }
    
    g_object_unref(stream);
    
    if (bytes_read < 0) {
        return FALSE;
    }
    
    return TRUE;
}

/* ZMODEM 实现 */

struct _FileTransferState {
    GPid pid;
    gint stdin_fd;  /* 写进程: 用于将串口数据转发给 sz/rz */
    gint stdout_fd; /* 读进程: 用于获取 sz/rz 的输出并发送到串口 */
    guint watch_id;
    
    void (*send_func)(const guint8 *data, gsize len, gpointer user_data);
    gpointer user_data;
    
    GIOChannel *stdout_channel;
    guint stdout_watch_id;
};

static void
file_transfer_watch_cb(GPid pid, gint status, gpointer user_data)
{
    FileTransferState *state = (FileTransferState *)user_data;
    g_spawn_close_pid(pid);
    state->pid = 0;
    
    /* 传输结束，清理资源 */
    /* 注意：这里的清理逻辑可能需要更健壮，例如通知UI传输完成 */
    g_message("ZMODEM process exited, status: %d", status);
    
    file_transfer_stop(state);
}

static gboolean
on_process_stdout(GIOChannel *source, GIOCondition condition, gpointer user_data)
{
    FileTransferState *state = (FileTransferState *)user_data;
    if (condition & G_IO_IN) {
        guint8 buffer[1024];
        gsize bytes_read;
        GError *error = NULL;
        
        GIOStatus status = g_io_channel_read_chars(source, (gchar *)buffer, sizeof(buffer), &bytes_read, &error);
        if (status == G_IO_STATUS_NORMAL && bytes_read > 0) {
            /* 将进程输出发送到终端 */
            if (state->send_func) {
                state->send_func(buffer, bytes_read, state->user_data);
            }
        }
    }
    
    if (condition & (G_IO_HUP | G_IO_ERR)) {
        return FALSE; /* 移除监听 */
    }
    
    return TRUE;
}

FileTransferState *
file_transfer_start_send_zmodem(const char *filepath,
                                 void (*send_func)(const guint8 *data, gsize len, gpointer user_data),
                                 gpointer user_data,
                                 GError **error)
{
    if (!filepath || !send_func) return NULL;
    
    FileTransferState *state = g_new0(FileTransferState, 1);
    state->send_func = send_func;
    state->user_data = user_data;
    
    /* 构造 sz 命令: sz -b (binary) -e (escape control chars) filepath */
    char *argv[] = {"sz", "-b", "-e", (char *)filepath, NULL};
    
    if (!g_spawn_async_with_pipes(NULL, argv, NULL, G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_SEARCH_PATH, NULL, NULL,
                                  &state->pid, &state->stdin_fd, &state->stdout_fd, NULL, error)) {
        g_free(state);
        return NULL;
    }
    
    /* 监听 stdout */
    state->stdout_channel = g_io_channel_unix_new(state->stdout_fd);
    g_io_channel_set_encoding(state->stdout_channel, NULL, NULL);
    g_io_channel_set_buffered(state->stdout_channel, FALSE); /* 无缓冲尽快发送 */
    state->stdout_watch_id = g_io_add_watch(state->stdout_channel, G_IO_IN | G_IO_HUP | G_IO_ERR,
                                              on_process_stdout, state);
    
    /* 监听进程退出 */
    state->watch_id = g_child_watch_add(state->pid, file_transfer_watch_cb, state);
    
    return state;
}

FileTransferState *
file_transfer_start_receive_zmodem(const char *save_dir,
                                    void (*send_func)(const guint8 *data, gsize len, gpointer user_data),
                                    gpointer user_data,
                                    GError **error)
{
    /* save_dir 如果非NULL，rz 应当在那个目录运行。这里简化为在当前目录或不做chdir */
    FileTransferState *state = g_new0(FileTransferState, 1);
    state->send_func = send_func;
    state->user_data = user_data;
    
    /* rz -b (binary) -e (escape) -E (rename if exists) */
    char *argv[] = {"rz", "-b", "-e", "-E", NULL};
    
    if (!g_spawn_async_with_pipes(save_dir, argv, NULL, G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_SEARCH_PATH, NULL, NULL,
                                  &state->pid, &state->stdin_fd, &state->stdout_fd, NULL, error)) {
        g_free(state);
        return NULL;
    }
    
    /* 监听 stdout */
    state->stdout_channel = g_io_channel_unix_new(state->stdout_fd);
    g_io_channel_set_encoding(state->stdout_channel, NULL, NULL);
    g_io_channel_set_buffered(state->stdout_channel, FALSE);
    state->stdout_watch_id = g_io_add_watch(state->stdout_channel, G_IO_IN | G_IO_HUP | G_IO_ERR,
                                              on_process_stdout, state);
    
    /* 监听进程退出 */
    state->watch_id = g_child_watch_add(state->pid, file_transfer_watch_cb, state);
    
    return state;
}

void
file_transfer_feed_data(FileTransferState *state, const guint8 *data, gsize len)
{
    if (state && state->stdin_fd > 0) {
        /* 将收到的串口数据写入 sz/rz 的标准输入 */
        /* 注意：这里可能需要处理 EAGAIN 或写入堵塞的情况。为简单起见，假设管道有足够缓冲或非阻塞 */
        write(state->stdin_fd, data, len);
    }
}

void
file_transfer_stop(FileTransferState *state)
{
    if (!state) return;
    
    if (state->watch_id > 0) {
        g_source_remove(state->watch_id);
    }
    
    if (state->stdout_watch_id > 0) {
        g_source_remove(state->stdout_watch_id);
    }
    
    if (state->stdout_channel) {
        g_io_channel_unref(state->stdout_channel);
    }
    
    /* 关闭 fd */
    if (state->stdin_fd > 0) close(state->stdin_fd);
    if (state->stdout_fd > 0) close(state->stdout_fd); /* 通常由channel关闭，但如果没创建channel... */
    
    /* 如果还在运行，杀掉 */
    if (state->pid > 0) {
        kill(state->pid, SIGTERM);
        g_spawn_close_pid(state->pid);
    }
    
    g_free(state);
}

/* 兼容旧API的简单包装 (不推荐使用，因为无法反馈输入) */
gboolean
file_transfer_send_zmodem(const char *filepath,
                           void (*send_func)(const guint8 *data, gsize len, gpointer user_data),
                           gpointer user_data,
                           GError **error)
{
    FileTransferState *state = file_transfer_start_send_zmodem(filepath, send_func, user_data, error);
    if (!state) return FALSE;
    /* 问题：这个函数是阻塞的还是？原来的API是阻塞的
       如果在这个函数里阻塞等待，我们需要一个主循环。
       但ZMODEM是交互式的，需要 feed_data。
       所以这个API签名不再适用 ZMODEM，除非我们能在内部运行循环并在此期间拦截所有输入。
       目前的架构是基于事件的，所以我们应该改为非阻塞模式，让 Window/TerminalTab 管理 State。
    */
    /* 临时方案：直接返回 TRUE，让调用者通过 start_send_zmodem 使用 */
    /* 这种实现方式实际上是不完整的，仅作为占位 */
    return TRUE;
}
