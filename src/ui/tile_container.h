/*
 * MyTerminal - 串口终端程序
 * tile_container.h - 网格平铺容器组件
 *
 * 将多个终端以 R×C 网格形式平铺显示。
 * 支持预设网格 (2×2, 2×3, 3×3 等)，并在终端数量超过当前容量时自动扩展一行/列。
 */

#ifndef MY_TERMINAL_TILE_CONTAINER_H
#define MY_TERMINAL_TILE_CONTAINER_H

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define TILE_CONTAINER_TYPE (tile_container_get_type())
G_DECLARE_FINAL_TYPE(TileContainer, tile_container, MY, TILE_CONTAINER, GtkBox)

/* 网格预设 */
typedef enum {
    TILE_NONE = 0,   /* 未平铺 */
    TILE_2X2 = 4,    /* 2×2 */
    TILE_2X3 = 6,    /* 2×3 */
    TILE_3X2 = 6,    /* 3×2 */
    TILE_3X3 = 9     /* 3×3 */
} TilePreset;

/* 创建平铺容器（初始无终端） */
GtkWidget *tile_container_new(void);

/* 设置网格预设（行列数）。预设变更时重排已有终端。 */
void tile_container_set_preset(TileContainer *self, int rows, int cols);

/* 向网格中添加一个终端 widget。若网格已满则自动扩展一行/列。
 * 返回是否成功。 */
gboolean tile_container_add_terminal(TileContainer *self, GtkWidget *terminal);

/* 移除指定终端（取消平铺某格），返回是否成功。 */
gboolean tile_container_remove_terminal(TileContainer *self, GtkWidget *terminal);

/* 移除所有终端并清空数组。不释放终端引用（所有权转移给调用方）。
 * 调用方负责重新挂载或释放。 */
void tile_container_clear(TileContainer *self);

/* 获取当前终端数量 */
int tile_container_get_terminal_count(TileContainer *self);

/* 获取全部终端 (GPtrArray of GtkWidget*)，调用者用后需 g_ptr_array_free(array, TRUE) */
GPtrArray *tile_container_get_terminals(TileContainer *self);

/* 获取当前聚焦的终端 */
GtkWidget *tile_container_get_focused(TileContainer *self);

/* 设置聚焦终端 */
void tile_container_set_focused(TileContainer *self, GtkWidget *terminal);

/* 当前网格容量 (rows*cols) */
int tile_container_get_capacity(TileContainer *self);

/* 是否已满 */
gboolean tile_container_is_full(TileContainer *self);

/* 是否处于平铺模式 */
gboolean tile_container_is_tiled(TileContainer *self);

/* 聚焦终端变化信号（参数为新聚焦的终端 widget 或 NULL） */
#define TILE_CONTAINER_SIGNAL_FOCUSED_CHANGED "focused-changed"

G_END_DECLS

#endif /* MY_TERMINAL_TILE_CONTAINER_H */
