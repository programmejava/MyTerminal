/*
 * MyTerminal - 串口终端程序
 * split_container.h - 分屏容器组件
 */

#ifndef SPLIT_CONTAINER_H
#define SPLIT_CONTAINER_H

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define SPLIT_CONTAINER_TYPE (split_container_get_type())
G_DECLARE_FINAL_TYPE(SplitContainer, split_container, SPLIT, CONTAINER, GtkWidget)

/* 分屏方向 */
typedef enum {
    SPLIT_NONE,
    SPLIT_HORIZONTAL,  /* 水平分割 (左右) */
    SPLIT_VERTICAL     /* 垂直分割 (上下) */
} SplitDirection;

/* 创建新的分屏容器，包含初始的终端widget */
GtkWidget *split_container_new(GtkWidget *initial_content);

/* 分割当前容器 */
gboolean split_container_split(SplitContainer *self,
                               SplitDirection direction,
                               GtkWidget *new_content);

/* 取消分割，移除指定的子内容 */
gboolean split_container_unsplit(SplitContainer *self, GtkWidget *child_to_remove);

/* 获取当前焦点所在的内容widget */
GtkWidget *split_container_get_focused_content(SplitContainer *self);

/* 设置焦点内容 */
void split_container_set_focused_content(SplitContainer *self, GtkWidget *content);

/* 获取分屏方向 */
SplitDirection split_container_get_direction(SplitContainer *self);

/* 获取子容器/内容 */
GtkWidget *split_container_get_first_child(SplitContainer *self);
GtkWidget *split_container_get_second_child(SplitContainer *self);

/* 获取所有终端内容widgets (递归) */
GPtrArray *split_container_get_all_contents(SplitContainer *self);

/* 最大分屏数量 */
#define SPLIT_MAX_PANES 4

G_END_DECLS

#endif /* SPLIT_CONTAINER_H */
