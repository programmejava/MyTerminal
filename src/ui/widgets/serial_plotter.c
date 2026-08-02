/*
 * MyTerminal - 串口终端程序
 * serial_plotter.c - 串口示波器实现
 */

#include "serial_plotter.h"
#include <math.h>

/* 默认颜色表 */
static const GdkRGBA PLOT_COLORS[] = {
    {1.0, 0.0, 0.0, 1.0}, /* 红 */
    {0.0, 1.0, 0.0, 1.0}, /* 绿 */
    {0.0, 0.0, 1.0, 1.0}, /* 蓝 */
    {1.0, 1.0, 0.0, 1.0}, /* 黄 */
    {1.0, 0.0, 1.0, 1.0}, /* 紫 */
    {0.0, 1.0, 1.0, 1.0}, /* 青 */
    {1.0, 0.5, 0.0, 1.0}, /* 橙 */
    {0.5, 0.5, 0.5, 1.0}  /* 灰 */
};

struct _SerialPlotter {
    GtkWidget parent_instance;
    GtkWidget *drawing_area;
    
    /* 通道数据列表，每个元素是一个 GArray (double) */
    GPtrArray *channels; 
    
    int history_size;
    gboolean auto_scroll;
    
    double min_y;
    double max_y;
};

G_DEFINE_TYPE(SerialPlotter, serial_plotter, GTK_TYPE_WIDGET)

static void
serial_plotter_dispose(GObject *object)
{
    SerialPlotter *self = MY_SERIAL_PLOTTER(object);
    
    if (self->channels) {
        g_ptr_array_free(self->channels, TRUE);
        self->channels = NULL;
    }
    
    if (self->drawing_area) {
        gtk_widget_unparent(self->drawing_area);
        self->drawing_area = NULL;
    }
    
    G_OBJECT_CLASS(serial_plotter_parent_class)->dispose(object);
}

static void
draw_function(GtkDrawingArea *area G_GNUC_UNUSED,
              cairo_t        *cr,
              int             width,
              int             height,
              gpointer        user_data)
{
    SerialPlotter *self = MY_SERIAL_PLOTTER(user_data);
    
    /* 绘制背景 (黑色) */
    cairo_set_source_rgb(cr, 0.1, 0.1, 0.1);
    cairo_paint(cr);
    
    if (!self->channels || self->channels->len == 0) return;
    
    /* 绘制网格 */
    cairo_set_source_rgba(cr, 0.3, 0.3, 0.3, 0.5);
    cairo_set_line_width(cr, 1.0);
    
    /* 纵向网格 (每 10% 宽度) */
    /* 横向网格 (每 10% 高度) */
    
    /* 确定Y轴范围 */
    double min_val = 1e9;
    double max_val = -1e9;
    
    // 简单的自动缩放：遍历所有当前显示的数据点
    gboolean has_data = FALSE;
    
    for (guint i = 0; i < self->channels->len; i++) {
        GArray *data = g_ptr_array_index(self->channels, i);
        for (guint j = 0; j < data->len; j++) {
            double v = g_array_index(data, double, j);
            if (v < min_val) min_val = v;
            if (v > max_val) max_val = v;
            has_data = TRUE;
        }
    }
    
    if (!has_data) {
        min_val = -10;
        max_val = 10;
    } else if (max_val == min_val) {
        min_val -= 1;
        max_val += 1;
    } else {
        /* 增加 10% 边距 */
        double range = max_val - min_val;
        min_val -= range * 0.1;
        max_val += range * 0.1;
    }
    
    /* 保存以便外部可能使用（虽然这里是局部的） */
    self->min_y = min_val;
    self->max_y = max_val;
    
    double y_range = max_val - min_val;
    
    /* 绘制波形 */
    cairo_set_line_width(cr, 1.5);
    
    for (guint i = 0; i < self->channels->len; i++) {
        GArray *data = g_ptr_array_index(self->channels, i);
        if (data->len == 0) continue;
        
        GdkRGBA color = PLOT_COLORS[i % G_N_ELEMENTS(PLOT_COLORS)];
        cairo_set_source_rgba(cr, color.red, color.green, color.blue, 1.0);
        
        double x_step;
        guint start = 0;
        guint n = data->len;

        if (self->auto_scroll) {
            /* 滚动模式：只绘制最近 history_size 个点，并均匀铺满整个宽度 */
            if (n > (guint)self->history_size) {
                start = n - self->history_size;
                n = self->history_size;
            }
            x_step = (double)width / (n > 1 ? n - 1 : 1);
        } else {
            /* 非滚动模式：固定步长，数据从左侧开始累积（不铺满、不滚动） */
            start = 0;
            n = MIN(data->len, (guint)self->history_size);
            x_step = (double)width / (self->history_size > 1 ? self->history_size - 1 : 1);
        }

        /* 特殊处理只有1个点的情况 */
        if (n == 1) {
            double val = g_array_index(data, double, start);
            double y = height - ((val - min_val) / y_range * height);
            cairo_arc(cr, 2.0, y, 3.0, 0, 2 * M_PI);
            cairo_fill(cr);
            continue;
        }

        for (guint j = 0; j < n; j++) {
            double val = g_array_index(data, double, start + j);
            double y = height - ((val - min_val) / y_range * height);
            double x = j * x_step;

            if (j == 0) {
                cairo_move_to(cr, x, y);
            } else {
                cairo_line_to(cr, x, y);
            }
        }
        cairo_stroke(cr);
    }
    
    /* 绘制图例和数值 (右上角) */
    for (guint i = 0; i < self->channels->len; i++) {
        GArray *data = g_ptr_array_index(self->channels, i);
        if (data->len > 0) {
            double last_val = g_array_index(data, double, data->len - 1);
            GdkRGBA color = PLOT_COLORS[i % G_N_ELEMENTS(PLOT_COLORS)];
            cairo_set_source_rgba(cr, color.red, color.green, color.blue, 1.0);
            
            char buf[64];
            snprintf(buf, sizeof(buf), "CH%d: %.2f", i+1, last_val);
            
            cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
            cairo_set_font_size(cr, 12);
            cairo_move_to(cr, width - 100, 20 + i * 15);
            cairo_show_text(cr, buf);
        }
    }
}

static void
serial_plotter_init(SerialPlotter *self)
{
    self->history_size = 500;
    self->auto_scroll = TRUE;
    self->channels = g_ptr_array_new_with_free_func((GDestroyNotify)g_array_unref);
    
    self->drawing_area = gtk_drawing_area_new();
    gtk_widget_set_hexpand(self->drawing_area, TRUE);
    gtk_widget_set_vexpand(self->drawing_area, TRUE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(self->drawing_area), draw_function, self, NULL);
    
    gtk_widget_set_parent(self->drawing_area, GTK_WIDGET(self));
}

static void
serial_plotter_size_allocate(GtkWidget *widget, int width, int height, int baseline)
{
    SerialPlotter *self = MY_SERIAL_PLOTTER(widget);
    
    GtkAllocation allocation;
    allocation.x = 0;
    allocation.y = 0;
    allocation.width = width;
    allocation.height = height;
    
    gtk_widget_size_allocate(self->drawing_area, &allocation, baseline);
}

static void
serial_plotter_class_init(SerialPlotterClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS(klass);
    
    object_class->dispose = serial_plotter_dispose;
    widget_class->size_allocate = serial_plotter_size_allocate;
    
    /* 自定义 Widget 通常不设置 Layout Manager，除非它是容器 */
    /* gtk_widget_class_set_layout_manager_type(widget_class, GTK_TYPE_BOX_LAYOUT); */
}

GtkWidget *
serial_plotter_new(void)
{
    return g_object_new(TYPE_SERIAL_PLOTTER, NULL);
}

void
serial_plotter_add_values(SerialPlotter *self, const double *values, int count)
{
    g_return_if_fail(MY_IS_SERIAL_PLOTTER(self));
    
    /* 确保通道数足够 */
    while (self->channels->len < (guint)count) {
        GArray *array = g_array_new(FALSE, FALSE, sizeof(double));
        g_ptr_array_add(self->channels, array);
    }
    
    /* 保持各通道等长对齐：
     * 若本次提供的通道数少于已建立的通道数，缺失通道用上一个值填充（水平延伸），
     * 避免各通道数据长度不一致导致波形 X 轴错位。 */
    for (guint i = 0; i < self->channels->len; i++) {
        GArray *data = g_ptr_array_index(self->channels, i);
        double val;
        
        if (i < (guint)count) {
            val = values[i];
        } else if (data->len > 0) {
            val = g_array_index(data, double, data->len - 1);
        } else {
            val = 0.0;
        }
        
        g_array_append_val(data, val);
        
        /* 限制长度 */
        if ((int)data->len > self->history_size) {
            g_array_remove_range(data, 0, data->len - self->history_size);
        }
    }
    
    gtk_widget_queue_draw(self->drawing_area);
}

void
serial_plotter_set_history_size(SerialPlotter *self, int size)
{
    g_return_if_fail(MY_IS_SERIAL_PLOTTER(self));
    if (size < 10) size = 10;
    self->history_size = size;
    /* TODO: truncate existing data */
}

void
serial_plotter_clear(SerialPlotter *self)
{
    g_return_if_fail(MY_IS_SERIAL_PLOTTER(self));
    if (self->channels) {
        g_ptr_array_set_size(self->channels, 0);
    }
    gtk_widget_queue_draw(self->drawing_area);
}

void
serial_plotter_set_auto_scroll(SerialPlotter *self, gboolean auto_scroll)
{
    g_return_if_fail(MY_IS_SERIAL_PLOTTER(self));
    self->auto_scroll = auto_scroll;
    gtk_widget_queue_draw(self->drawing_area);
}
