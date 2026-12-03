project('found-desktop', 'c',
  version: '3.36.4',
  meson_version: '>= 0.47.0',
  license: 'GPLv2+'
)

split_version = meson.project_version().split('.')

api_version = '1.0'
mutter_api_version = '6'

clutter_pc = 'mutter-clutter-' + mutter_api_version
cogl_pc = 'mutter-cogl-' + mutter_api_version
cogl_pango_pc = 'mutter-cogl-pango-' + mutter_api_version
libmutter_pc = 'libmutter-' + mutter_api_version

croco_req = '>= 0.6.2'
gio_req = '>= 2.29.10'
gi_req = '>= 1.49.1'
gtk_req = '>= 3.0.0'
cogl_req = '>= 1.22.1'
clutter_req = '>= 1.26.1'
mutter_req = '>= 3.36.4'
polkit_req = '>= 0.100'
schemas_req = '>= 3.22.0'
startup_req = '>= 0.11'

bt_req = '>= 3.9.0'
gst_req = '>= 0.11.92'
nm_req = '>= 1.6.0'
secret_req = '>= 0.18'

gnome = import('gnome')
i18n  = import('i18n')

prefix = get_option('prefix')

bindir = join_paths(prefix, get_option('bindir'))
datadir = join_paths(prefix, get_option('datadir'))
libdir = join_paths(prefix, get_option('libdir'))
libexecdir = join_paths(prefix, get_option('libexecdir'))
mandir = join_paths(prefix, get_option('mandir'))
sysconfdir = get_option('sysconfdir')

pkgdatadir = join_paths(datadir, meson.project_name())
pkglibdir = join_paths(libdir, meson.project_name())

autostartdir = join_paths(sysconfdir, 'xdg', 'autostart')
convertdir = join_paths(datadir, 'GConf', 'gsettings')
desktopdir = join_paths(datadir, 'applications')
ifacedir = join_paths(datadir, 'dbus-1', 'interfaces')
localedir = join_paths(datadir, 'locale')
portaldir = join_paths(datadir, 'xdg-desktop-portal', 'portals')
schemadir = join_paths(datadir, 'glib-2.0', 'schemas')
servicedir = join_paths(datadir, 'dbus-1', 'services')

# XXX: Once https://github.com/systemd/systemd/issues/9595 is fixed and we can
# depend on this version, replace with something like:
# systemduserunitdir = systemd_dep.get_pkgconfig_variable('systemduserunitdir',
#                                                         define_variable: ['prefix', prefix])
# and uncomment systemd_dep below
systemduserunitdir = join_paths(prefix, 'lib', 'systemd', 'user')

atk_bridge_dep = dependency('atk-bridge-2.0')
gdk_x11_dep = dependency('gdk-x11-3.0')
gdk_pixbuf_dep = dependency('gdk-pixbuf-2.0')
gi_dep = dependency('gobject-introspection-1.0', version: gi_req)
gio_dep = dependency('gio-2.0', version: gio_req)
gio_unix_dep = dependency('gio-unix-2.0', version: gio_req)
gtk_dep = dependency('gtk+-3.0', version: gtk_req)
libxml_dep = dependency('libxml-2.0')
croco_dep = dependency('libcroco-0.6', version: croco_req)
clutter_dep = dependency(clutter_pc, version: clutter_req)
cogl_dep = dependency(cogl_pc, version: cogl_req)
cogl_pango_dep = dependency(cogl_pango_pc, version: cogl_req)
mutter_dep = dependency(libmutter_pc, version: mutter_req)
polkit_dep = dependency('polkit-agent-1', version: polkit_req)
startup_dep = dependency('libstartup-notification-1.0', version: startup_req)
x11_dep = dependency('x11')
schemas_dep = dependency('gsettings-desktop-schemas', version: schemas_req)
canberra_dep = dependency('libcanberra')
canberra_gtk_dep = dependency('libcanberra-gtk3')
upower_glib_dep = dependency('upower-glib')
gudev = dependency('gudev-1.0')
gnome_menu_dep = dependency('libgnome-menu-3.0')
accountsservice_dep = dependency('accountsservice')
caribou_dep = dependency('caribou-1.0')

recorder_deps = []
if get_option('enable_recorder')
  gst_dep = dependency('gstreamer-1.0', version: gst_req, required: false)
  gst_base_dep = dependency('gstreamer-base-1.0', required: false)
  recorder_deps += [gst_dep, gst_base_dep, gtk_dep, x11_dep]
endif

nm_deps = []
nm_deps += dependency('libnm', version: nm_req)
nm_deps += dependency('libsecret-1', version: secret_req)
have_networkmanager = true

libsystemd_dep = dependency('libsystemd')
# XXX: see systemduserunitdir
systemd_dep = dependency('systemd')
have_systemd = true

bash_completion = dependency('bash-completion', required: false)
fcitx = dependency('fcitx', required: false)

mutter_typelibdir = mutter_dep.get_pkgconfig_variable('typelibdir')
#sassc = find_program('sassc')

cc = meson.get_compiler('c')

m_dep = cc.find_library('m', required: true)
pam_dep = cc.find_library('pam', required: true)

bfd_dep = cc.find_library('bfd', required: true)
cpu = host_machine.cpu()

cdata = configuration_data()

if cpu == 'sw_64'
  cdata.set('__SW64__', true)
endif

cdata.set_quoted('GETTEXT_PACKAGE', meson.project_name())
cdata.set_quoted('VERSION', meson.project_version())
cdata.set_quoted('PACKAGE_NAME', meson.project_name())
cdata.set_quoted('PACKAGE_VERSION', meson.project_version())

cdata.set('HAVE_NETWORKMANAGER', have_networkmanager)
cdata.set('HAVE_SYSTEMD', have_systemd)

cdata.set('HAVE_FDWALK', cc.has_function('fdwalk'))
cdata.set('HAVE_MALLINFO', cc.has_function('mallinfo'))
cdata.set('HAVE_SYS_RESOURCE_H', cc.has_header('sys/resource.h'))
cdata.set('HAVE__NL_TIME_FIRST_WEEKDAY',
  cc.has_header_symbol('langinfo.h', '_NL_TIME_FIRST_WEEKDAY')
)

enable_alsa = get_option('alsa')
 if enable_alsa
   alsa_deps = dependency('alsa')
 endif
cdata.set('HAVE_ALSA', enable_alsa)

cdata.set('HAVE_META_WORKSPACE_MANAGER_SHOW_DESKTOP',
          cc.has_function('meta_workspace_manager_show_desktop',
                          dependencies : mutter_dep) and
          cc.has_function('meta_workspace_get_showing_desktop',
                          dependencies : mutter_dep)
)

cdata.set('HAVE_META_WINDOW_TILE',
          cc.has_header_symbol('meta/window.h', 'meta_window_tile',
                               dependencies : mutter_dep)
)

cdata.set('HAVE_META_WINDOW_TILE_SYMBOL',
          cc.has_function('meta_window_tile',
                          dependencies : mutter_dep)
)

cdata.set('HAVE_META_WINDOW_CAN_TILE_SIDE_BY_SIDE',
          cc.has_header_symbol('meta/window.h', 'meta_window_can_tile_side_by_side',
                               dependencies : mutter_dep)
)

cdata.set('HAVE_META_WINDOW_CAN_TILE_SIDE_BY_SIDE_SYMBOL',
          cc.has_function('meta_window_can_tile_side_by_side',
                          dependencies : mutter_dep)
)

cdata.set('HAVE_META_MONITOR_MANAGER_HAS_LAPTOP_PANEL',
          cc.has_header_symbol('meta/meta-monitor-manager.h',
                               'meta_monitor_manager_has_laptop_panel',
                               dependencies : mutter_dep)
)

buildtype = get_option('buildtype')
if buildtype != 'plain'
  all_warnings = [
    '-fno-strict-aliasing',
    '-Waggregate-return',
    '-Warray-bounds',
    '-Wpointer-arith',
    '-Wmissing-declarations',
    '-Wimplicit-function-declaration',
    '-Wformat=2',
    '-Wformat-nonliteral',
    '-Wformat-security',
    '-Wstrict-prototypes',
    '-Wmissing-prototypes',
    '-Wnested-externs',
    '-Wold-style-definition',
    '-Wundef',
    '-Wunused',
    '-Wunused-but-set-variable',
    '-Wcast-align',
    '-Wmissing-noreturn',
    '-Wmissing-format-attribute',
    '-Wmissing-include-dirs',
    '-Wlogical-op',
    '-Wignored-qualifiers',
    '-Wunreachable-code',
    '-Werror=redundant-decls',
    '-Werror=implicit',
    '-Werror=nonnull',
    '-Werror=init-self',
    '-Werror=main',
    '-Werror=missing-braces',
    '-Werror=sequence-point',
    '-Werror=return-type',
    '-Werror=trigraphs',
    '-Werror=array-bounds',
    '-Werror=address',
    '-Werror=int-to-pointer-cast',
    '-Werror=pointer-to-int-cast',
    '-Werror=empty-body',
    '-Werror=write-strings',
    '-Werror',
  ]
  supported_warnings = cc.get_supported_arguments(all_warnings)
  #supported_warnings = all_warnings
  add_project_arguments(supported_warnings, language: 'c')
endif

if get_option('debug')
  debug_c_args = [
    '-DG_ENABLE_DEBUG',
    '-fno-omit-frame-pointer'
  ]
  supported_debug_c_args = cc.get_supported_arguments(debug_c_args)
  add_project_arguments(supported_debug_c_args, language: 'c')
endif

config_h = configure_file(
  input: 'config.h.meson',
  output: 'config.h',
  configuration: cdata
)

conf_inc = include_directories('.')

po_dir = join_paths(meson.current_source_dir(), 'po')

subdir('src')

if get_option('tests')
  subdir('tests')
endif

if get_option('gtk_doc')
  subdir('docs/reference')
endif

meson.add_install_script('data/meson-postinstall.sh')

#summary_build = {
#  'buildtype': get_option('buildtype'),
#  'debug': get_option('debug'),
#}

#summary_dirs = {
#  'prefix': get_option('prefix'),
#  'bindir': get_option('bindir'),
#  'libdir': get_option('libdir'),
#  'libexecdir': get_option('libexecdir'),
#  'datadir': get_option('datadir'),
#}

#summary(summary_dirs, section: 'Directories')
#summary(summary_build, section: 'Build Configuration')

summary_build = '''
Build Configuration:
    found-desktop version :      @0@
    buildtype            :      @1@
    debug                :      @2@
    gtk_doc              :      @3@
    tests                :      @4@
'''.format(
        meson.project_version(),
        get_option('buildtype'),
        get_option('debug'),
        get_option('gtk_doc'),
        get_option('tests'),
    )
message(summary_build)

summary_dirs = '''
Directories:
    prefix     :      @0@
    bindir     :      @1@
    libdir     :      @2@
    libexecdir :      @3@
    datadir    :      @4@
    sysconfdir :      @5@
    mandir     :      @6@
'''.format(
        get_option('prefix'),
        get_option('bindir'),
        get_option('libdir'),
        get_option('libexecdir'),
        get_option('datadir'),
        get_option('sysconfdir'),
        get_option('mandir'),
    )
message(summary_dirs)
