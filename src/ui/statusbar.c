/*
 * MyTerminal - 串口终端程序
 * statusbar.c - 状态栏实现
 */

#include "statusbar.h"

#include "../i18n.h"

struct _Statusbar {
    GtkBox parent_instance;
    
    GtkWidget *status_icon;
    GtkWidget *status_label;
    GtkWidget *connection_label;
    GtkWidget *rx_label;
    GtkWidget *tx_label;
    GtkWidget *log_label;
    
    guint64 rx_count;
    guint64 tx_count;
    gboolean logging;
    const char *current_status;
};

G_DEFINE_TYPE(Statusbar, statusbar, GTK_TYPE_BOX)

/* 创建分隔符 */
static GtkWidget *
create_separator(void)
{
    GtkWidget *separator = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
    gtk_widget_set_margin_start(separator, 5);
    gtk_widget_set_margin_end(separator, 5);
    return separator;
}

static void
statusbar_init(Statusbar *self)
{
    gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_set_margin_start(GTK_WIDGET(self), 6);
    gtk_widget_set_margin_end(GTK_WIDGET(self), 6);
    gtk_widget_set_margin_top(GTK_WIDGET(self), 2);
    gtk_widget_set_margin_bottom(GTK_WIDGET(self), 2);
    
    /* 添加CSS样式 */
    gtk_widget_add_css_class(GTK_WIDGET(self), "statusbar");
    
    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_string(provider,
        ".statusbar {"
        "    background: @theme_bg_color;"
        "    border-top: 1px solid @borders;"
        "    padding: 1px 2px;"
        "    font-size: 8.5pt;"
        "}"
        ".status-connected {"
        "    color: #2ecc71;"
        "}"
        ".status-disconnected {"
        "    color: #e74c3c;"
        "}"
        ".status-connecting {"
        "    color: #f39c12;"
        "}"
        ".log-enabled {"
        "    color: #3498db;"
        "}"
        ".log-disabled {"
        "    color: @theme_fg_color;"
        "}");
    
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
    
    /* 状态图标 */
    self->status_icon = gtk_image_new_from_icon_name("network-offline-symbolic");
    gtk_box_append(GTK_BOX(self), self->status_icon);
    
    /* 状态文本 */
    self->status_label = gtk_label_new(_("Disconnected"));
    gtk_widget_set_margin_start(self->status_label, 4);
    gtk_box_append(GTK_BOX(self), self->status_label);
    
    /* 分隔符 */
    gtk_box_append(GTK_BOX(self), create_separator());
    
    /* 连接信息 */
    self->connection_label = gtk_label_new("---");
    gtk_box_append(GTK_BOX(self), self->connection_label);
    
    /* 分隔符 */
    gtk_box_append(GTK_BOX(self), create_separator());
    
    /* RX计数 */
    self->rx_label = gtk_label_new("RX: 0");
    gtk_widget_add_css_class(self->rx_label, "dim-label");
    gtk_box_append(GTK_BOX(self), self->rx_label);
    
    /* 分隔符 */
    gtk_box_append(GTK_BOX(self), create_separator());
    
    /* TX计数 */
    self->tx_label = gtk_label_new("TX: 0");
    gtk_widget_add_css_class(self->tx_label, "dim-label");
    gtk_box_append(GTK_BOX(self), self->tx_label);
    
    /* 分隔符 */
    gtk_box_append(GTK_BOX(self), create_separator());
    
    /* 日志状态 */
    self->log_label = gtk_label_new(_("Log: OFF"));
    gtk_widget_add_css_class(self->log_label, "log-disabled");
    gtk_box_append(GTK_BOX(self), self->log_label);
    
    /* 初始化计数 */
    self->rx_count = 0;
    self->tx_count = 0;
    self->logging = FALSE;
    self->current_status = STATUSBAR_STATUS_DISCONNECTED;
}

static void
statusbar_class_init(StatusbarClass *klass G_GNUC_UNUSED)
{
}

GtkWidget *
statusbar_new(void)
{
    return g_object_new(STATUSBAR_TYPE, NULL);
}

void
statusbar_set_status(Statusbar *self, const char *status)
{
    const char *label = status;
    
    /* 根据状态更新图标和颜色 */
    if (g_strcmp0(status, STATUSBAR_STATUS_CONNECTED) == 0) {
        label = _("Connected");
        gtk_image_set_from_icon_name(GTK_IMAGE(self->status_icon), "network-transmit-receive-symbolic");
        gtk_widget_remove_css_class(self->status_label, "status-disconnected");
        gtk_widget_remove_css_class(self->status_label, "status-connecting");
        gtk_widget_add_css_class(self->status_label, "status-connected");
    } else if (g_strcmp0(status, STATUSBAR_STATUS_CONNECTING) == 0) {
        label = _("Connecting..." );
        gtk_image_set_from_icon_name(GTK_IMAGE(self->status_icon), "network-idle-symbolic");
        gtk_widget_remove_css_class(self->status_label, "status-connected");
        gtk_widget_remove_css_class(self->status_label, "status-disconnected");
        gtk_widget_add_css_class(self->status_label, "status-connecting");
    } else {
        if (!label || g_strcmp0(status, STATUSBAR_STATUS_DISCONNECTED) == 0) {
            label = _("Disconnected");
        }
        gtk_image_set_from_icon_name(GTK_IMAGE(self->status_icon), "network-offline-symbolic");
        gtk_widget_remove_css_class(self->status_label, "status-connected");
        gtk_widget_remove_css_class(self->status_label, "status-connecting");
        gtk_widget_add_css_class(self->status_label, "status-disconnected");
    }

    self->current_status = status;
    gtk_label_set_text(GTK_LABEL(self->status_label), label);
}

void
statusbar_set_connection_info(Statusbar *self, const char *info)
{
    gtk_label_set_text(GTK_LABEL(self->connection_label), info ? info : "---");
}

void
statusbar_set_rx_count(Statusbar *self, guint64 count)
{
    self->rx_count = count;
    char *text = g_strdup_printf("RX: %" G_GUINT64_FORMAT, count);
    gtk_label_set_text(GTK_LABEL(self->rx_label), text);
    g_free(text);
}

void
statusbar_set_tx_count(Statusbar *self, guint64 count)
{
    self->tx_count = count;
    char *text = g_strdup_printf("TX: %" G_GUINT64_FORMAT, count);
    gtk_label_set_text(GTK_LABEL(self->tx_label), text);
    g_free(text);
}

void
statusbar_set_logging(Statusbar *self, gboolean enabled)
{
    self->logging = enabled;
    gtk_label_set_text(GTK_LABEL(self->log_label), enabled ? _("Log: ON") : _("Log: OFF"));
    
    if (enabled) {
        gtk_widget_remove_css_class(self->log_label, "log-disabled");
        gtk_widget_add_css_class(self->log_label, "log-enabled");
    } else {
        gtk_widget_remove_css_class(self->log_label, "log-enabled");
        gtk_widget_add_css_class(self->log_label, "log-disabled");
    }
}

void
statusbar_refresh_texts(Statusbar *self)
{
    if (!self) return;

    statusbar_set_status(self, self->current_status ? self->current_status : STATUSBAR_STATUS_DISCONNECTED);
    statusbar_set_logging(self, self->logging);
    statusbar_set_rx_count(self, self->rx_count);
    statusbar_set_tx_count(self, self->tx_count);
}

void
statusbar_reset_counts(Statusbar *self)
{
    statusbar_set_rx_count(self, 0);
    statusbar_set_tx_count(self, 0);
}
