/*
 * MyTerminal - 串口终端程序
 * sftp_panel.c - SFTP文件浏览器面板实现 (双面板设计)
 */

#include "sftp_panel.h"
#include <adwaita.h>
#include <time.h>
#include <sys/stat.h>
#include <dirent.h>

#include "../i18n.h"

struct _SftpPanel {
    GtkBox parent_instance;
    
    SftpClient *client;
    ssh_session own_session;  /* SFTP独立的SSH连接 */
    
    /* 本地面板 */
    char *local_path;
    GtkWidget *local_path_entry;
    GtkWidget *local_list_box;
    
    /* 远程面板 */
    char *remote_path;
    GtkWidget *remote_path_entry;
    GtkWidget *remote_list_box;
    
    /* 传输状态 */
    GtkWidget *progress_bar;
    GtkWidget *status_label;
    gint64 transfer_start_time;
    guint64 last_bytes;
    gint64 last_time;
    
    GCancellable *cancellable;
};

G_DEFINE_TYPE(SftpPanel, sftp_panel, GTK_TYPE_BOX)

/* 本地文件信息 */
typedef struct {
    char *name;
    char *full_path;
    gboolean is_dir;
    guint64 size;
    time_t mtime;
} LocalFileInfo;

static void local_file_info_free(LocalFileInfo *info) {
    if (!info) return;
    g_free(info->name);
    g_free(info->full_path);
    g_free(info);
}

/* Forward declarations */
static void refresh_local_list(SftpPanel *self);
static void refresh_remote_list(SftpPanel *self);
static void on_upload_clicked(GtkButton *btn, gpointer user_data);
static void on_download_clicked(GtkButton *btn, gpointer user_data);

static void
sftp_panel_dispose(GObject *object)
{
    SftpPanel *self = SFTP_PANEL(object);
    
    /* 取消正在进行的传输任务 */
    if (self->cancellable) {
        g_cancellable_cancel(self->cancellable);
    }
    
    /* 清空UI指针，防止回调访问已销毁的UI */
    self->progress_bar = NULL;
    self->status_label = NULL;
    self->local_list_box = NULL;
    self->remote_list_box = NULL;
    self->local_path_entry = NULL;
    self->remote_path_entry = NULL;
    
    G_OBJECT_CLASS(sftp_panel_parent_class)->dispose(object);
}

static void
sftp_panel_finalize(GObject *object)
{
    SftpPanel *self = SFTP_PANEL(object);
    
    sftp_panel_disconnect(self);
    g_free(self->local_path);
    g_free(self->remote_path);
    
    if (self->cancellable) {
        g_object_unref(self->cancellable);
    }
    
    G_OBJECT_CLASS(sftp_panel_parent_class)->finalize(object);
}

static void
sftp_panel_class_init(SftpPanelClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->dispose = sftp_panel_dispose;
    object_class->finalize = sftp_panel_finalize;
}

/* 创建文件行 (通用) */
static GtkWidget *
create_file_row_common(const char *name, gboolean is_dir, guint64 size, time_t mtime G_GNUC_UNUSED)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(box, 4);
    gtk_widget_set_margin_end(box, 4);
    gtk_widget_set_margin_top(box, 2);
    gtk_widget_set_margin_bottom(box, 2);
    
    /* 图标 */
    const char *icon_name = is_dir ? "folder-symbolic" : "text-x-generic-symbolic";
    GtkWidget *icon = gtk_image_new_from_icon_name(icon_name);
    gtk_box_append(GTK_BOX(box), icon);
    
    /* 文件名 */
    GtkWidget *name_label = gtk_label_new(name);
    gtk_label_set_ellipsize(GTK_LABEL(name_label), PANGO_ELLIPSIZE_MIDDLE);
    gtk_widget_set_hexpand(name_label, TRUE);
    gtk_label_set_xalign(GTK_LABEL(name_label), 0);
    gtk_box_append(GTK_BOX(box), name_label);
    
    /* 大小 */
    if (!is_dir) {
        char *size_str = sftp_format_size(size);
        GtkWidget *size_label = gtk_label_new(size_str);
        gtk_widget_set_opacity(size_label, 0.6);
        gtk_box_append(GTK_BOX(box), size_label);
        g_free(size_str);
    }
    
    return box;
}

/* 创建面板标题栏 */
static GtkWidget *
create_panel_header(const char *title, GtkWidget **path_entry, 
                   GCallback up_callback, GCallback refresh_callback, gpointer user_data)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    
    /* 标题 */
    GtkWidget *title_label = gtk_label_new(NULL);
    char *markup = g_markup_printf_escaped("<b>%s</b>", title);
    gtk_label_set_markup(GTK_LABEL(title_label), markup);
    g_free(markup);
    gtk_widget_set_halign(title_label, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(box), title_label);
    
    /* 工具栏 */
    GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    
    GtkWidget *up_btn = gtk_button_new_from_icon_name("go-up-symbolic");
    gtk_widget_set_tooltip_text(up_btn, _("Parent directory"));
    if (up_callback) g_signal_connect(up_btn, "clicked", up_callback, user_data);
    gtk_box_append(GTK_BOX(toolbar), up_btn);
    
    GtkWidget *refresh_btn = gtk_button_new_from_icon_name("view-refresh-symbolic");
    gtk_widget_set_tooltip_text(refresh_btn, _("Refresh"));
    if (refresh_callback) g_signal_connect(refresh_btn, "clicked", refresh_callback, user_data);
    gtk_box_append(GTK_BOX(toolbar), refresh_btn);
    
    *path_entry = gtk_entry_new();
    gtk_widget_set_hexpand(*path_entry, TRUE);
    gtk_box_append(GTK_BOX(toolbar), *path_entry);
    
    gtk_box_append(GTK_BOX(box), toolbar);
    
    return box;
}

/* 本地上级目录 */
static void on_local_up_clicked(GtkButton *btn G_GNUC_UNUSED, gpointer user_data) {
    SftpPanel *self = SFTP_PANEL(user_data);
    if (g_strcmp0(self->local_path, "/") == 0) return;
    char *parent = g_path_get_dirname(self->local_path);
    g_free(self->local_path);
    self->local_path = parent;
    refresh_local_list(self);
}

/* 本地刷新 */
static void on_local_refresh_clicked(GtkButton *btn G_GNUC_UNUSED, gpointer user_data) {
    refresh_local_list(SFTP_PANEL(user_data));
}

/* 远程上级目录 */
static void on_remote_up_clicked(GtkButton *btn G_GNUC_UNUSED, gpointer user_data) {
    SftpPanel *self = SFTP_PANEL(user_data);
    if (g_strcmp0(self->remote_path, "/") == 0) return;
    char *parent = g_path_get_dirname(self->remote_path);
    g_free(self->remote_path);
    self->remote_path = parent;
    refresh_remote_list(self);
}

/* 远程刷新 */
static void on_remote_refresh_clicked(GtkButton *btn G_GNUC_UNUSED, gpointer user_data) {
    refresh_remote_list(SFTP_PANEL(user_data));
}

/* 本地路径回车 */
static void on_local_path_activated(GtkEntry *entry, gpointer user_data) {
    SftpPanel *self = SFTP_PANEL(user_data);
    const char *path = gtk_editable_get_text(GTK_EDITABLE(entry));
    if (path && strlen(path) > 0 && g_file_test(path, G_FILE_TEST_IS_DIR)) {
        g_free(self->local_path);
        self->local_path = g_strdup(path);
        refresh_local_list(self);
    }
}

/* 远程路径回车 */
static void on_remote_path_activated(GtkEntry *entry, gpointer user_data) {
    SftpPanel *self = SFTP_PANEL(user_data);
    const char *path = gtk_editable_get_text(GTK_EDITABLE(entry));
    if (path && strlen(path) > 0) {
        g_free(self->remote_path);
        self->remote_path = g_strdup(path);
        refresh_remote_list(self);
    }
}

/* 本地行双击 */
static void on_local_row_activated(GtkListBox *box G_GNUC_UNUSED, GtkListBoxRow *row, gpointer user_data) {
    SftpPanel *self = SFTP_PANEL(user_data);
    LocalFileInfo *info = g_object_get_data(G_OBJECT(row), "file-info");
    if (!info) return;
    
    if (info->is_dir) {
        g_free(self->local_path);
        self->local_path = g_strdup(info->full_path);
        refresh_local_list(self);
    }
}

/* 远程行双击 */
static void on_remote_row_activated(GtkListBox *box G_GNUC_UNUSED, GtkListBoxRow *row, gpointer user_data) {
    SftpPanel *self = SFTP_PANEL(user_data);
    SftpFileInfo *info = g_object_get_data(G_OBJECT(row), "file-info");
    if (!info) return;
    
    if (info->is_dir) {
        g_free(self->remote_path);
        self->remote_path = g_strdup(info->full_path);
        refresh_remote_list(self);
    }
}

static void
sftp_panel_init(SftpPanel *self)
{
    self->client = NULL;
    self->own_session = NULL;
    self->local_path = g_strdup(g_get_home_dir());
    self->remote_path = g_strdup("/");
    self->cancellable = g_cancellable_new();
    
    gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_VERTICAL);
    gtk_box_set_spacing(GTK_BOX(self), 4);
    gtk_widget_set_margin_start(GTK_WIDGET(self), 4);
    gtk_widget_set_margin_end(GTK_WIDGET(self), 4);
    gtk_widget_set_margin_top(GTK_WIDGET(self), 4);
    gtk_widget_set_margin_bottom(GTK_WIDGET(self), 4);
    
    /* 主布局 - 水平三列: 本地 | 按钮 | 远程 */
    GtkWidget *main_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_vexpand(main_box, TRUE);
    
    /* ===== 本地面板 (左) ===== */
    GtkWidget *local_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_hexpand(local_box, TRUE);
    
    GtkWidget *local_header = create_panel_header(_("Local Files"), &self->local_path_entry,
                                                  G_CALLBACK(on_local_up_clicked),
                                                  G_CALLBACK(on_local_refresh_clicked), self);
    g_signal_connect(self->local_path_entry, "activate", G_CALLBACK(on_local_path_activated), self);
    gtk_box_append(GTK_BOX(local_box), local_header);
    
    GtkWidget *local_scroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(local_scroll, TRUE);
    gtk_scrolled_window_set_min_content_width(GTK_SCROLLED_WINDOW(local_scroll), 200);
    self->local_list_box = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(self->local_list_box), GTK_SELECTION_SINGLE);
    g_signal_connect(self->local_list_box, "row-activated", G_CALLBACK(on_local_row_activated), self);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(local_scroll), self->local_list_box);
    gtk_box_append(GTK_BOX(local_box), local_scroll);
    
    gtk_box_append(GTK_BOX(main_box), local_box);
    
    /* ===== 中间传输按钮 ===== */
    GtkWidget *transfer_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_valign(transfer_box, GTK_ALIGN_CENTER);
    
    GtkWidget *upload_btn = gtk_button_new_from_icon_name("go-next-symbolic");
    gtk_widget_set_tooltip_text(upload_btn, _("Upload to remote ->"));
    gtk_widget_add_css_class(upload_btn, "suggested-action");
    g_signal_connect(upload_btn, "clicked", G_CALLBACK(on_upload_clicked), self);
    gtk_box_append(GTK_BOX(transfer_box), upload_btn);
    
    GtkWidget *download_btn = gtk_button_new_from_icon_name("go-previous-symbolic");
    gtk_widget_set_tooltip_text(download_btn, _("<- Download to local"));
    gtk_widget_add_css_class(download_btn, "suggested-action");
    g_signal_connect(download_btn, "clicked", G_CALLBACK(on_download_clicked), self);
    gtk_box_append(GTK_BOX(transfer_box), download_btn);
    
    gtk_box_append(GTK_BOX(main_box), transfer_box);
    
    /* ===== 远程面板 (右) ===== */
    GtkWidget *remote_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_hexpand(remote_box, TRUE);
    
    GtkWidget *remote_header = create_panel_header(_("Remote Files (SSH)"), &self->remote_path_entry,
                                                   G_CALLBACK(on_remote_up_clicked),
                                                   G_CALLBACK(on_remote_refresh_clicked), self);
    g_signal_connect(self->remote_path_entry, "activate", G_CALLBACK(on_remote_path_activated), self);
    gtk_box_append(GTK_BOX(remote_box), remote_header);
    
    GtkWidget *remote_scroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(remote_scroll, TRUE);
    gtk_scrolled_window_set_min_content_width(GTK_SCROLLED_WINDOW(remote_scroll), 200);
    self->remote_list_box = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(self->remote_list_box), GTK_SELECTION_SINGLE);
    g_signal_connect(self->remote_list_box, "row-activated", G_CALLBACK(on_remote_row_activated), self);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(remote_scroll), self->remote_list_box);
    gtk_box_append(GTK_BOX(remote_box), remote_scroll);
    
    gtk_box_append(GTK_BOX(main_box), remote_box);
    
    /* 添加主布局 */
    gtk_box_append(GTK_BOX(self), main_box);
    
    /* 进度条 */
    self->progress_bar = gtk_progress_bar_new();
    gtk_progress_bar_set_show_text(GTK_PROGRESS_BAR(self->progress_bar), TRUE);
    gtk_progress_bar_set_text(GTK_PROGRESS_BAR(self->progress_bar), _("Ready"));
    gtk_widget_set_visible(self->progress_bar, FALSE);
    gtk_box_append(GTK_BOX(self), self->progress_bar);
    
    /* 状态栏 */
    self->status_label = gtk_label_new(_("Select a file, then click an arrow button to transfer it"));
    gtk_widget_set_halign(self->status_label, GTK_ALIGN_START);
    gtk_widget_set_opacity(self->status_label, 0.7);
    gtk_box_append(GTK_BOX(self), self->status_label);
    
    /* 初始化本地文件列表 */
    refresh_local_list(self);
}

/* 刷新本地文件列表 */
static void
refresh_local_list(SftpPanel *self)
{
    /* 清空 */
    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(self->local_list_box)) != NULL) {
        gtk_list_box_remove(GTK_LIST_BOX(self->local_list_box), child);
    }
    
    gtk_editable_set_text(GTK_EDITABLE(self->local_path_entry), self->local_path);
    
    DIR *dir = opendir(self->local_path);
    if (!dir) {
        GtkWidget *err = gtk_label_new(_("Unable to read directory"));
        gtk_list_box_append(GTK_LIST_BOX(self->local_list_box), err);
        return;
    }
    
    GPtrArray *files = g_ptr_array_new_with_free_func((GDestroyNotify)local_file_info_free);
    
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (g_strcmp0(entry->d_name, ".") == 0 || g_strcmp0(entry->d_name, "..") == 0)
            continue;
        
        LocalFileInfo *info = g_new0(LocalFileInfo, 1);
        info->name = g_strdup(entry->d_name);
        info->full_path = g_build_filename(self->local_path, entry->d_name, NULL);
        
        struct stat st;
        if (stat(info->full_path, &st) == 0) {
            info->is_dir = S_ISDIR(st.st_mode);
            info->size = st.st_size;
            info->mtime = st.st_mtime;
        }
        
        g_ptr_array_add(files, info);
    }
    closedir(dir);
    
    /* 创建行 */
    for (guint i = 0; i < files->len; i++) {
        LocalFileInfo *info = g_ptr_array_index(files, i);
        
        GtkWidget *row = gtk_list_box_row_new();
        GtkWidget *box = create_file_row_common(info->name, info->is_dir, info->size, info->mtime);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
        
        LocalFileInfo *copy = g_new0(LocalFileInfo, 1);
        copy->name = g_strdup(info->name);
        copy->full_path = g_strdup(info->full_path);
        copy->is_dir = info->is_dir;
        copy->size = info->size;
        copy->mtime = info->mtime;
        g_object_set_data_full(G_OBJECT(row), "file-info", copy, (GDestroyNotify)local_file_info_free);
        
        gtk_list_box_append(GTK_LIST_BOX(self->local_list_box), row);
    }
    
    g_ptr_array_unref(files);
}

/* 刷新远程文件列表 */
static void
refresh_remote_list(SftpPanel *self)
{
    /* 清空 */
    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(self->remote_list_box)) != NULL) {
        gtk_list_box_remove(GTK_LIST_BOX(self->remote_list_box), child);
    }
    
    gtk_editable_set_text(GTK_EDITABLE(self->remote_path_entry), self->remote_path);
    
    if (!self->client || !sftp_client_is_connected(self->client)) {
        GtkWidget *empty = gtk_label_new(_("Not connected to an SFTP server"));
        gtk_list_box_append(GTK_LIST_BOX(self->remote_list_box), empty);
        return;
    }
    
    GError *error = NULL;
    GPtrArray *files = sftp_client_list_dir(self->client, self->remote_path, &error);
    
    if (!files) {
        GtkWidget *err = gtk_label_new(error ? error->message : _("Unable to read directory"));
        gtk_list_box_append(GTK_LIST_BOX(self->remote_list_box), err);
        g_clear_error(&error);
        return;
    }
    
    for (guint i = 0; i < files->len; i++) {
        SftpFileInfo *info = g_ptr_array_index(files, i);
        
        GtkWidget *row = gtk_list_box_row_new();
        GtkWidget *box = create_file_row_common(info->name, info->is_dir, info->size, info->mtime);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
        
        g_object_set_data_full(G_OBJECT(row), "file-info", 
                               sftp_file_info_copy(info), 
                               (GDestroyNotify)sftp_file_info_free);
        
        gtk_list_box_append(GTK_LIST_BOX(self->remote_list_box), row);
    }
    
    g_ptr_array_unref(files);
}

/* 进度回调数据 */
typedef struct {
    SftpPanel *panel;
    gint64 start_time;
} TransferProgressData;

/* 进度更新 (在主线程) */
static gboolean
update_progress_ui(gpointer user_data)
{
    gpointer *data = user_data;
    SftpPanel *self = SFTP_PANEL(data[0]);
    guint64 bytes = GPOINTER_TO_SIZE(data[1]);
    guint64 total = GPOINTER_TO_SIZE(data[2]);
    gint64 elapsed_us = GPOINTER_TO_SIZE(data[3]);
    
    g_free(data);
    
    /* 检查UI是否已被销毁 (dispose中置NULL) */
    if (!self->progress_bar || !self->status_label) return G_SOURCE_REMOVE;
    
    double fraction = total > 0 ? (double)bytes / total : 0;
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(self->progress_bar), fraction);
    
    /* 计算速度 */
    double elapsed_sec = elapsed_us / 1000000.0;
    double speed = elapsed_sec > 0.1 ? bytes / elapsed_sec : 0;
    
    char *size_done = sftp_format_size(bytes);
    char *size_total = sftp_format_size(total);
    char *speed_str = sftp_format_size((guint64)speed);
    
    char *text = g_strdup_printf("%s / %s  [%s/s]", size_done, size_total, speed_str);
    gtk_progress_bar_set_text(GTK_PROGRESS_BAR(self->progress_bar), text);
    
    g_free(size_done);
    g_free(size_total);
    g_free(speed_str);
    g_free(text);
    
    return G_SOURCE_REMOVE;
}

/* 进度回调 */
static void
transfer_progress_callback(gsize bytes_transferred, gsize total_bytes, gpointer user_data)
{
    SftpPanel *self = SFTP_PANEL(user_data);
    
    /* 如果已由于dispose取消，不再更新UI */
    if (g_cancellable_is_cancelled(self->cancellable)) return;
    
    gint64 now = g_get_monotonic_time();
    gint64 elapsed = now - self->transfer_start_time;
    
    /* 准备传递给主线程的数据 */
    gpointer *data = g_new(gpointer, 4);
    data[0] = self;
    data[1] = GSIZE_TO_POINTER(bytes_transferred);
    data[2] = GSIZE_TO_POINTER(total_bytes);
    data[3] = GSIZE_TO_POINTER((gsize)elapsed);
    
    g_idle_add(update_progress_ui, data);
}

/* 异步传输任务数据 */
typedef struct {
    SftpPanel *panel;
    SftpClient *client;
    char *local_path;
    char *remote_path;
    guint64 file_size;
    gboolean is_upload;  /* TRUE=upload, FALSE=download */
    gint64 start_time;
} TransferTaskData;

static void
transfer_task_data_free(TransferTaskData *data)
{
    if (data) {
        g_free(data->local_path);
        g_free(data->remote_path);
        g_free(data);
    }
}

/* 异步传输完成回调 (主线程) */
static void
on_transfer_complete(GObject *source_object G_GNUC_UNUSED,
                     GAsyncResult *res,
                     gpointer user_data)
{
    TransferTaskData *data = user_data;
    SftpPanel *self = data->panel;
    
    /* 检查UI是否已被销毁 */
    if (!self->progress_bar || !self->status_label) {
        transfer_task_data_free(data);
        return;
    }
    
    GError *error = NULL;
    gboolean success = g_task_propagate_boolean(G_TASK(res), &error);
    
    /* 如果是被取消的，不做UI更新 (或者显示已取消) */
    if (g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
        g_clear_error(&error); 
        transfer_task_data_free(data);
        return;
    }
    
    gint64 elapsed = g_get_monotonic_time() - data->start_time;
    double elapsed_sec = elapsed / 1000000.0;
    
    if (success) {
        double speed = elapsed_sec > 0.1 ? data->file_size / elapsed_sec : 0;
        char *speed_str = sftp_format_size((guint64)speed);
        char *size_str = sftp_format_size(data->file_size);
        
        const char *action = data->is_upload ? _("Upload") : _("Download");
        char *msg = g_strdup_printf(_("%s completed: %s (%.1f s, average %s/s)"),
                                    action, g_path_get_basename(data->local_path), 
                                    elapsed_sec, speed_str);
        gtk_label_set_text(GTK_LABEL(self->status_label), msg);
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(self->progress_bar), 1.0);
        gtk_progress_bar_set_text(GTK_PROGRESS_BAR(self->progress_bar), _("Completed"));
        
        g_free(speed_str);
        g_free(size_str);
        g_free(msg);
        
        /* 刷新文件列表 */
        if (data->is_upload) {
            refresh_remote_list(self);
        } else {
            refresh_local_list(self);
        }
    } else {
        const char *action = data->is_upload ? _("Upload") : _("Download");
        char *msg = g_strdup_printf(_("%s failed: %s"), action, error ? error->message : _("Unknown error"));
        gtk_label_set_text(GTK_LABEL(self->status_label), msg);
        gtk_progress_bar_set_text(GTK_PROGRESS_BAR(self->progress_bar), _("Failed"));
        g_free(msg);
        g_clear_error(&error);
    }
    
    transfer_task_data_free(data);
}

/* 异步传输线程函数 */
static void
transfer_thread_func(GTask *task,
                     gpointer source_object G_GNUC_UNUSED,
                     gpointer task_data,
                     GCancellable *cancellable)
{
    TransferTaskData *data = task_data;
    GError *error = NULL;
    gboolean result;
    
    if (data->is_upload) {
        result = sftp_client_upload(data->client, data->local_path, data->remote_path,
                                    transfer_progress_callback, data->panel, cancellable, &error);
    } else {
        result = sftp_client_download(data->client, data->remote_path, data->local_path,
                                      transfer_progress_callback, data->panel, cancellable, &error);
    }
    
    if (result) {
        g_task_return_boolean(task, TRUE);
    } else {
        g_task_return_error(task, error);
    }
}

/* 上传按钮 */
static void
on_upload_clicked(GtkButton *btn G_GNUC_UNUSED, gpointer user_data)
{
    SftpPanel *self = SFTP_PANEL(user_data);
    
    if (!self->client || !sftp_client_is_connected(self->client)) {
        gtk_label_set_text(GTK_LABEL(self->status_label), _("Error: not connected to SFTP"));
        return;
    }
    
    GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(self->local_list_box));
    if (!row) {
        gtk_label_set_text(GTK_LABEL(self->status_label), _("Select a file to upload on the left"));
        return;
    }
    
    LocalFileInfo *info = g_object_get_data(G_OBJECT(row), "file-info");
    if (!info || info->is_dir) {
        gtk_label_set_text(GTK_LABEL(self->status_label), _("Select a file only; directory uploads are not supported"));
        return;
    }
    
    /* 准备异步任务数据 */
    TransferTaskData *data = g_new0(TransferTaskData, 1);
    data->panel = self;
    data->client = self->client;
    data->local_path = g_strdup(info->full_path);
    data->remote_path = g_build_filename(self->remote_path, info->name, NULL);
    data->file_size = info->size;
    data->is_upload = TRUE;
    data->start_time = g_get_monotonic_time();
    
    /* 记录开始时间 */
    self->transfer_start_time = data->start_time;
    
    /* 显示进度条 */
    gtk_widget_set_visible(self->progress_bar, TRUE);
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(self->progress_bar), 0);
    gtk_progress_bar_set_text(GTK_PROGRESS_BAR(self->progress_bar), _("Preparing upload..."));
    gtk_label_set_text(GTK_LABEL(self->status_label), _("Uploading..."));
    
    /* 创建并运行异步任务 */
    GTask *task = g_task_new(self, self->cancellable, on_transfer_complete, data);
    g_task_set_task_data(task, data, NULL); /* data在回调中释放 */
    g_task_run_in_thread(task, transfer_thread_func);
    g_object_unref(task);
}

/* 下载按钮 */
static void
on_download_clicked(GtkButton *btn G_GNUC_UNUSED, gpointer user_data)
{
    SftpPanel *self = SFTP_PANEL(user_data);
    
    if (!self->client || !sftp_client_is_connected(self->client)) {
        gtk_label_set_text(GTK_LABEL(self->status_label), _("Error: not connected to SFTP"));
        return;
    }
    
    GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(self->remote_list_box));
    if (!row) {
        gtk_label_set_text(GTK_LABEL(self->status_label), _("Select a file to download on the right"));
        return;
    }
    
    SftpFileInfo *info = g_object_get_data(G_OBJECT(row), "file-info");
    if (!info || info->is_dir) {
        gtk_label_set_text(GTK_LABEL(self->status_label), _("Select a file only; directory downloads are not supported"));
        return;
    }
    
    /* 准备异步任务数据 */
    TransferTaskData *data = g_new0(TransferTaskData, 1);
    data->panel = self;
    data->client = self->client;
    data->local_path = g_build_filename(self->local_path, info->name, NULL);
    data->remote_path = g_strdup(info->full_path);
    data->file_size = info->size;
    data->is_upload = FALSE;
    data->start_time = g_get_monotonic_time();
    
    /* 记录开始时间 */
    self->transfer_start_time = data->start_time;
    
    /* 显示进度条 */
    gtk_widget_set_visible(self->progress_bar, TRUE);
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(self->progress_bar), 0);
    gtk_progress_bar_set_text(GTK_PROGRESS_BAR(self->progress_bar), _("Preparing download..."));
    gtk_label_set_text(GTK_LABEL(self->status_label), _("Downloading..."));
    
    /* 创建并运行异步任务 */
    GTask *task = g_task_new(self, self->cancellable, on_transfer_complete, data);
    g_task_set_task_data(task, data, NULL);
    g_task_run_in_thread(task, transfer_thread_func);
    g_object_unref(task);
}

/* Public API */
GtkWidget *
sftp_panel_new(void)
{
    return g_object_new(SFTP_PANEL_TYPE, NULL);
}

gboolean
sftp_panel_connect(SftpPanel *self, ssh_session session, GError **error)
{
    g_return_val_if_fail(SFTP_IS_PANEL(self), FALSE);
    
    sftp_panel_disconnect(self);
    
    self->client = sftp_client_new(session);
    if (!sftp_client_connect(self->client, error)) {
        sftp_client_free(self->client);
        self->client = NULL;
        return FALSE;
    }
    
    /* 默认路径 */
    g_free(self->remote_path);
    self->remote_path = g_strdup("/home");
    
    refresh_remote_list(self);
    gtk_label_set_text(GTK_LABEL(self->status_label), _("SFTP connected. Select a file and click an arrow to transfer it"));
    
    return TRUE;
}

void
sftp_panel_disconnect(SftpPanel *self)
{
    if (!self) return;
    
    if (self->client) {
        sftp_client_free(self->client);
        self->client = NULL;
    }
    
    /* 关闭独立的SSH连接 */
    if (self->own_session) {
        ssh_disconnect(self->own_session);
        ssh_free(self->own_session);
        self->own_session = NULL;
    }
    
    if (self->status_label) {
        gtk_label_set_text(GTK_LABEL(self->status_label), _("Disconnected"));
    }
}

gboolean
sftp_panel_connect_with_credentials(SftpPanel *self,
                                    const char *host,
                                    int port,
                                    const char *username,
                                    const char *password,
                                    GError **error)
{
    g_return_val_if_fail(SFTP_IS_PANEL(self), FALSE);
    g_return_val_if_fail(host != NULL && username != NULL, FALSE);
    
    sftp_panel_disconnect(self);
    
    /* 创建新的SSH会话 */
    self->own_session = ssh_new();
    if (!self->own_session) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "%s", _("Unable to create SSH session"));
        return FALSE;
    }
    
    /* 设置SSH选项 */
    ssh_options_set(self->own_session, SSH_OPTIONS_HOST, host);
    ssh_options_set(self->own_session, SSH_OPTIONS_PORT, &port);
    ssh_options_set(self->own_session, SSH_OPTIONS_USER, username);
    
    /* 连接 */
    int rc = ssh_connect(self->own_session);
    if (rc != SSH_OK) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, 
                    "%s: %s", _("SSH connection failed"), ssh_get_error(self->own_session));
        ssh_free(self->own_session);
        self->own_session = NULL;
        return FALSE;
    }
    
    /* 认证 */
    rc = ssh_userauth_password(self->own_session, NULL, password);
    if (rc != SSH_AUTH_SUCCESS) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "%s: %s", _("SSH authentication failed"), ssh_get_error(self->own_session));
        ssh_disconnect(self->own_session);
        ssh_free(self->own_session);
        self->own_session = NULL;
        return FALSE;
    }
    
    /* 创建SFTP客户端 */
    self->client = sftp_client_new(self->own_session);
    if (!sftp_client_connect(self->client, error)) {
        sftp_client_free(self->client);
        self->client = NULL;
        ssh_disconnect(self->own_session);
        ssh_free(self->own_session);
        self->own_session = NULL;
        return FALSE;
    }
    
    /* 默认路径 */
    g_free(self->remote_path);
    self->remote_path = g_strdup("/home");
    
    refresh_remote_list(self);
    gtk_label_set_text(GTK_LABEL(self->status_label), 
                       _("SFTP connected (separate session). Terminal and file operations can run together"));
    
    return TRUE;
}

void
sftp_panel_refresh(SftpPanel *self)
{
    g_return_if_fail(SFTP_IS_PANEL(self));
    refresh_local_list(self);
    refresh_remote_list(self);
}

const char *
sftp_panel_get_current_path(SftpPanel *self)
{
    g_return_val_if_fail(SFTP_IS_PANEL(self), NULL);
    return self->remote_path;
}

void
sftp_panel_set_current_path(SftpPanel *self, const char *path)
{
    g_return_if_fail(SFTP_IS_PANEL(self));
    g_return_if_fail(path != NULL);
    
    g_free(self->remote_path);
    self->remote_path = g_strdup(path);
    refresh_remote_list(self);
}
