/*
 * MyTerminal - 串口终端程序
 * main.c - 程序入口
 */

#include <gtk/gtk.h>
#include <adwaita.h>
#include <locale.h>

#include "app/application.h"
#include "config.h"

int main(int argc, char *argv[])
{
    /* 设置本地化 */
    setlocale(LC_ALL, "");
    
    /* 创建并运行应用程序 */
    MyTerminalApp *app = my_terminal_app_new();
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    
    return status;
}
