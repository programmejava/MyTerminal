/*
 * MyTerminal - 串口终端程序
 * settings_dialog.c - 终端外观设置对话框 (应用到当前终端Tab的VTE)
 */

#include "settings_dialog.h"
#include <adwaita.h>
#include "../../config/app_config.h"
#include "../../app/application.h"
#include "../../app/window.h"
#include "../../terminal/terminal_tab.h"
#include "../../i18n.h"

#ifdef HAVE_VTE
#include <vte/vte.h>
#endif

typedef struct {
    GtkWindow *parent;
    GtkWindow *window;
    TerminalTab *terminal;       /* 要应用外观的终端Tab */
    
    /* 预设颜色方案 */
    GtkWidget *theme_combo;
    
    /* 颜色设置 */
    GtkWidget *bg_color_btn;
    GtkWidget *fg_color_btn;
    GtkWidget *cursor_color_btn;
    GtkWidget *selection_color_btn;
    
    /* 字体设置 */
    GtkWidget *font_combo;
    GtkWidget *font_size_spin;
    
    /* 光标设置 */
    GtkWidget *cursor_shape_combo;
    GtkWidget *cursor_blink_check;
    
    /* 预览 */
    GtkWidget *preview_terminal;
    
    /* 应用到所有 */
    GtkWidget *apply_all_check;
    

    
} SettingsDialogData;

/* 主题定义 */
typedef struct {
    const char *name;
    const char *bg;
    const char *fg;
    const char *cursor;
    const char *selection;
} ThemePreset;

static const ThemePreset THEMES[] = {
    {"Default Dark",   "#1E1E1E", "#D4D4D4", "#AEAFAD", "#264F78"},
    {"Classic Terminal","#000000", "#00FF00", "#00FF00", "#008000"},
    {"Solarized Dark", "#002B36", "#839496", "#93A1A1", "#073642"},
    {"Solarized Light","#FDF6E3", "#657B83", "#586E75", "#EEE8D5"},
    {"Green on Black", "#000000", "#33FF00", "#33FF00", "#003300"},
    {"White on Blue",  "#000080", "#FFFFFF", "#FFFF00", "#0000B0"},
    {"Black on White", "#FFFFFF", "#000000", "#000000", "#C0C0C0"},
    {"Dracula",        "#282A36", "#F8F8F2", "#F8F8F2", "#44475A"},
    {"Tomorrow Night", "#1D1F21", "#C5C8C6", "#AEAFAD", "#373B41"},
    {"Zenburn",        "#3F3F3F", "#DCDCCC", "#DCDCCC", "#2B2B2B"},
    {"Monokai",        "#272822", "#F8F8F2", "#F8F8F2", "#49483E"},
    {"Nord",           "#2E3440", "#D8DEE9", "#D8DEE9", "#434C5E"},
    {"Custom",         "#002B36", "#839496", "#93A1A1", "#073642"},
    {NULL, NULL, NULL, NULL, NULL}
};

/* 常用字体列表 */
static const char *FONT_FAMILIES[] = {
    "Monospace", "JetBrains Mono", "Fira Code", "Source Code Pro",
    "Ubuntu Mono", "Cascadia Code", "DejaVu Sans Mono", "Liberation Mono", NULL
};



static void update_preview(SettingsDialogData *data);

/* 获取当前选择的颜色 */
static char *
get_color_hex(GtkColorDialogButton *btn)
{
    const GdkRGBA *rgba = gtk_color_dialog_button_get_rgba(btn);
    return g_strdup_printf("#%02X%02X%02X", 
        (int)(rgba->red * 255), (int)(rgba->green * 255), (int)(rgba->blue * 255));
}

static void
on_theme_changed(GtkDropDown *dropdown, GParamSpec *pspec G_GNUC_UNUSED, gpointer user_data)
{
    SettingsDialogData *data = (SettingsDialogData *)user_data;
    guint idx = gtk_drop_down_get_selected(dropdown);
    
    if (idx < G_N_ELEMENTS(THEMES) - 1 && THEMES[idx].name != NULL) {
        GdkRGBA color;
        
        if (gdk_rgba_parse(&color, THEMES[idx].bg)) {
            gtk_color_dialog_button_set_rgba(GTK_COLOR_DIALOG_BUTTON(data->bg_color_btn), &color);
        }
        if (gdk_rgba_parse(&color, THEMES[idx].fg)) {
            gtk_color_dialog_button_set_rgba(GTK_COLOR_DIALOG_BUTTON(data->fg_color_btn), &color);
        }
        if (gdk_rgba_parse(&color, THEMES[idx].cursor)) {
            gtk_color_dialog_button_set_rgba(GTK_COLOR_DIALOG_BUTTON(data->cursor_color_btn), &color);
        }
        if (gdk_rgba_parse(&color, THEMES[idx].selection)) {
            gtk_color_dialog_button_set_rgba(GTK_COLOR_DIALOG_BUTTON(data->selection_color_btn), &color);
        }
        
        update_preview(data);
    }
}

static void
on_color_changed(GtkColorDialogButton *button G_GNUC_UNUSED, GParamSpec *pspec G_GNUC_UNUSED, gpointer user_data)
{
    SettingsDialogData *data = (SettingsDialogData *)user_data;
    update_preview(data);
}

static void
update_preview(SettingsDialogData *data)
{
#ifdef HAVE_VTE
    if (!data->preview_terminal) return;
    
    VteTerminal *vte = VTE_TERMINAL(data->preview_terminal);
    
    char *bg = get_color_hex(GTK_COLOR_DIALOG_BUTTON(data->bg_color_btn));
    char *fg = get_color_hex(GTK_COLOR_DIALOG_BUTTON(data->fg_color_btn));
    char *cursor = get_color_hex(GTK_COLOR_DIALOG_BUTTON(data->cursor_color_btn));
    
    GdkRGBA bg_rgba, fg_rgba, cursor_rgba;
    gdk_rgba_parse(&bg_rgba, bg);
    gdk_rgba_parse(&fg_rgba, fg);
    gdk_rgba_parse(&cursor_rgba, cursor);
    
    vte_terminal_set_colors(vte, &fg_rgba, &bg_rgba, NULL, 0);
    vte_terminal_set_color_cursor(vte, &cursor_rgba);
    
    g_free(bg);
    g_free(fg);
    g_free(cursor);
    
    /* 字体 */
    int font_size = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(data->font_size_spin));
    guint font_idx = gtk_drop_down_get_selected(GTK_DROP_DOWN(data->font_combo));
    const char *font_family = (font_idx < G_N_ELEMENTS(FONT_FAMILIES) - 1) ? FONT_FAMILIES[font_idx] : "Monospace";
    
    char *font_desc_str = g_strdup_printf("%s %d", font_family, font_size);
    PangoFontDescription *font_desc = pango_font_description_from_string(font_desc_str);
    vte_terminal_set_font(vte, font_desc);
    pango_font_description_free(font_desc);
    g_free(font_desc_str);
    
    /* 光标 */
    int shape = gtk_drop_down_get_selected(GTK_DROP_DOWN(data->cursor_shape_combo));
    vte_terminal_set_cursor_shape(vte, (VteCursorShape)shape);
    vte_terminal_set_cursor_blink_mode(vte, 
        gtk_check_button_get_active(GTK_CHECK_BUTTON(data->cursor_blink_check)) 
            ? VTE_CURSOR_BLINK_ON : VTE_CURSOR_BLINK_OFF);
#endif
}

/* 应用外观到终端Tab */
static void
apply_to_terminal(SettingsDialogData *data, TerminalTab *terminal)
{
    if (!terminal) return;
    
    char *bg = get_color_hex(GTK_COLOR_DIALOG_BUTTON(data->bg_color_btn));
    char *fg = get_color_hex(GTK_COLOR_DIALOG_BUTTON(data->fg_color_btn));
    char *cursor = get_color_hex(GTK_COLOR_DIALOG_BUTTON(data->cursor_color_btn));
    char *selection = get_color_hex(GTK_COLOR_DIALOG_BUTTON(data->selection_color_btn));
    
    terminal_tab_set_colors(terminal, bg, fg, cursor, selection);
    
    int font_size = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(data->font_size_spin));
    guint font_idx = gtk_drop_down_get_selected(GTK_DROP_DOWN(data->font_combo));
    const char *font_family = (font_idx < G_N_ELEMENTS(FONT_FAMILIES) - 1) ? FONT_FAMILIES[font_idx] : "Monospace";
    char *font = g_strdup_printf("%s %d", font_family, font_size);
    terminal_tab_set_font(terminal, font);
    
    int shape = gtk_drop_down_get_selected(GTK_DROP_DOWN(data->cursor_shape_combo));
    terminal_tab_set_cursor_shape(terminal, shape);
    terminal_tab_set_cursor_blink(terminal, 
        gtk_check_button_get_active(GTK_CHECK_BUTTON(data->cursor_blink_check)));
    
    g_free(bg);
    g_free(fg);
    g_free(cursor);
    g_free(selection);
    g_free(font);
}

static void
on_ok_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    SettingsDialogData *data = (SettingsDialogData *)user_data;
    
    GtkApplication *app = gtk_window_get_application(data->parent);
    AppConfig *config = NULL;
    if (app && MY_TERMINAL_IS_APP(app)) {
        config = my_terminal_app_get_config(MY_TERMINAL_APP(app));
    }
    
    /* 构建外观配置 */
    char *bg = get_color_hex(GTK_COLOR_DIALOG_BUTTON(data->bg_color_btn));
    char *fg = get_color_hex(GTK_COLOR_DIALOG_BUTTON(data->fg_color_btn));
    char *cursor = get_color_hex(GTK_COLOR_DIALOG_BUTTON(data->cursor_color_btn));
    char *selection = get_color_hex(GTK_COLOR_DIALOG_BUTTON(data->selection_color_btn));
    
    int font_size = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(data->font_size_spin));
    guint font_idx = gtk_drop_down_get_selected(GTK_DROP_DOWN(data->font_combo));
    const char *font_family = (font_idx < G_N_ELEMENTS(FONT_FAMILIES) - 1) ? FONT_FAMILIES[font_idx] : "Monospace";
    char *font = g_strdup_printf("%s %d", font_family, font_size);
    
    int shape = gtk_drop_down_get_selected(GTK_DROP_DOWN(data->cursor_shape_combo));
    gboolean blink = gtk_check_button_get_active(GTK_CHECK_BUTTON(data->cursor_blink_check));
    

    
    /* 应用到当前终端 */
    if (data->terminal) {
        apply_to_terminal(data, data->terminal);
        
        /* 保存到该连接的配置 */
        const char *conn_id = terminal_tab_get_connection_id(data->terminal);
        if (config && conn_id) {
            TerminalAppearance appearance = {
                .bg_color = bg,
                .fg_color = fg,
                .cursor_color = cursor,
                .selection_color = selection,
                .font = font,
                .cursor_shape = shape,
                .cursor_blink = blink
            };
            app_config_set_terminal_appearance(config, conn_id, &appearance);
        }
    }
    
    if (config) {
        app_config_save(config);
    }
    
    g_free(bg);
    g_free(fg);
    g_free(cursor);
    g_free(selection);
    g_free(font);
    
    gtk_window_destroy(data->window);
}



/* 取消按钮回调 */
static void
on_cancel_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    SettingsDialogData *data = (SettingsDialogData *)user_data;
    gtk_window_destroy(data->window);
}

/* 按键处理回调 */
static gboolean
on_key_pressed(GtkEventControllerKey *controller G_GNUC_UNUSED,
               guint                  keyval,
               guint                  keycode G_GNUC_UNUSED,
               GdkModifierType        state G_GNUC_UNUSED,
               gpointer               user_data)
{
    if (keyval == GDK_KEY_Escape) {
        on_cancel_clicked(NULL, user_data);
        return TRUE;
    }
    return FALSE;
}

static void
on_preview_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    SettingsDialogData *data = (SettingsDialogData *)user_data;
    if (data->terminal) {
        apply_to_terminal(data, data->terminal);
    }
}

static void
on_window_destroy(GtkWidget *widget G_GNUC_UNUSED, gpointer user_data)
{
    g_free(user_data);
}

static GtkWidget *
create_color_button(const char *hex_color)
{
    GtkColorDialog *color_dialog = gtk_color_dialog_new();
    GtkWidget *btn = gtk_color_dialog_button_new(color_dialog);
    
    GdkRGBA color;
    if (gdk_rgba_parse(&color, hex_color)) {
        gtk_color_dialog_button_set_rgba(GTK_COLOR_DIALOG_BUTTON(btn), &color);
    }
    
    return btn;
}

void
show_settings_dialog_for_terminal(GtkWindow *parent, TerminalTab *terminal)
{
    SettingsDialogData *data = g_new0(SettingsDialogData, 1);
    data->parent = parent;
    data->terminal = terminal;
    
    /* 获取当前外观配置 */
    TerminalAppearance *appearance = NULL;
    GtkApplication *app = gtk_window_get_application(parent);
    AppConfig *config = NULL;
    
    if (app && MY_TERMINAL_IS_APP(app)) {
        config = my_terminal_app_get_config(MY_TERMINAL_APP(app));
    }

    if (config && terminal) {
        const char *conn_id = terminal_tab_get_connection_id(terminal);
        if (conn_id) {
            appearance = app_config_get_terminal_appearance(config, conn_id);
        }
    }

    
    if (!appearance) {
        appearance = terminal_appearance_new();
    }
    
    /* 创建标准窗口 */
    data->window = GTK_WINDOW(gtk_window_new());
    gtk_window_set_title(data->window, _("Terminal Appearance"));
    gtk_window_set_default_size(data->window, 700, 500);
    gtk_window_set_transient_for(data->window, parent);
    gtk_window_set_modal(data->window, TRUE);
    gtk_widget_set_visible(GTK_WIDGET(data->window), TRUE);
    

    
    /* 主布局 */
    GtkWidget *outer_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(outer_box, 12);
    gtk_widget_set_margin_end(outer_box, 12);
    gtk_widget_set_margin_top(outer_box, 12);
    gtk_widget_set_margin_bottom(outer_box, 12);
    
    /* 内容区: 左右分栏 */
    GtkWidget *content_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_vexpand(content_box, TRUE);
    
    /* 左侧设置区 */
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_hexpand(scroll, TRUE);
    gtk_widget_set_vexpand(scroll, TRUE);
    
    GtkWidget *left_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), left_box);
    
    /* 预设颜色方案 */
    GtkWidget *theme_frame = gtk_frame_new(_("Preset Color Schemes"));
    GtkWidget *theme_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(theme_box, 8);
    gtk_widget_set_margin_end(theme_box, 8);
    gtk_widget_set_margin_top(theme_box, 6);
    gtk_widget_set_margin_bottom(theme_box, 6);
    
    gtk_box_append(GTK_BOX(theme_box), gtk_label_new(_("Theme:")));
    
    GtkStringList *theme_list = gtk_string_list_new(NULL);
    for (int i = 0; THEMES[i].name != NULL; i++) {
        gtk_string_list_append(theme_list, THEMES[i].name);
    }
    data->theme_combo = gtk_drop_down_new(G_LIST_MODEL(theme_list), NULL);
    gtk_widget_set_hexpand(data->theme_combo, TRUE);
    g_signal_connect(data->theme_combo, "notify::selected", G_CALLBACK(on_theme_changed), data);
    gtk_box_append(GTK_BOX(theme_box), data->theme_combo);
    
    gtk_frame_set_child(GTK_FRAME(theme_frame), theme_box);
    gtk_box_append(GTK_BOX(left_box), theme_frame);
    
    /* 颜色设置 */
    GtkWidget *color_frame = gtk_frame_new(_("Colors"));
    GtkWidget *color_grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(color_grid), 8);
    gtk_grid_set_row_spacing(GTK_GRID(color_grid), 6);
    gtk_widget_set_margin_start(color_grid, 8);
    gtk_widget_set_margin_end(color_grid, 8);
    gtk_widget_set_margin_top(color_grid, 6);
    gtk_widget_set_margin_bottom(color_grid, 6);
    
    gtk_grid_attach(GTK_GRID(color_grid), gtk_label_new(_("Background:")), 0, 0, 1, 1);
    data->bg_color_btn = create_color_button(appearance->bg_color);
    g_signal_connect(data->bg_color_btn, "notify::rgba", G_CALLBACK(on_color_changed), data);
    gtk_grid_attach(GTK_GRID(color_grid), data->bg_color_btn, 1, 0, 1, 1);
    
    gtk_grid_attach(GTK_GRID(color_grid), gtk_label_new(_("Text:")), 0, 1, 1, 1);
    data->fg_color_btn = create_color_button(appearance->fg_color);
    g_signal_connect(data->fg_color_btn, "notify::rgba", G_CALLBACK(on_color_changed), data);
    gtk_grid_attach(GTK_GRID(color_grid), data->fg_color_btn, 1, 1, 1, 1);
    
    gtk_grid_attach(GTK_GRID(color_grid), gtk_label_new(_("Cursor:")), 0, 2, 1, 1);
    data->cursor_color_btn = create_color_button(appearance->cursor_color);
    g_signal_connect(data->cursor_color_btn, "notify::rgba", G_CALLBACK(on_color_changed), data);
    gtk_grid_attach(GTK_GRID(color_grid), data->cursor_color_btn, 1, 2, 1, 1);
    
    gtk_grid_attach(GTK_GRID(color_grid), gtk_label_new(_("Selection:")), 0, 3, 1, 1);
    data->selection_color_btn = create_color_button(appearance->selection_color);
    g_signal_connect(data->selection_color_btn, "notify::rgba", G_CALLBACK(on_color_changed), data);
    gtk_grid_attach(GTK_GRID(color_grid), data->selection_color_btn, 1, 3, 1, 1);
    
    gtk_frame_set_child(GTK_FRAME(color_frame), color_grid);
    gtk_box_append(GTK_BOX(left_box), color_frame);
    
    /* 字体设置 */
    GtkWidget *font_frame = gtk_frame_new(_("Font"));
    GtkWidget *font_grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(font_grid), 8);
    gtk_grid_set_row_spacing(GTK_GRID(font_grid), 6);
    gtk_widget_set_margin_start(font_grid, 8);
    gtk_widget_set_margin_end(font_grid, 8);
    gtk_widget_set_margin_top(font_grid, 6);
    gtk_widget_set_margin_bottom(font_grid, 6);
    
    gtk_grid_attach(GTK_GRID(font_grid), gtk_label_new(_("Font:")), 0, 0, 1, 1);
    data->font_combo = gtk_drop_down_new_from_strings(FONT_FAMILIES);
    gtk_widget_set_hexpand(data->font_combo, TRUE);
    gtk_grid_attach(GTK_GRID(font_grid), data->font_combo, 1, 0, 2, 1);
    
    gtk_grid_attach(GTK_GRID(font_grid), gtk_label_new(_("Size:")), 0, 1, 1, 1);
    data->font_size_spin = gtk_spin_button_new_with_range(8, 32, 1);
    
    /* 解析字体获取大小 */
    PangoFontDescription *fdesc = pango_font_description_from_string(appearance->font);
    int size = pango_font_description_get_size(fdesc) / PANGO_SCALE;
    if (size <= 0) size = 12;
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(data->font_size_spin), size);
    pango_font_description_free(fdesc);
    
    gtk_grid_attach(GTK_GRID(font_grid), data->font_size_spin, 1, 1, 1, 1);
    
    gtk_frame_set_child(GTK_FRAME(font_frame), font_grid);
    gtk_box_append(GTK_BOX(left_box), font_frame);
    
    /* 光标设置 */
    GtkWidget *cursor_frame = gtk_frame_new(_("Cursor"));
    GtkWidget *cursor_grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(cursor_grid), 8);
    gtk_grid_set_row_spacing(GTK_GRID(cursor_grid), 6);
    gtk_widget_set_margin_start(cursor_grid, 8);
    gtk_widget_set_margin_end(cursor_grid, 8);
    gtk_widget_set_margin_top(cursor_grid, 6);
    gtk_widget_set_margin_bottom(cursor_grid, 6);
    
    gtk_grid_attach(GTK_GRID(cursor_grid), gtk_label_new(_("Style:")), 0, 0, 1, 1);
    const char *cursor_shapes[] = {"Block", "Underline", "I-Beam", NULL};
    data->cursor_shape_combo = gtk_drop_down_new_from_strings(cursor_shapes);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(data->cursor_shape_combo), appearance->cursor_shape);
    gtk_grid_attach(GTK_GRID(cursor_grid), data->cursor_shape_combo, 1, 0, 1, 1);
    
    gtk_grid_attach(GTK_GRID(cursor_grid), gtk_label_new(_("Blink:")), 0, 1, 1, 1);
    data->cursor_blink_check = gtk_check_button_new();
    gtk_check_button_set_active(GTK_CHECK_BUTTON(data->cursor_blink_check), appearance->cursor_blink);
    gtk_grid_attach(GTK_GRID(cursor_grid), data->cursor_blink_check, 1, 1, 1, 1);
    
    gtk_frame_set_child(GTK_FRAME(cursor_frame), cursor_grid);
    gtk_box_append(GTK_BOX(left_box), cursor_frame);
    

    
    gtk_box_append(GTK_BOX(content_box), scroll);
    
    /* 右侧预览区 */
    GtkWidget *right_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_hexpand(right_box, TRUE);
    
    GtkWidget *preview_label = gtk_label_new(_("Preview"));
    gtk_widget_add_css_class(preview_label, "title-3");
    gtk_widget_set_halign(preview_label, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(right_box), preview_label);
    
#ifdef HAVE_VTE
    data->preview_terminal = vte_terminal_new();
    gtk_widget_set_hexpand(data->preview_terminal, TRUE);
    gtk_widget_set_vexpand(data->preview_terminal, TRUE);
    vte_terminal_set_size(VTE_TERMINAL(data->preview_terminal), 35, 10);
    
    vte_terminal_feed(VTE_TERMINAL(data->preview_terminal), 
        "$ ls -la\r\n"
        "total 20\r\n"
        "drwxr-xr-x  5 user group 4096 Oct 15 .\r\n"
        "-rw-r--r--  1 user group  149 Oct 15 README\r\n", 
        -1);
    
    GtkWidget *preview_frame = gtk_frame_new(NULL);
    gtk_widget_set_vexpand(preview_frame, TRUE);
    gtk_frame_set_child(GTK_FRAME(preview_frame), data->preview_terminal);
    gtk_box_append(GTK_BOX(right_box), preview_frame);
#else
    GtkWidget *placeholder = gtk_label_new(_("(VTE disabled)"));
    gtk_widget_set_hexpand(placeholder, TRUE);
    gtk_widget_set_vexpand(placeholder, TRUE);
    gtk_box_append(GTK_BOX(right_box), placeholder);
#endif
    
    gtk_box_append(GTK_BOX(content_box), right_box);
    gtk_box_append(GTK_BOX(outer_box), content_box);
    
    /* 底部按钮 */
    GtkWidget *bottom_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_top(bottom_box, 8);
    
    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(bottom_box), spacer);
    
    GtkWidget *preview_btn = gtk_button_new_with_label(_("Preview"));
    g_signal_connect(preview_btn, "clicked", G_CALLBACK(on_preview_clicked), data);
    gtk_box_append(GTK_BOX(bottom_box), preview_btn);
    
    GtkWidget *ok_btn = gtk_button_new_with_label(_("OK"));
    gtk_widget_add_css_class(ok_btn, "suggested-action");
    g_signal_connect(ok_btn, "clicked", G_CALLBACK(on_ok_clicked), data);
    gtk_box_append(GTK_BOX(bottom_box), ok_btn);
    
    
    /* 设置默认按钮 (响应回车键) */
    gtk_window_set_default_widget(data->window, ok_btn);
    
    /* 添加按键监听 (响应ESC键) */
    GtkEventController *controller = gtk_event_controller_key_new();
    g_signal_connect(controller, "key-pressed", G_CALLBACK(on_key_pressed), data);
    gtk_widget_add_controller(GTK_WIDGET(data->window), controller);
    
    GtkWidget *cancel_btn = gtk_button_new_with_label(_("Cancel"));
    g_signal_connect(cancel_btn, "clicked", G_CALLBACK(on_cancel_clicked), data);
    gtk_box_append(GTK_BOX(bottom_box), cancel_btn);
    
    gtk_box_append(GTK_BOX(outer_box), bottom_box);
    
    gtk_window_set_child(data->window, outer_box);
    g_signal_connect(data->window, "destroy", G_CALLBACK(on_window_destroy), data);
    
    /* 初始化预览 */
    update_preview(data);
    
    terminal_appearance_free(appearance);
    
    gtk_window_present(data->window);
}

/* 兼容旧接口 - 使用当前激活终端 */
void
show_settings_dialog(GtkWindow *parent)
{
    TerminalTab *terminal = NULL;
    
    /* 获取当前激活的终端Tab */
    if (MY_TERMINAL_IS_WINDOW(parent)) {
        terminal = my_terminal_window_get_active_terminal(MY_TERMINAL_WINDOW(parent));
    }
    
    show_settings_dialog_for_terminal(parent, terminal);
}
