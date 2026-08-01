/*
 * MyTerminal - 串口终端程序
 * dialog_utils.c - 对话框布局辅助函数
 */

#include "dialog_utils.h"

void
dialog_utils_set_adaptive_default_size(GtkWindow *window,
                                       GtkWindow *parent,
                                       int desired_width,
                                       int desired_height)
{
    g_return_if_fail(GTK_IS_WINDOW(window));

    int width = desired_width;
    int height = desired_height;

    GdkDisplay *display = gtk_widget_get_display(GTK_WIDGET(window));
    if (!display && parent) {
        display = gtk_widget_get_display(GTK_WIDGET(parent));
    }

    GdkMonitor *monitor = NULL;
    gboolean owns_monitor_ref = FALSE;
    if (display && parent && GTK_IS_NATIVE(parent)) {
        GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(parent));
        if (surface) {
            monitor = gdk_display_get_monitor_at_surface(display, surface);
        }
    }

    if (!monitor && display) {
        GListModel *monitors = gdk_display_get_monitors(display);
        if (monitors && g_list_model_get_n_items(monitors) > 0) {
            monitor = GDK_MONITOR(g_list_model_get_item(monitors, 0));
            owns_monitor_ref = (monitor != NULL);
        }
    }

    if (GDK_IS_MONITOR(monitor)) {
        GdkRectangle geometry;
        gdk_monitor_get_geometry(monitor, &geometry);

        width = MIN(desired_width, MAX(320, geometry.width - 32));
        height = MIN(desired_height, MAX(240, geometry.height - 64));
    }

    if (owns_monitor_ref) {
        g_object_unref(monitor);
    }

    gtk_window_set_default_size(window, width, height);
}