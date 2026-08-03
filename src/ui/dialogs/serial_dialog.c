/*
 * MyTerminal - 串口终端程序
 * serial_dialog.c - 串口连接对话框实现 (使用AdwDialog)
 */

#include "serial_dialog.h"
#include "dialog_utils.h"
#include "../../connection/serial_port.h"
#include <adwaita.h>
#include "../../app/window.h"
#include "../../app/application.h"
#include "../../config/app_config.h"
#include "../../i18n.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"

/* 居中窗口于父窗口 - GTK4的窗口管理器通常会自动居中transient_for窗口 */
/* 此回调仅用于确保窗口在正确的surface上显示 */
static void
on_dialog_realize(GtkWidget *widget G_GNUC_UNUSED, gpointer user_data G_GNUC_UNUSED)
{
    /* GTK4/Wayland不允许应用设置窗口位置，依赖窗口管理器自动居中 */
    /* transient_for 已设置，窗口管理器应自动处理 */
}

typedef struct {
    GtkWindow *parent;
    GtkWindow *window;
    
    /* 基本设置 */
    GtkWidget *port_combo;
    GtkWidget *refresh_btn;
    GtkWidget *baud_combo;
    GtkWidget *databits_combo;
    GtkWidget *parity_combo;
    GtkWidget *stopbits_combo;
    
    /* 高级设置 */
    GtkWidget *advanced_revealer;
    GtkWidget *flow_combo;
    GtkWidget *encoding_combo;
    GtkWidget *dtr_check;
    GtkWidget *rts_check;
    GtkWidget *read_buffer_entry;
    GtkWidget *write_buffer_entry;
    GtkWidget *read_timeout_entry;
    GtkWidget *write_timeout_entry;
    
    gboolean advanced_visible;
} SerialDialogData;

/* 波特率选项 */
static const int BAUD_RATES[] = {
    300, 1200, 2400, 4800, 9600, 19200, 38400,
    57600, 115200, 230400, 460800, 500000, 576000,
    921600, 1000000, 1152000, 1500000, 2000000,
    2500000, 3000000
};
static const int NUM_BAUD_RATES = G_N_ELEMENTS(BAUD_RATES);

/* 刷新串口列表 */
static void
refresh_ports(SerialDialogData *data)
{
    GtkStringList *model = gtk_string_list_new(NULL);
    
    char **ports = serial_port_list();
    if (ports) {
        for (int i = 0; ports[i] != NULL; i++) {
            gtk_string_list_append(model, ports[i]);
        }
        g_strfreev(ports);
    }
    
    gtk_drop_down_set_model(GTK_DROP_DOWN(data->port_combo), G_LIST_MODEL(model));
    g_object_unref(model);
    
    gtk_drop_down_set_selected(GTK_DROP_DOWN(data->port_combo), 0);
}

/* 刷新按钮回调 */
static void
on_refresh_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    SerialDialogData *data = (SerialDialogData *)user_data;
    refresh_ports(data);
}

/* 高级设置切换 */
static void
on_advanced_toggle(GtkButton *button, gpointer user_data)
{
    SerialDialogData *data = (SerialDialogData *)user_data;
    data->advanced_visible = !data->advanced_visible;
    gtk_revealer_set_reveal_child(GTK_REVEALER(data->advanced_revealer), data->advanced_visible);
    gtk_button_set_label(button, data->advanced_visible ? _("Hide Advanced Settings") : _("Show Advanced Settings"));
}

/* 确定按钮回调 */
static void
on_ok_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    SerialDialogData *data = (SerialDialogData *)user_data;
    
    /* 获取配置 */
    SerialConfig *config = serial_config_new();
    
    GtkStringObject *port_obj = GTK_STRING_OBJECT(
        g_list_model_get_item(gtk_drop_down_get_model(GTK_DROP_DOWN(data->port_combo)),
                              gtk_drop_down_get_selected(GTK_DROP_DOWN(data->port_combo))));
    if (port_obj) {
        config->port_name = g_strdup(gtk_string_object_get_string(port_obj));
        g_object_unref(port_obj);
    }
    
    if (!config->port_name || strlen(config->port_name) == 0) {
        /* 没有选择串口 */
        serial_config_free(config);
        return;
    }
    
    char *baud_str = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(data->baud_combo));
    if (baud_str) {
        config->baud_rate = atoi(baud_str);
        g_free(baud_str);
    } else {
        config->baud_rate = 115200;
    }
    
    config->data_bits = 5 + gtk_drop_down_get_selected(GTK_DROP_DOWN(data->databits_combo));
    config->parity = gtk_drop_down_get_selected(GTK_DROP_DOWN(data->parity_combo));
    config->stop_bits = 1 + gtk_drop_down_get_selected(GTK_DROP_DOWN(data->stopbits_combo));
    config->flow_control = gtk_drop_down_get_selected(GTK_DROP_DOWN(data->flow_combo));
    
    GtkStringObject *enc_obj = GTK_STRING_OBJECT(
        g_list_model_get_item(gtk_drop_down_get_model(GTK_DROP_DOWN(data->encoding_combo)),
                              gtk_drop_down_get_selected(GTK_DROP_DOWN(data->encoding_combo))));
    if (enc_obj) {
        config->encoding = g_strdup(gtk_string_object_get_string(enc_obj));
        g_object_unref(enc_obj);
    }
    
    config->enable_dtr = gtk_check_button_get_active(GTK_CHECK_BUTTON(data->dtr_check));
    config->enable_rts = gtk_check_button_get_active(GTK_CHECK_BUTTON(data->rts_check));
    
    config->read_buffer_size = atoi(gtk_editable_get_text(GTK_EDITABLE(data->read_buffer_entry)));
    config->write_buffer_size = atoi(gtk_editable_get_text(GTK_EDITABLE(data->write_buffer_entry)));
    config->read_timeout = atoi(gtk_editable_get_text(GTK_EDITABLE(data->read_timeout_entry)));
    config->write_timeout = atoi(gtk_editable_get_text(GTK_EDITABLE(data->write_timeout_entry)));
    
    /* 保存当前参数为模板 */
    GtkApplication *app = gtk_window_get_application(data->parent);
    if (app && MY_TERMINAL_IS_APP(app)) {
        AppConfig *app_cfg = my_terminal_app_get_config(MY_TERMINAL_APP(app));
        if (app_cfg) {
            SerialTemplate tmpl = {
                .baud_rate = config->baud_rate,
                .data_bits = config->data_bits,
                .parity = config->parity,
                .stop_bits = config->stop_bits,
                .flow_control = config->flow_control,
                .encoding = config->encoding,
                .enable_dtr = config->enable_dtr,
                .enable_rts = config->enable_rts,
                .read_buffer = config->read_buffer_size,
                .write_buffer = config->write_buffer_size,
                .read_timeout = config->read_timeout,
                .write_timeout = config->write_timeout
            };
            app_config_set_serial_template(app_cfg, &tmpl);
            
            /* 自动保存串口会话到侧边栏 */
            char *params_json = g_strdup_printf(
                "{\"port\":\"%s\",\"baud_rate\":%d,\"data_bits\":%d,\"parity\":%d,\"stop_bits\":%d}",
                config->port_name, config->baud_rate, config->data_bits, config->parity, config->stop_bits);
            char *session_name = g_strdup_printf("%s (%d)", config->port_name, config->baud_rate);
            app_config_add_saved_session(app_cfg, session_name, "serial", params_json);
            g_free(params_json);
            g_free(session_name);
            
            app_config_save(app_cfg);
        }
    }
    
    /* 获取主窗口并添加串口Tab */
    if (app) {
        GtkWindow *win = gtk_application_get_active_window(app);
        if (win && MY_TERMINAL_IS_WINDOW(win)) {
            my_terminal_window_add_serial_tab(MY_TERMINAL_WINDOW(win), config);
            /* 刷新会话侧边栏 */
            my_terminal_window_refresh_session_sidebar(MY_TERMINAL_WINDOW(win));
        }
    }
    
    serial_config_free(config);
    
    /* 关闭对话框 */
    gtk_window_destroy(data->window);
}

/* 从对话框控件读取参数到 SerialTemplate */
static void
read_template_from_dialog(SerialDialogData *data, SerialTemplate *tmpl)
{
    memset(tmpl, 0, sizeof(*tmpl));

    char *baud_str = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(data->baud_combo));
    tmpl->baud_rate = baud_str ? atoi(baud_str) : 115200;
    g_free(baud_str);

    tmpl->data_bits = 5 + gtk_drop_down_get_selected(GTK_DROP_DOWN(data->databits_combo));
    tmpl->parity = gtk_drop_down_get_selected(GTK_DROP_DOWN(data->parity_combo));
    tmpl->stop_bits = 1 + gtk_drop_down_get_selected(GTK_DROP_DOWN(data->stopbits_combo));
    tmpl->flow_control = gtk_drop_down_get_selected(GTK_DROP_DOWN(data->flow_combo));

    GtkStringObject *enc_obj = GTK_STRING_OBJECT(
        g_list_model_get_item(gtk_drop_down_get_model(GTK_DROP_DOWN(data->encoding_combo)),
                              gtk_drop_down_get_selected(GTK_DROP_DOWN(data->encoding_combo))));
    if (enc_obj) {
        tmpl->encoding = g_strdup(gtk_string_object_get_string(enc_obj));
        g_object_unref(enc_obj);
    }

    tmpl->enable_dtr = gtk_check_button_get_active(GTK_CHECK_BUTTON(data->dtr_check));
    tmpl->enable_rts = gtk_check_button_get_active(GTK_CHECK_BUTTON(data->rts_check));

    tmpl->read_buffer = atoi(gtk_editable_get_text(GTK_EDITABLE(data->read_buffer_entry)));
    tmpl->write_buffer = atoi(gtk_editable_get_text(GTK_EDITABLE(data->write_buffer_entry)));
    tmpl->read_timeout = atoi(gtk_editable_get_text(GTK_EDITABLE(data->read_timeout_entry)));
    tmpl->write_timeout = atoi(gtk_editable_get_text(GTK_EDITABLE(data->write_timeout_entry)));
}

/* 模板对话框"保存"回调：只保存默认参数到配置，不连接串口 */
static void
on_template_save_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    SerialDialogData *data = (SerialDialogData *)user_data;

    GtkApplication *app = gtk_window_get_application(data->parent);
    if (app && MY_TERMINAL_IS_APP(app)) {
        AppConfig *app_cfg = my_terminal_app_get_config(MY_TERMINAL_APP(app));
        if (app_cfg) {
            SerialTemplate tmpl;
            read_template_from_dialog(data, &tmpl);
            app_config_set_serial_template(app_cfg, &tmpl);
            app_config_save(app_cfg);
            g_free(tmpl.encoding);
        }
    }

    /* 关闭对话框 */
    gtk_window_destroy(data->window);
}

/* 取消按钮回调 */
static void
on_cancel_clicked(GtkButton *button G_GNUC_UNUSED, gpointer user_data)
{
    SerialDialogData *data = (SerialDialogData *)user_data;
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

/* 应用模板参数到对话框控件 */
static void
apply_template_to_dialog(SerialDialogData *data, GtkWindow *parent)
{
    GtkApplication *app = gtk_window_get_application(parent);
    if (!app || !MY_TERMINAL_IS_APP(app)) return;
    
    AppConfig *config = my_terminal_app_get_config(MY_TERMINAL_APP(app));
    if (!config) return;
    
    SerialTemplate *tmpl = app_config_get_serial_template(config);
    if (!tmpl) return;
    
    /* 波特率 */
    /* 波特率 */
    char baud_str[16];
    snprintf(baud_str, sizeof(baud_str), "%d", tmpl->baud_rate);
    /* 尝试在列表中查找或直接设置文本 */
    gboolean found = FALSE;
    for (int i = 0; i < NUM_BAUD_RATES; i++) {
        if (BAUD_RATES[i] == tmpl->baud_rate) {
            gtk_combo_box_set_active(GTK_COMBO_BOX(data->baud_combo), i);
            found = TRUE;
            break;
        }
    }
    if (!found) {
        /* 自定义波特率，设置到Entry中 */
        GtkWidget *entry = gtk_combo_box_get_child(GTK_COMBO_BOX(data->baud_combo));
        if (GTK_IS_EDITABLE(entry)) {
            gtk_editable_set_text(GTK_EDITABLE(entry), baud_str);
        }
    }
    
    /* 数据位 (5-8 对应索引 0-3) */
    if (tmpl->data_bits >= 5 && tmpl->data_bits <= 8) {
        gtk_drop_down_set_selected(GTK_DROP_DOWN(data->databits_combo), tmpl->data_bits - 5);
    }
    
    /* 校验位 */
    gtk_drop_down_set_selected(GTK_DROP_DOWN(data->parity_combo), tmpl->parity);
    
    /* 停止位 (1-2 对应索引 0-1) */
    if (tmpl->stop_bits >= 1 && tmpl->stop_bits <= 2) {
        gtk_drop_down_set_selected(GTK_DROP_DOWN(data->stopbits_combo), tmpl->stop_bits - 1);
    }
    
    /* 流控制 */
    gtk_drop_down_set_selected(GTK_DROP_DOWN(data->flow_combo), tmpl->flow_control);
    
    /* DTR/RTS */
    gtk_check_button_set_active(GTK_CHECK_BUTTON(data->dtr_check), tmpl->enable_dtr);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(data->rts_check), tmpl->enable_rts);
    
    /* 缓冲区和超时 */
    char buf[32];
    snprintf(buf, sizeof(buf), "%d", tmpl->read_buffer);
    gtk_editable_set_text(GTK_EDITABLE(data->read_buffer_entry), buf);
    snprintf(buf, sizeof(buf), "%d", tmpl->write_buffer);
    gtk_editable_set_text(GTK_EDITABLE(data->write_buffer_entry), buf);
    snprintf(buf, sizeof(buf), "%d", tmpl->read_timeout);
    gtk_editable_set_text(GTK_EDITABLE(data->read_timeout_entry), buf);
    snprintf(buf, sizeof(buf), "%d", tmpl->write_timeout);
    gtk_editable_set_text(GTK_EDITABLE(data->write_timeout_entry), buf);
}

/* 对话框关闭时释放数据 */
static void
on_window_destroy(GtkWidget *widget G_GNUC_UNUSED, gpointer user_data)
{
    g_free(user_data);
}

/* 创建基本设置部分 */
static GtkWidget *
create_basic_settings(SerialDialogData *data)
{
    GtkWidget *frame = gtk_frame_new(_("Basic Settings"));
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    gtk_widget_set_margin_start(grid, 12);
    gtk_widget_set_margin_end(grid, 12);
    gtk_widget_set_margin_top(grid, 8);
    gtk_widget_set_margin_bottom(grid, 8);
    
    int row = 0;
    
    /* 波特率 */
    GtkWidget *baud_label = gtk_label_new(_("Baud Rate:"));
    gtk_widget_set_halign(baud_label, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), baud_label, 0, row, 1, 1);
    
    data->baud_combo = gtk_combo_box_text_new_with_entry();
    for (int i = 0; i < NUM_BAUD_RATES; i++) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d", BAUD_RATES[i]);
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(data->baud_combo), buf);
        
        if (BAUD_RATES[i] == 115200) {
            gtk_combo_box_set_active(GTK_COMBO_BOX(data->baud_combo), i);
        }
    }
    gtk_widget_set_hexpand(data->baud_combo, TRUE);
    gtk_grid_attach(GTK_GRID(grid), data->baud_combo, 1, row, 1, 1);
    
    /* 数据位 */
    GtkWidget *databits_label = gtk_label_new(_("Data Bits:"));
    gtk_widget_set_halign(databits_label, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), databits_label, 2, row, 1, 1);
    
    const char *databits[] = {"5", "6", "7", "8", NULL};
    data->databits_combo = gtk_drop_down_new_from_strings(databits);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(data->databits_combo), 3);
    gtk_widget_set_hexpand(data->databits_combo, TRUE);
    gtk_grid_attach(GTK_GRID(grid), data->databits_combo, 3, row, 1, 1);
    row++;
    
    /* 校验位 */
    GtkWidget *parity_label = gtk_label_new(_("Parity:"));
    gtk_widget_set_halign(parity_label, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), parity_label, 0, row, 1, 1);
    
    const char *parities[] = {"None", "Odd", "Even", "Mark", "Space", NULL};
    data->parity_combo = gtk_drop_down_new_from_strings(parities);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(data->parity_combo), 0);
    gtk_widget_set_hexpand(data->parity_combo, TRUE);
    gtk_grid_attach(GTK_GRID(grid), data->parity_combo, 1, row, 1, 1);
    
    /* 停止位 */
    GtkWidget *stopbits_label = gtk_label_new(_("Stop Bits:"));
    gtk_widget_set_halign(stopbits_label, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), stopbits_label, 2, row, 1, 1);
    
    const char *stopbits[] = {"1", "2", NULL};
    data->stopbits_combo = gtk_drop_down_new_from_strings(stopbits);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(data->stopbits_combo), 0);
    gtk_widget_set_hexpand(data->stopbits_combo, TRUE);
    gtk_grid_attach(GTK_GRID(grid), data->stopbits_combo, 3, row, 1, 1);
    
    gtk_frame_set_child(GTK_FRAME(frame), grid);
    return frame;
}

/* 创建高级设置部分 */
static GtkWidget *
create_advanced_settings(SerialDialogData *data)
{
    GtkWidget *frame = gtk_frame_new(_("Advanced Settings"));
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    gtk_widget_set_margin_start(grid, 12);
    gtk_widget_set_margin_end(grid, 12);
    gtk_widget_set_margin_top(grid, 8);
    gtk_widget_set_margin_bottom(grid, 8);
    
    int row = 0;
    
    /* 流控制 */
    GtkWidget *flow_label = gtk_label_new(_("Flow Control:"));
    gtk_widget_set_halign(flow_label, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), flow_label, 0, row, 1, 1);
    
    const char *flows[] = {"None", "Hardware (RTS/CTS)", "Software (XON/XOFF)", NULL};
    data->flow_combo = gtk_drop_down_new_from_strings(flows);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(data->flow_combo), 0);
    gtk_widget_set_hexpand(data->flow_combo, TRUE);
    gtk_grid_attach(GTK_GRID(grid), data->flow_combo, 1, row, 1, 1);
    
    /* 编码方式 */
    GtkWidget *encoding_label = gtk_label_new(_("Encoding:"));
    gtk_widget_set_halign(encoding_label, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), encoding_label, 2, row, 1, 1);
    
    const char *encodings[] = {"UTF-8", "GBK", "ASCII", NULL};
    data->encoding_combo = gtk_drop_down_new_from_strings(encodings);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(data->encoding_combo), 0);
    gtk_widget_set_hexpand(data->encoding_combo, TRUE);
    gtk_grid_attach(GTK_GRID(grid), data->encoding_combo, 3, row, 1, 1);
    row++;
    
    /* DTR/RTS 复选框 */
    data->dtr_check = gtk_check_button_new_with_label(_("Enable DTR"));
    gtk_grid_attach(GTK_GRID(grid), data->dtr_check, 0, row, 2, 1);
    
    data->rts_check = gtk_check_button_new_with_label(_("Enable RTS"));
    gtk_grid_attach(GTK_GRID(grid), data->rts_check, 2, row, 2, 1);
    row++;
    
    /* 读缓冲区 */
    GtkWidget *read_buf_label = gtk_label_new(_("Read Buffer:"));
    gtk_widget_set_halign(read_buf_label, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), read_buf_label, 0, row, 1, 1);
    
    data->read_buffer_entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(data->read_buffer_entry), "4096");
    gtk_widget_set_hexpand(data->read_buffer_entry, TRUE);
    gtk_grid_attach(GTK_GRID(grid), data->read_buffer_entry, 1, row, 1, 1);
    
    /* 写缓冲区 */
    GtkWidget *write_buf_label = gtk_label_new(_("Write Buffer:"));
    gtk_widget_set_halign(write_buf_label, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), write_buf_label, 2, row, 1, 1);
    
    data->write_buffer_entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(data->write_buffer_entry), "4096");
    gtk_widget_set_hexpand(data->write_buffer_entry, TRUE);
    gtk_grid_attach(GTK_GRID(grid), data->write_buffer_entry, 3, row, 1, 1);
    row++;
    
    /* 读取超时 */
    GtkWidget *read_timeout_label = gtk_label_new(_("Read Timeout:"));
    gtk_widget_set_halign(read_timeout_label, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), read_timeout_label, 0, row, 1, 1);
    
    data->read_timeout_entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(data->read_timeout_entry), "500");
    gtk_widget_set_hexpand(data->read_timeout_entry, TRUE);
    gtk_grid_attach(GTK_GRID(grid), data->read_timeout_entry, 1, row, 1, 1);
    
    /* 写入超时 */
    GtkWidget *write_timeout_label = gtk_label_new(_("Write Timeout:"));
    gtk_widget_set_halign(write_timeout_label, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), write_timeout_label, 2, row, 1, 1);
    
    data->write_timeout_entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(data->write_timeout_entry), "500");
    gtk_widget_set_hexpand(data->write_timeout_entry, TRUE);
    gtk_grid_attach(GTK_GRID(grid), data->write_timeout_entry, 3, row, 1, 1);
    
    gtk_frame_set_child(GTK_FRAME(frame), grid);
    return frame;
}

void
show_serial_dialog(GtkWindow *parent)
{
    SerialDialogData *data = g_new0(SerialDialogData, 1);
    data->parent = parent;
    data->advanced_visible = FALSE;
    
    /* 创建标准窗口 */
    data->window = GTK_WINDOW(gtk_window_new());
    gtk_window_set_title(data->window, _("New Serial Connection"));
    gtk_window_set_transient_for(data->window, parent);
    gtk_window_set_modal(data->window, FALSE);
    gtk_window_set_resizable(data->window, TRUE);
    dialog_utils_set_adaptive_default_size(data->window, parent, 520, 450);
    
    /* 主容器: 可滚动内容 + 固定底栏，避免低分辨率时按钮被挤出可视区 */
    GtkWidget *outer_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_box_append(GTK_BOX(outer_box), scroll);

    GtkWidget *main_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_start(main_box, 16);
    gtk_widget_set_margin_end(main_box, 16);
    gtk_widget_set_margin_top(main_box, 16);
    gtk_widget_set_margin_bottom(main_box, 16);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), main_box);
    
    /* 端口选择行 */
    GtkWidget *port_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    
    GtkWidget *port_label = gtk_label_new(_("Port:"));
    gtk_box_append(GTK_BOX(port_box), port_label);
    
    data->port_combo = gtk_drop_down_new(NULL, NULL);
    gtk_widget_set_hexpand(data->port_combo, TRUE);
    gtk_box_append(GTK_BOX(port_box), data->port_combo);
    
    data->refresh_btn = gtk_button_new_with_label(_("Refresh"));
    g_signal_connect(data->refresh_btn, "clicked", G_CALLBACK(on_refresh_clicked), data);
    gtk_box_append(GTK_BOX(port_box), data->refresh_btn);
    
    gtk_box_append(GTK_BOX(main_box), port_box);
    
    /* 基本设置 */
    GtkWidget *basic = create_basic_settings(data);
    gtk_box_append(GTK_BOX(main_box), basic);
    
    /* 高级设置切换按钮 */
    GtkWidget *toggle_btn = gtk_button_new_with_label(_("Show Advanced Settings"));
    gtk_widget_set_halign(toggle_btn, GTK_ALIGN_START);
    g_signal_connect(toggle_btn, "clicked", G_CALLBACK(on_advanced_toggle), data);
    gtk_box_append(GTK_BOX(main_box), toggle_btn);
    
    /* 高级设置区域 */
    data->advanced_revealer = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(data->advanced_revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
    gtk_revealer_set_reveal_child(GTK_REVEALER(data->advanced_revealer), FALSE);
    
    GtkWidget *advanced = create_advanced_settings(data);
    gtk_revealer_set_child(GTK_REVEALER(data->advanced_revealer), advanced);
    gtk_box_append(GTK_BOX(main_box), data->advanced_revealer);
    
    /* 按钮区域 */
    GtkWidget *button_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(button_box, GTK_ALIGN_END);
    gtk_widget_set_margin_top(button_box, 12);
    gtk_widget_set_margin_start(button_box, 16);
    gtk_widget_set_margin_end(button_box, 16);
    gtk_widget_set_margin_bottom(button_box, 16);
    
    GtkWidget *cancel_btn = gtk_button_new_with_label(_("Cancel"));
    g_signal_connect(cancel_btn, "clicked", G_CALLBACK(on_cancel_clicked), data);
    gtk_box_append(GTK_BOX(button_box), cancel_btn);
    
    GtkWidget *ok_btn = gtk_button_new_with_label(_("Connect"));
    gtk_widget_add_css_class(ok_btn, "suggested-action");
    g_signal_connect(ok_btn, "clicked", G_CALLBACK(on_ok_clicked), data);
    gtk_box_append(GTK_BOX(button_box), ok_btn);
    
    gtk_box_append(GTK_BOX(outer_box), button_box);
    
    /* 设置内容 */
    gtk_window_set_child(data->window, outer_box);
    
    /* 初始化串口列表 */
    refresh_ports(data);
    
    /* 从模板加载默认参数 */
    apply_template_to_dialog(data, parent);
    
    /* 连接关闭信号 */
    g_signal_connect(data->window, "destroy", G_CALLBACK(on_window_destroy), data);
    
    /* 设置默认按钮 (响应回车键) */
    gtk_window_set_default_widget(data->window, ok_btn);
    
    /* 添加按键监听 (响应ESC键) */
    GtkEventController *controller = gtk_event_controller_key_new();
    g_signal_connect(controller, "key-pressed", G_CALLBACK(on_key_pressed), data);
    gtk_widget_add_controller(GTK_WIDGET(data->window), controller);
    
    /* 显示窗口 - transient_for已设置，窗口管理器会处理居中 */
    g_signal_connect(data->window, "realize", G_CALLBACK(on_dialog_realize), parent);
    gtk_window_present(data->window);
}

/* 串口参数模板对话框：只设置默认串口参数并保存到配置，不连接串口 */
void
show_serial_template_dialog(GtkWindow *parent)
{
    SerialDialogData *data = g_new0(SerialDialogData, 1);
    data->parent = parent;
    data->advanced_visible = FALSE;

    /* 创建标准窗口 */
    data->window = GTK_WINDOW(gtk_window_new());
    gtk_window_set_title(data->window, _("Serial Parameter Template"));
    gtk_window_set_transient_for(data->window, parent);
    gtk_window_set_modal(data->window, FALSE);
    gtk_window_set_resizable(data->window, TRUE);
    dialog_utils_set_adaptive_default_size(data->window, parent, 520, 420);

    /* 主容器: 可滚动内容 + 固定底栏 */
    GtkWidget *outer_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_box_append(GTK_BOX(outer_box), scroll);

    GtkWidget *main_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_start(main_box, 16);
    gtk_widget_set_margin_end(main_box, 16);
    gtk_widget_set_margin_top(main_box, 16);
    gtk_widget_set_margin_bottom(main_box, 16);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), main_box);

    /* 提示信息：该参数将作为新串口的默认连接参数 */
    GtkWidget *hint = gtk_label_new(_("These parameters are used as the default for new serial connections."));
    gtk_widget_set_halign(hint, GTK_ALIGN_START);
    gtk_widget_add_css_class(hint, "dim-label");
    gtk_label_set_wrap(GTK_LABEL(hint), TRUE);
    gtk_box_append(GTK_BOX(main_box), hint);

    /* 基本设置 */
    GtkWidget *basic = create_basic_settings(data);
    gtk_box_append(GTK_BOX(main_box), basic);

    /* 高级设置切换按钮 */
    GtkWidget *toggle_btn = gtk_button_new_with_label(_("Show Advanced Settings"));
    gtk_widget_set_halign(toggle_btn, GTK_ALIGN_START);
    g_signal_connect(toggle_btn, "clicked", G_CALLBACK(on_advanced_toggle), data);
    gtk_box_append(GTK_BOX(main_box), toggle_btn);

    /* 高级设置区域 */
    data->advanced_revealer = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(data->advanced_revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
    gtk_revealer_set_reveal_child(GTK_REVEALER(data->advanced_revealer), FALSE);

    GtkWidget *advanced = create_advanced_settings(data);
    gtk_revealer_set_child(GTK_REVEALER(data->advanced_revealer), advanced);
    gtk_box_append(GTK_BOX(main_box), data->advanced_revealer);

    /* 按钮区域 */
    GtkWidget *button_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(button_box, GTK_ALIGN_END);
    gtk_widget_set_margin_top(button_box, 12);
    gtk_widget_set_margin_start(button_box, 16);
    gtk_widget_set_margin_end(button_box, 16);
    gtk_widget_set_margin_bottom(button_box, 16);

    GtkWidget *cancel_btn = gtk_button_new_with_label(_("Cancel"));
    g_signal_connect(cancel_btn, "clicked", G_CALLBACK(on_cancel_clicked), data);
    gtk_box_append(GTK_BOX(button_box), cancel_btn);

    GtkWidget *save_btn = gtk_button_new_with_label(_("Save"));
    gtk_widget_add_css_class(save_btn, "suggested-action");
    g_signal_connect(save_btn, "clicked", G_CALLBACK(on_template_save_clicked), data);
    gtk_box_append(GTK_BOX(button_box), save_btn);

    gtk_box_append(GTK_BOX(outer_box), button_box);

    /* 设置内容 */
    gtk_window_set_child(data->window, outer_box);

    /* 从模板加载默认参数 */
    apply_template_to_dialog(data, parent);

    /* 连接关闭信号 */
    g_signal_connect(data->window, "destroy", G_CALLBACK(on_window_destroy), data);

    /* 设置默认按钮 (响应回车键) */
    gtk_window_set_default_widget(data->window, save_btn);

    /* 添加按键监听 (响应ESC键) */
    GtkEventController *controller = gtk_event_controller_key_new();
    g_signal_connect(controller, "key-pressed", G_CALLBACK(on_key_pressed), data);
    gtk_widget_add_controller(GTK_WIDGET(data->window), controller);

    /* 显示窗口 */
    g_signal_connect(data->window, "realize", G_CALLBACK(on_dialog_realize), parent);
    gtk_window_present(data->window);
}

SerialConfig *
serial_config_new(void)
{
    SerialConfig *config = g_new0(SerialConfig, 1);
    config->baud_rate = 115200;
    config->data_bits = 8;
    config->parity = 0;
    config->stop_bits = 1;
    config->flow_control = 0;
    config->encoding = g_strdup("UTF-8");
    config->enable_dtr = FALSE;
    config->enable_rts = FALSE;
    config->read_buffer_size = 4096;
    config->write_buffer_size = 4096;
    config->read_timeout = 500;
    config->write_timeout = 500;
    return config;
}

SerialConfig *
serial_config_copy(const SerialConfig *src)
{
    if (!src) return NULL;
    
    SerialConfig *config = g_new0(SerialConfig, 1);
    config->port_name = g_strdup(src->port_name);
    config->baud_rate = src->baud_rate;
    config->data_bits = src->data_bits;
    config->parity = src->parity;
    config->stop_bits = src->stop_bits;
    config->flow_control = src->flow_control;
    config->encoding = g_strdup(src->encoding);
    config->enable_dtr = src->enable_dtr;
    config->enable_rts = src->enable_rts;
    config->read_buffer_size = src->read_buffer_size;
    config->write_buffer_size = src->write_buffer_size;
    config->read_timeout = src->read_timeout;
    config->write_timeout = src->write_timeout;
    return config;
}

void
serial_config_free(SerialConfig *config)
{
    if (config) {
        g_free(config->port_name);
        g_free(config->encoding);
        g_free(config);
    }
}
