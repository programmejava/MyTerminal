# 源文件列表
myterminal_sources = files(
  'main.c',
  'i18n.c',
  'app/application.c',
  'app/window.c',
  'ui/menubar.c',
  'ui/tab_manager.c',
  'ui/statusbar.c',
  'ui/welcome_page.c',
  'ui/dialogs/serial_dialog.c',
  'ui/dialogs/ssh_dialog.c',
  'ui/dialogs/netserial_dialog.c',
  'ui/dialogs/forward_dialog.c',
  'ui/dialogs/dialog_utils.c',
  'ui/dialogs/settings_dialog.c',
  'terminal/terminal_tab.c',
  'terminal/serial_terminal.c',
  'terminal/ssh_terminal.c',
  'terminal/net_terminal.c',
  'terminal/server_terminal.c',
  'connection/serial_port.c',
  'connection/ssh_client.c',
  'connection/net_client.c',
  'connection/net_server.c',
  'connection/ssh_tunnel.c',
  'config/app_config.c',
  'config/session_manager.c',
  'sftp/sftp_client.c',
  'utils/hex_utils.c',
  'utils/logger.c',
  'utils/file_transfer.c',
  'utils/secret_utils.c',
  'ui/quick_command_bar.c',
  'ui/session_sidebar.c',
  'ui/tile_container.c',
  'ui/dialogs/keyword_dialog.c',
  'ui/dialogs/alert_log_dialog.c',
  'ui/dialogs/tunnel_dialog.c',
  'ui/split_container.c',
  'ui/multi_exec_bar.c',
  'ui/sftp_panel.c',
  'ui/widgets/serial_plotter.c',
)

# 依赖列表
myterminal_deps = [
  gtk4_dep,
  adwaita_dep,
  json_glib_dep,
  gio_dep,
  openssl_dep,
]

# 添加可选依赖
if vte_dep.found()
  myterminal_deps += vte_dep
endif

if serialport_dep.found()
  myterminal_deps += serialport_dep
endif

if ssh_dep.found()
  myterminal_deps += ssh_dep
endif

# 可执行文件
executable('myterminal',
  myterminal_sources,
  dependencies: myterminal_deps,
  install: true,
)
