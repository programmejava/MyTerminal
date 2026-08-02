/*
 * MyTerminal - 串口终端程序
 * tile_container.c - 网格平铺容器组件实现
 */

#include "tile_container.h"

struct _TileContainer {
    GtkBox parent_instance;

    GtkWidget *grid;        /* GtkGrid 布局 */
    GPtrArray *terminals;   /* 终端列表 (GtkWidget*) */
    GtkWidget *focused;     /* 当前聚焦终端 */
    int rows;               /* 当前行数 */
    int cols;               /* 当前列数 */
};

G_DEFINE_TYPE(TileContainer, tile_container, GTK_TYPE_BOX)

/* 默认行数列数 */
#define DEFAULT_ROWS 2
#define DEFAULT_COLS 2

static void tile_container_relayout(TileContainer *self);

/* 点击终端时设置为聚焦 */
static gboolean
on_terminal_pressed(GtkGestureClick *gesture,
                    int n_press G_GNUC_UNUSED,
                    double x G_GNUC_UNUSED,
                    double y G_GNUC_UNUSED,
                    gpointer user_data)
{
    TileContainer *self = MY_TILE_CONTAINER(user_data);
    GtkWidget *widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture));
    if (widget && self->focused != widget) {
        tile_container_set_focused(self, widget);
    }
    return FALSE;
}

/* 为终端添加点击聚焦控制器 */
static void
attach_focus_controller(TileContainer *self, GtkWidget *terminal)
{
    GtkGesture *click = gtk_gesture_click_new();
    g_signal_connect(click, "pressed", G_CALLBACK(on_terminal_pressed), self);
    gtk_widget_add_controller(terminal, GTK_EVENT_CONTROLLER(click));
}

static void
tile_container_dispose(GObject *object)
{
    TileContainer *self = MY_TILE_CONTAINER(object);

    if (self->terminals) {
        /* 释放数组持有的每个终端的引用 */
        for (guint i = 0; i < self->terminals->len; i++) {
            GtkWidget *term = g_ptr_array_index(self->terminals, i);
            if (term) g_object_unref(term);
        }
        g_ptr_array_free(self->terminals, TRUE);
        self->terminals = NULL;
    }

    G_OBJECT_CLASS(tile_container_parent_class)->dispose(object);
}

static void
tile_container_class_init(TileContainerClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->dispose = tile_container_dispose;
}

static void
tile_container_init(TileContainer *self)
{
    self->terminals = g_ptr_array_new();
    self->focused = NULL;
    self->rows = DEFAULT_ROWS;
    self->cols = DEFAULT_COLS;

    self->grid = gtk_grid_new();
    gtk_widget_set_hexpand(self->grid, TRUE);
    gtk_widget_set_vexpand(self->grid, TRUE);
    gtk_box_append(GTK_BOX(self), self->grid);
}

GtkWidget *
tile_container_new(void)
{
    return g_object_new(TILE_CONTAINER_TYPE, NULL);
}

gboolean
tile_container_is_tiled(TileContainer *self)
{
    g_return_val_if_fail(MY_IS_TILE_CONTAINER(self), FALSE);
    return self->terminals->len > 0;
}

int
tile_container_get_capacity(TileContainer *self)
{
    g_return_val_if_fail(MY_IS_TILE_CONTAINER(self), 0);
    return self->rows * self->cols;
}

gboolean
tile_container_is_full(TileContainer *self)
{
    g_return_val_if_fail(MY_IS_TILE_CONTAINER(self), TRUE);
    return self->terminals->len >= (guint)(self->rows * self->cols);
}

int
tile_container_get_terminal_count(TileContainer *self)
{
    g_return_val_if_fail(MY_IS_TILE_CONTAINER(self), 0);
    return self->terminals->len;
}

/* 重新把终端放进网格 */
static void
tile_container_relayout(TileContainer *self)
{
    /* 先移除所有格子 */
    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(self->grid)) != NULL) {
        gtk_grid_remove(GTK_GRID(self->grid), child);
    }

    for (guint i = 0; i < self->terminals->len; i++) {
        GtkWidget *term = g_ptr_array_index(self->terminals, i);
        int row = i / self->cols;
        int col = i % self->cols;

        gtk_grid_attach(GTK_GRID(self->grid), term, col, row, 1, 1);
        gtk_widget_set_hexpand(term, TRUE);
        gtk_widget_set_vexpand(term, TRUE);
        gtk_widget_set_visible(term, TRUE);
    }
}

void
tile_container_set_preset(TileContainer *self, int rows, int cols)
{
    g_return_if_fail(MY_IS_TILE_CONTAINER(self));
    if (rows <= 0) rows = DEFAULT_ROWS;
    if (cols <= 0) cols = DEFAULT_COLS;
    if (rows > 4) rows = 4;
    if (cols > 4) cols = 4;

    self->rows = rows;
    self->cols = cols;
    tile_container_relayout(self);
}

gboolean
tile_container_add_terminal(TileContainer *self, GtkWidget *terminal)
{
    g_return_val_if_fail(MY_IS_TILE_CONTAINER(self), FALSE);
    g_return_val_if_fail(GTK_IS_WIDGET(terminal), FALSE);

    /* 若已满，自动扩展一列（行列数+1 列），即 cols+1 */
    if (self->terminals->len >= (guint)(self->rows * self->cols)) {
        if (self->cols < 4) {
            self->cols += 1;
        } else if (self->rows < 4) {
            self->rows += 1;
        } else {
            g_warning("Tile container reached max grid (4x4)");
            return FALSE;
        }
    }

    g_ptr_array_add(self->terminals, g_object_ref(terminal));
    attach_focus_controller(self, terminal);

    tile_container_relayout(self);

    if (!self->focused) {
        tile_container_set_focused(self, terminal);
    }

    return TRUE;
}

gboolean
tile_container_remove_terminal(TileContainer *self, GtkWidget *terminal)
{
    g_return_val_if_fail(MY_IS_TILE_CONTAINER(self), FALSE);
    g_return_val_if_fail(GTK_IS_WIDGET(terminal), FALSE);

    int idx = -1;
    for (guint i = 0; i < self->terminals->len; i++) {
        if (g_ptr_array_index(self->terminals, i) == terminal) {
            idx = (int)i;
            break;
        }
    }
    if (idx < 0) return FALSE;

    gtk_grid_remove(GTK_GRID(self->grid), terminal);
    /* 数组持有引用，移除时释放 */
    g_object_unref(terminal);
    g_ptr_array_remove_index(self->terminals, idx);

    if (self->focused == terminal) {
        self->focused = self->terminals->len > 0 ?
            g_ptr_array_index(self->terminals, 0) : NULL;
    }

    tile_container_relayout(self);
    return TRUE;
}

GPtrArray *
tile_container_get_terminals(TileContainer *self)
{
    g_return_val_if_fail(MY_IS_TILE_CONTAINER(self), NULL);
    GPtrArray *out = g_ptr_array_new();
    for (guint i = 0; i < self->terminals->len; i++) {
        g_ptr_array_add(out, g_ptr_array_index(self->terminals, i));
    }
    return out;
}

GtkWidget *
tile_container_get_focused(TileContainer *self)
{
    g_return_val_if_fail(MY_IS_TILE_CONTAINER(self), NULL);
    return self->focused;
}

void
tile_container_set_focused(TileContainer *self, GtkWidget *terminal)
{
    g_return_if_fail(MY_IS_TILE_CONTAINER(self));

    /* 更新聚焦样式：给聚焦终端加 CSS 类 */
    if (self->focused) {
        gtk_widget_remove_css_class(self->focused, "tile-focused");
    }
    self->focused = terminal;
    if (terminal && gtk_widget_get_parent(terminal) == self->grid) {
        gtk_widget_add_css_class(terminal, "tile-focused");
        if (GTK_IS_WIDGET(terminal)) {
            gtk_widget_grab_focus(terminal);
        }
    }
}
