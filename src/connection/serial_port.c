/*
 * MyTerminal - 串口终端程序
 * serial_port.c - 串口通信封装实现
 */

#include "serial_port.h"

#ifdef HAVE_SERIALPORT
#include <libserialport.h>
#endif

#include <fcntl.h>
#include <unistd.h>
#include <termios.h>
#include <dirent.h>
#include <string.h>
#include <sys/ioctl.h>

struct _SerialPort {
#ifdef HAVE_SERIALPORT
    struct sp_port *sp;
#else
    int fd;
    struct termios old_tio;
#endif
    gboolean is_open;
};

/* 枚举可用串口 */
char **
serial_port_list(void)
{
#ifdef HAVE_SERIALPORT
    struct sp_port **ports;
    if (sp_list_ports(&ports) != SP_OK) {
        return NULL;
    }
    
    int count = 0;
    for (struct sp_port **p = ports; *p; p++) count++;
    
    char **result = g_new0(char *, count + 1);
    for (int i = 0; i < count; i++) {
        result[i] = g_strdup(sp_get_port_name(ports[i]));
    }
    
    sp_free_port_list(ports);
    return result;
#else
    /* 手动扫描 /dev 目录 */
    GPtrArray *arr = g_ptr_array_new();
    DIR *dir = opendir("/dev");
    
    if (dir) {
        struct dirent *entry;
        while ((entry = readdir(dir)) != NULL) {
            if (g_str_has_prefix(entry->d_name, "ttyUSB") ||
                g_str_has_prefix(entry->d_name, "ttyACM") ||
                g_str_has_prefix(entry->d_name, "ttyS") ||
                g_str_has_prefix(entry->d_name, "ttyAMA")) {
                char *path = g_strdup_printf("/dev/%s", entry->d_name);
                g_ptr_array_add(arr, path);
            }
        }
        closedir(dir);
    }
    
    g_ptr_array_add(arr, NULL);
    return (char **)g_ptr_array_free(arr, FALSE);
#endif
}

SerialPort *
serial_port_new(void)
{
    SerialPort *port = g_new0(SerialPort, 1);
#ifdef HAVE_SERIALPORT
    port->sp = NULL;
#else
    port->fd = -1;
#endif
    port->is_open = FALSE;
    return port;
}

void
serial_port_free(SerialPort *port)
{
    if (port) {
        serial_port_close(port);
        g_free(port);
    }
}

#ifndef HAVE_SERIALPORT
static speed_t
get_baud_speed(int baud)
{
    switch (baud) {
        case 300: return B300;
        case 1200: return B1200;
        case 2400: return B2400;
        case 4800: return B4800;
        case 9600: return B9600;
        case 19200: return B19200;
        case 38400: return B38400;
        case 57600: return B57600;
        case 115200: return B115200;
        case 230400: return B230400;
        case 460800: return B460800;
        case 921600: return B921600;
        default: return B115200;
    }
}
#endif

gboolean
serial_port_open(SerialPort *port, const SerialConfig *config)
{
    if (!port || !config || !config->port_name) return FALSE;

    int parity_idx = CLAMP(config->parity, 0, 4);
    int flow_idx = CLAMP(config->flow_control, 0, 2);
    
#ifdef HAVE_SERIALPORT
    if (sp_get_port_by_name(config->port_name, &port->sp) != SP_OK) {
        return FALSE;
    }
    
    if (sp_open(port->sp, SP_MODE_READ_WRITE) != SP_OK) {
        sp_free_port(port->sp);
        port->sp = NULL;
        return FALSE;
    }
    
    sp_set_baudrate(port->sp, config->baud_rate);
    sp_set_bits(port->sp, config->data_bits);
    
    enum sp_parity parity[] = {SP_PARITY_NONE, SP_PARITY_ODD, SP_PARITY_EVEN, 
                                SP_PARITY_MARK, SP_PARITY_SPACE};
    sp_set_parity(port->sp, parity[parity_idx]);
    sp_set_stopbits(port->sp, config->stop_bits);
    
    enum sp_flowcontrol flow[] = {SP_FLOWCONTROL_NONE, SP_FLOWCONTROL_RTSCTS, 
                                   SP_FLOWCONTROL_XONXOFF};
    sp_set_flowcontrol(port->sp, flow[flow_idx]);
    
    if (config->enable_dtr) sp_set_dtr(port->sp, SP_DTR_ON);
    if (config->enable_rts) sp_set_rts(port->sp, SP_RTS_ON);
    
    port->is_open = TRUE;
    return TRUE;
#else
    port->fd = open(config->port_name, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (port->fd < 0) return FALSE;
    
    /* 保存旧设置 */
    tcgetattr(port->fd, &port->old_tio);
    
    struct termios tio;
    memset(&tio, 0, sizeof(tio));
    
    tio.c_cflag = CREAD | CLOCAL;
    
    /* 数据位 */
    switch (config->data_bits) {
        case 5: tio.c_cflag |= CS5; break;
        case 6: tio.c_cflag |= CS6; break;
        case 7: tio.c_cflag |= CS7; break;
        default: tio.c_cflag |= CS8; break;
    }
    
    /* 校验位 */
    if (config->parity == 1) { /* Odd */
        tio.c_cflag |= PARENB | PARODD;
    } else if (config->parity == 2) { /* Even */
        tio.c_cflag |= PARENB;
    }
    
    /* 停止位 */
    if (config->stop_bits == 2) {
        tio.c_cflag |= CSTOPB;
    }
    
    /* 流控制 */
    if (config->flow_control == 1) { /* Hardware */
        tio.c_cflag |= CRTSCTS;
    } else if (config->flow_control == 2) { /* Software */
        tio.c_iflag |= IXON | IXOFF;
    }
    
    /* 波特率 */
    speed_t speed = get_baud_speed(config->baud_rate);
    cfsetispeed(&tio, speed);
    cfsetospeed(&tio, speed);
    
    /* 非规范模式 */
    tio.c_lflag = 0;
    tio.c_oflag = 0;
    tio.c_cc[VMIN] = 0;
    tio.c_cc[VTIME] = 1;
    
    tcflush(port->fd, TCIFLUSH);
    tcsetattr(port->fd, TCSANOW, &tio);
    
    /* DTR/RTS */
    int status;
    ioctl(port->fd, TIOCMGET, &status);
    if (config->enable_dtr) status |= TIOCM_DTR; else status &= ~TIOCM_DTR;
    if (config->enable_rts) status |= TIOCM_RTS; else status &= ~TIOCM_RTS;
    ioctl(port->fd, TIOCMSET, &status);
    
    port->is_open = TRUE;
    return TRUE;
#endif
}

void
serial_port_close(SerialPort *port)
{
    if (!port || !port->is_open) return;
    
#ifdef HAVE_SERIALPORT
    if (port->sp) {
        sp_close(port->sp);
        sp_free_port(port->sp);
        port->sp = NULL;
    }
#else
    if (port->fd >= 0) {
        tcsetattr(port->fd, TCSANOW, &port->old_tio);
        close(port->fd);
        port->fd = -1;
    }
#endif
    
    port->is_open = FALSE;
}

gssize
serial_port_read(SerialPort *port, guint8 *buffer, gsize size)
{
    if (!port || !port->is_open || !buffer) return -1;
    
#ifdef HAVE_SERIALPORT
    return sp_nonblocking_read(port->sp, buffer, size);
#else
    return read(port->fd, buffer, size);
#endif
}

gssize
serial_port_write(SerialPort *port, const guint8 *buffer, gsize size)
{
    if (!port || !port->is_open || !buffer) return -1;
    
#ifdef HAVE_SERIALPORT
    return sp_nonblocking_write(port->sp, buffer, size);
#else
    return write(port->fd, buffer, size);
#endif
}

gboolean
serial_port_is_open(SerialPort *port)
{
    return port && port->is_open;
}

int
serial_port_get_fd(SerialPort *port)
{
#ifdef HAVE_SERIALPORT
    if (port && port->sp) {
        int fd = -1;
        if (sp_get_port_handle(port->sp, &fd) == SP_OK) {
            return fd;
        }
    }
    return -1;
#else
    return port ? port->fd : -1;
#endif
}

void
serial_port_set_dtr(SerialPort *port, gboolean state)
{
    if (!port || !port->is_open) return;
    
#ifdef HAVE_SERIALPORT
    sp_set_dtr(port->sp, state ? SP_DTR_ON : SP_DTR_OFF);
#else
    int status;
    ioctl(port->fd, TIOCMGET, &status);
    if (state) status |= TIOCM_DTR; else status &= ~TIOCM_DTR;
    ioctl(port->fd, TIOCMSET, &status);
#endif
}

void
serial_port_set_rts(SerialPort *port, gboolean state)
{
    if (!port || !port->is_open) return;
    
#ifdef HAVE_SERIALPORT
    sp_set_rts(port->sp, state ? SP_RTS_ON : SP_RTS_OFF);
#else
    int status;
    ioctl(port->fd, TIOCMGET, &status);
    if (state) status |= TIOCM_RTS; else status &= ~TIOCM_RTS;
    ioctl(port->fd, TIOCMSET, &status);
#endif
}
