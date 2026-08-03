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

/* 根据当前终端数自适应行列，保证所有终端都能排进网格且保持平铺方向：
 * - 单列（cols==1，水平平铺）：只扩展行
 * - 单行（rows==1，垂直平铺）：只扩展列
 * - 网格：先扩列后扩行（上限 4x4） */
static void
tile_container_adapt_to_count(TileContainer *self)
{
    guint n = self->terminals->len;
    if (self->cols == 1) {
        /* 水平平铺：单列，行数自适应 */
        while ((guint)(self->rows * self->cols) < n) self->rows++;
    } else if (self->rows == 1) {
        /* 垂直平铺：单行，列数自适应 */
        while ((guint)(self->rows * self->cols) < n) self->cols++;
    } else {
        /* 网格：保持预设，超出时扩展 */
        while ((guint)(self->rows * self->cols) < n) {
            if (self->cols < 4) self->cols++;
            else if (self->rows < 4) self->rows++;
            else break;
        }
    }
}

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
        /* 逐个从 grid 移除（解除父关系，避免 "has a parent during dispose"）
         * 并释放数组持有的引用。
         * 引用构成：add_terminal 时数组 g_object_ref(+1)；grid attach 共享该引用，
         * 因此这里只 unref 一次数组引用。 */
        while (self->terminals->len > 0) {
            GtkWidget *term = g_ptr_array_index(self->terminals, 0);
            if (gtk_widget_get_parent(term) == self->grid) {
                gtk_grid_remove(GTK_GRID(self->grid), term);
            }
            g_object_unref(term);  /* 数组引用 */
            g_ptr_array_remove_index(self->terminals, 0);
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

    /* 聚焦终端变化信号 */
    g_signal_new(TILE_CONTAINER_SIGNAL_FOCUSED_CHANGED,
                 G_TYPE_FROM_CLASS(klass),
                 G_SIGNAL_RUN_FIRST,
                 0, NULL, NULL, NULL,
                 G_TYPE_NONE, 1, G_TYPE_OBJECT);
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
    /* 按当前终端数自适应，保持平铺方向 */
    tile_container_adapt_to_count(self);
    tile_container_relayout(self);
}

gboolean
tile_container_add_terminal(TileContainer *self, GtkWidget *terminal)
{
    g_return_val_if_fail(MY_IS_TILE_CONTAINER(self), FALSE);
    g_return_val_if_fail(GTK_IS_WIDGET(terminal), FALSE);

    /* 若已满，按平铺方向自动扩展：
     * - 单列（cols==1，水平平铺）：扩展行
     * - 单行（rows==1，垂直平铺）：扩展列
     * - 网格：先扩列后扩行（上限 4x4） */
    if (self->terminals->len >= (guint)(self->rows * self->cols)) {
        if (self->cols == 1 && self->rows < 16) {
            self->rows += 1;
        } else if (self->rows == 1 && self->cols < 16) {
            self->cols += 1;
        } else if (self->cols < 4) {
            self->cols += 1;
        } else if (self->rows < 4) {
            self->rows += 1;
        } else {
            g_warning("Tile container reached max grid");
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

/* 移除所有终端并清空数组。不释放终端引用（所有权转移给调用方，
 * 由调用方重新挂载或释放）。 */
void
tile_container_clear(TileContainer *self)
{
    g_return_if_fail(MY_IS_TILE_CONTAINER(self));

    while (self->terminals->len > 0) {
        GtkWidget *term = g_ptr_array_index(self->terminals, 0);
        /* 从 grid 移除（释放 grid 引用），保留数组引用转移给调用方 */
        gtk_grid_remove(GTK_GRID(self->grid), term);
        g_ptr_array_remove_index(self->terminals, 0);
    }
    self->focused = NULL;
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

    /* 通知外部聚焦变化（窗口用它切换全局控制栏） */
    g_signal_emit_by_name(self, TILE_CONTAINER_SIGNAL_FOCUSED_CHANGED, terminal);
}
