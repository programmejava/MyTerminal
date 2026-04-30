/*
 * MyTerminal - 串口终端程序
 * split_container.c - 分屏容器组件实现
 */

#include "split_container.h"

struct _SplitContainer {
    GtkWidget parent_instance;
    
    SplitDirection direction;
    GtkWidget *paned;           /* GtkPaned when split, NULL otherwise */
    GtkWidget *content;         /* Direct content when not split */
    GtkWidget *focused_content; /* Currently focused content widget */
    int pane_count;             /* Total pane count (recursive) */
};

G_DEFINE_TYPE(SplitContainer, split_container, GTK_TYPE_WIDGET)

/* Forward declarations */
static void split_container_dispose(GObject *object);
static int count_panes_recursive(GtkWidget *widget);

static void
split_container_class_init(SplitContainerClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS(klass);
    
    object_class->dispose = split_container_dispose;
    
    /* Set layout manager for proper sizing */
    gtk_widget_class_set_layout_manager_type(widget_class, GTK_TYPE_BIN_LAYOUT);
}

static void
split_container_init(SplitContainer *self)
{
    self->direction = SPLIT_NONE;
    self->paned = NULL;
    self->content = NULL;
    self->focused_content = NULL;
    self->pane_count = 1;
}

static void
split_container_dispose(GObject *object)
{
    SplitContainer *self = SPLIT_CONTAINER(object);
    
    /* Unparent children */
    if (self->paned) {
        gtk_widget_unparent(self->paned);
        self->paned = NULL;
    }
    if (self->content) {
        gtk_widget_unparent(self->content);
        self->content = NULL;
    }
    
    G_OBJECT_CLASS(split_container_parent_class)->dispose(object);
}

/* Count total panes recursively */
static int
count_panes_recursive(GtkWidget *widget)
{
    if (SPLIT_IS_CONTAINER(widget)) {
        SplitContainer *sc = SPLIT_CONTAINER(widget);
        if (sc->direction == SPLIT_NONE) {
            return 1;
        } else {
            int first = count_panes_recursive(
                gtk_paned_get_start_child(GTK_PANED(sc->paned)));
            int second = count_panes_recursive(
                gtk_paned_get_end_child(GTK_PANED(sc->paned)));
            return first + second;
        }
    }
    /* If it's a terminal or other content, count as 1 */
    return 1;
}

/* Create new split container */
GtkWidget *
split_container_new(GtkWidget *initial_content)
{
    SplitContainer *self = g_object_new(SPLIT_CONTAINER_TYPE, NULL);
    
    if (initial_content) {
        self->content = initial_content;
        gtk_widget_set_parent(initial_content, GTK_WIDGET(self));
        self->focused_content = initial_content;
    }
    
    return GTK_WIDGET(self);
}

/* Split the container */
gboolean
split_container_split(SplitContainer *self,
                      SplitDirection direction,
                      GtkWidget *new_content)
{
    g_return_val_if_fail(SPLIT_IS_CONTAINER(self), FALSE);
    g_return_val_if_fail(direction != SPLIT_NONE, FALSE);
    g_return_val_if_fail(GTK_IS_WIDGET(new_content), FALSE);
    
    /* Check if already at max panes */
    int current_count = count_panes_recursive(GTK_WIDGET(self));
    if (current_count >= SPLIT_MAX_PANES) {
        g_warning("Maximum pane count (%d) reached", SPLIT_MAX_PANES);
        return FALSE;
    }
    
    /* If already split, find the focused container and split that */
    if (self->direction != SPLIT_NONE && self->paned) {
        /* Find which child contains the focused content */
        GtkWidget *start = gtk_paned_get_start_child(GTK_PANED(self->paned));
        GtkWidget *end = gtk_paned_get_end_child(GTK_PANED(self->paned));
        
        if (SPLIT_IS_CONTAINER(start)) {
            SplitContainer *start_sc = SPLIT_CONTAINER(start);
            if (start_sc->focused_content == self->focused_content ||
                (start_sc->direction != SPLIT_NONE)) {
                return split_container_split(start_sc, direction, new_content);
            }
        }
        if (SPLIT_IS_CONTAINER(end)) {
            SplitContainer *end_sc = SPLIT_CONTAINER(end);
            return split_container_split(end_sc, direction, new_content);
        }
        return FALSE;
    }
    
    /* Not split yet - create the split */
    GtkWidget *old_content = self->content;
    
    /* Unparent old content */
    if (old_content) {
        gtk_widget_unparent(old_content);
        self->content = NULL;
    }
    
    /* Create GtkPaned */
    self->paned = gtk_paned_new(direction == SPLIT_HORIZONTAL ?
                                GTK_ORIENTATION_HORIZONTAL :
                                GTK_ORIENTATION_VERTICAL);
    gtk_widget_set_parent(self->paned, GTK_WIDGET(self));
    
    /* Wrap old content in a new SplitContainer */
    GtkWidget *first_container = split_container_new(old_content);
    GtkWidget *second_container = split_container_new(new_content);
    
    gtk_paned_set_start_child(GTK_PANED(self->paned), first_container);
    gtk_paned_set_end_child(GTK_PANED(self->paned), second_container);
    
    /* Make both resize equally */
    gtk_paned_set_resize_start_child(GTK_PANED(self->paned), TRUE);
    gtk_paned_set_resize_end_child(GTK_PANED(self->paned), TRUE);
    gtk_paned_set_shrink_start_child(GTK_PANED(self->paned), FALSE);
    gtk_paned_set_shrink_end_child(GTK_PANED(self->paned), FALSE);
    
    /* Set position to middle */
    gtk_paned_set_position(GTK_PANED(self->paned), -1); /* Auto */
    
    self->direction = direction;
    self->focused_content = new_content;
    self->pane_count = count_panes_recursive(GTK_WIDGET(self));
    
    return TRUE;
}

/* Unsplit - remove a child and collapse */
gboolean
split_container_unsplit(SplitContainer *self, GtkWidget *child_to_remove)
{
    g_return_val_if_fail(SPLIT_IS_CONTAINER(self), FALSE);
    
    if (self->direction == SPLIT_NONE) {
        /* Not split, nothing to do */
        return FALSE;
    }
    
    if (!self->paned) return FALSE;
    
    GtkWidget *start = gtk_paned_get_start_child(GTK_PANED(self->paned));
    GtkWidget *end = gtk_paned_get_end_child(GTK_PANED(self->paned));
    
    GtkWidget *remaining = NULL;
    
    /* Find which side to keep */
    if (SPLIT_IS_CONTAINER(start)) {
        SplitContainer *start_sc = SPLIT_CONTAINER(start);
        if (start_sc->content == child_to_remove ||
            start_sc->focused_content == child_to_remove) {
            remaining = end;
        }
    }
    if (!remaining && SPLIT_IS_CONTAINER(end)) {
        SplitContainer *end_sc = SPLIT_CONTAINER(end);
        if (end_sc->content == child_to_remove ||
            end_sc->focused_content == child_to_remove) {
            remaining = start;
        }
    }
    
    if (!remaining) {
        /* Try recursive unsplit */
        if (SPLIT_IS_CONTAINER(start) &&
            split_container_unsplit(SPLIT_CONTAINER(start), child_to_remove)) {
            return TRUE;
        }
        if (SPLIT_IS_CONTAINER(end) &&
            split_container_unsplit(SPLIT_CONTAINER(end), child_to_remove)) {
            return TRUE;
        }
        return FALSE;
    }
    
    /* Extract the content from remaining container */
    GtkWidget *remaining_content = NULL;
    if (SPLIT_IS_CONTAINER(remaining)) {
        SplitContainer *remaining_sc = SPLIT_CONTAINER(remaining);
        if (remaining_sc->direction == SPLIT_NONE && remaining_sc->content) {
            remaining_content = remaining_sc->content;
            gtk_widget_unparent(remaining_content);
            remaining_sc->content = NULL;
        }
    }
    
    /* Remove paned */
    gtk_widget_unparent(self->paned);
    self->paned = NULL;
    self->direction = SPLIT_NONE;
    
    /* Set the remaining content */
    if (remaining_content) {
        self->content = remaining_content;
        gtk_widget_set_parent(remaining_content, GTK_WIDGET(self));
        self->focused_content = remaining_content;
    }
    
    self->pane_count = count_panes_recursive(GTK_WIDGET(self));
    
    return TRUE;
}

/* Get focused content */
GtkWidget *
split_container_get_focused_content(SplitContainer *self)
{
    g_return_val_if_fail(SPLIT_IS_CONTAINER(self), NULL);
    return self->focused_content;
}

/* Set focused content */
void
split_container_set_focused_content(SplitContainer *self, GtkWidget *content)
{
    g_return_if_fail(SPLIT_IS_CONTAINER(self));
    self->focused_content = content;
}

/* Get direction */
SplitDirection
split_container_get_direction(SplitContainer *self)
{
    g_return_val_if_fail(SPLIT_IS_CONTAINER(self), SPLIT_NONE);
    return self->direction;
}

/* Get first child */
GtkWidget *
split_container_get_first_child(SplitContainer *self)
{
    g_return_val_if_fail(SPLIT_IS_CONTAINER(self), NULL);
    
    if (self->direction == SPLIT_NONE) {
        return self->content;
    }
    if (self->paned) {
        return gtk_paned_get_start_child(GTK_PANED(self->paned));
    }
    return NULL;
}

/* Get second child */
GtkWidget *
split_container_get_second_child(SplitContainer *self)
{
    g_return_val_if_fail(SPLIT_IS_CONTAINER(self), NULL);
    
    if (self->direction == SPLIT_NONE) {
        return NULL; /* No second child when not split */
    }
    if (self->paned) {
        return gtk_paned_get_end_child(GTK_PANED(self->paned));
    }
    return NULL;
}

/* Get all contents recursively */
static void
collect_contents_recursive(GtkWidget *widget, GPtrArray *contents)
{
    if (SPLIT_IS_CONTAINER(widget)) {
        SplitContainer *sc = SPLIT_CONTAINER(widget);
        if (sc->direction == SPLIT_NONE) {
            if (sc->content) {
                g_ptr_array_add(contents, sc->content);
            }
        } else if (sc->paned) {
            collect_contents_recursive(
                gtk_paned_get_start_child(GTK_PANED(sc->paned)), contents);
            collect_contents_recursive(
                gtk_paned_get_end_child(GTK_PANED(sc->paned)), contents);
        }
    } else {
        g_ptr_array_add(contents, widget);
    }
}

GPtrArray *
split_container_get_all_contents(SplitContainer *self)
{
    g_return_val_if_fail(SPLIT_IS_CONTAINER(self), NULL);
    
    GPtrArray *contents = g_ptr_array_new();
    collect_contents_recursive(GTK_WIDGET(self), contents);
    return contents;
}
