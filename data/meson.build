# Desktop文件
desktop_file = configure_file(
  input: 'com.github.myterminal.desktop.in',
  output: 'com.github.myterminal.desktop',
  configuration: configuration_data(),
)

install_data(desktop_file,
  install_dir: join_paths(get_option('datadir'), 'applications')
)

install_data('com.github.myterminal.svg',
  install_dir: join_paths(get_option('datadir'), 'icons/hicolor/scalable/apps')
)
