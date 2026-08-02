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

# AppStream metadata (软件中心 / AppImageHub 兼容)
install_data('com.github.myterminal.metainfo.xml',
  install_dir: join_paths(get_option('datadir'), 'metainfo')
)

# appimagetool 会查找旧式命名 .appdata.xml；复制一份同内容以兼容
appdata_file = configure_file(
  input: 'com.github.myterminal.metainfo.xml',
  output: 'com.github.myterminal.appdata.xml',
  copy: true,
)
install_data(appdata_file,
  install_dir: join_paths(get_option('datadir'), 'metainfo')
)
