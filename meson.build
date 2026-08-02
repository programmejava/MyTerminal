project('myterminal', 'c',
  version: '0.1.0',
  meson_version: '>= 0.59.0',
  default_options: [
    'warning_level=2',
    'c_std=gnu17',
  ],
)

# 国际化支持
i18n = import('i18n')

# 配置文件
config_h = configuration_data()
config_h.set_quoted('PACKAGE_NAME', meson.project_name())
config_h.set_quoted('PACKAGE_VERSION', meson.project_version())
config_h.set_quoted('GETTEXT_PACKAGE', meson.project_name())
config_h.set_quoted('LOCALEDIR', join_paths(get_option('prefix'), get_option('localedir')))

configure_file(
  output: 'config.h',
  configuration: config_h,
)

# 添加config.h所在目录到include路径
add_project_arguments([
  '-I' + meson.project_build_root(),
], language: 'c')

# 依赖
gtk4_dep = dependency('gtk4', version: '>= 4.6')
adwaita_dep = dependency('libadwaita-1', version: '>= 1.0')
vte_dep = dependency('vte-2.91-gtk4', required: false)
serialport_dep = dependency('libserialport', required: false)
ssh_dep = dependency('libssh', required: false)
json_glib_dep = dependency('json-glib-1.0')
gio_dep = dependency('gio-2.0')
openssl_dep = dependency('openssl', required: true)

# 可选依赖检查
if vte_dep.found()
  add_project_arguments('-DHAVE_VTE=1', language: 'c')
endif

if serialport_dep.found()
  add_project_arguments('-DHAVE_SERIALPORT=1', language: 'c')
endif

if ssh_dep.found()
  add_project_arguments('-DHAVE_SSH=1', language: 'c')
endif

subdir('src')
subdir('data')
subdir('po')
