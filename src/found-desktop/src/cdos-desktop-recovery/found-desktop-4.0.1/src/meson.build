subdir('st')
subdir('tray')
subdir('gvc')
subdir('ui')
subdir('applets')

cdos_cflags = [
  '-DCLUTTER_ENABLE_EXPERIMENTAL_API',
  '-DCOGL_ENABLE_EXPERIMENTAL_API',
  '-DVERSION="@0@"'.format(meson.project_version()),
  '-DLOCALEDIR="@0@"'.format(localedir),
  '-DDATADIR="@0@"'.format(datadir),
  '-DG_LOG_DOMAIN="Desktop"',
  '-DCDOS_LIBEXECDIR="@0@"'.format(libexecdir),
  '-DCDOS_DATADIR="@0@"'.format(pkgdatadir),
  '-DCDOS_PKGLIBDIR="@0@"'.format(pkglibdir)
]

install_rpath = ':'.join([mutter_typelibdir, pkglibdir])

cdos_desktop_deps = [
  gio_unix_dep,
  libxml_dep,
  gtk_dep,
  atk_bridge_dep,
  gdk_x11_dep,
#  clutter_dep,
#  cogl_pango_dep,
  cogl_dep,
  dependency('xfixes'),
  startup_dep,
  polkit_dep,
  libsystemd_dep,
  nm_deps,
  gnome_menu_dep,
  canberra_dep,
  canberra_gtk_dep,
  accountsservice_dep,
  upower_glib_dep,
  caribou_dep,
]

libcdos_public_headers = [
  'cdos-app.h',
  'cdos-app-system.h',
  'cdos-app-usage.h',
  'cdos-base-mount-operation.h',
  'cdos-base-util.h',
  'cdos-debug.h',
  'cdos-doc-system.h',
  'cdos-embedded-window.h',
  'cdos-gtk-embed.h',
  'cdos-global.h',
  'cdos-input-method.h',
  'cdos-screenshot.h',
  'cdos-stack.h',
  'cdos-tray-icon.h',
  'cdos-tray-manager.h',
  'cdos-window-tracker.h',
  'cdos-wm.h',
  'cdos-recently-parser.c'
]

libcdos_private_headers = [
  'cdos-app-private.h',
  'cdos-app-system-private.h',
  'cdos-global-private.h',
  'cdos-window-tracker-private.h',
  'cdos-wm-private.h'
]

libcdos_sources = [
  'cdos-app.c',
  'cdos-app-system.c',
  'cdos-app-usage.c',
  'cdos-base-mount-operation.c',
  'cdos-base-util.c',
  'cdos-debug.c',
  'cdos-doc-system.c',
  'cdos-embedded-window.c',
  'cdos-embedded-window-private.h',
  'cdos-global.c',
  'cdos-gtk-embed.c',
  'cdos-input-method.c',
  'cdos-input-method-fcitx.c',
  'cdos-plugin.c',
  'cdos-screenshot.c',
  'cdos-stack.c',
  'cdos-tray-icon.c',
  'cdos-tray-manager.c',
  'cdos-window-tracker.c',
  'cdos-wm.c',
  'cdos-recently-parser.c'
]

libcdos_private_sources = []

if get_option('enable_recorder')
    libcdos_sources += ['cdos-recorder.c']
    libcdos_public_headers += ['cdos-recorder.h']

    libcdos_private_sources += ['cdos-recorder-src.c']
    libcdos_private_headers += ['cdos-recorder-src.h']

    cdos_desktop_deps += recorder_deps
endif


libcdos_enums = gnome.mkenums('cdos-enum-types',
  h_template: 'cdos-enum-types.h.in',
  c_template: 'cdos-enum-types.c.in',
  sources: libcdos_public_headers
)

libcdos_marshal = gnome.genmarshal('cdos-marshal',
  sources: ['cdos-marshal.list'],
  prefix: '_cdos_marshal',
  internal: true,
  valist_marshallers: true
)

libcdos_gir_sources = [
  libcdos_enums,
  libcdos_public_headers,
  libcdos_sources,
  libcdos_marshal,
  ui_headers,
  ui_sources
]

libcdos_no_gir_sources = [
  libcdos_private_headers,
  libcdos_private_sources,
  ui_private_headers,
  applets_headers,
  applets_sources,
  sni_dbus_generated,
  keybindings_dbus_generated
]

libcdos = library('cdos-desktop',
  sources: libcdos_gir_sources + libcdos_no_gir_sources,
  dependencies: cdos_desktop_deps + [libst_dep, mutter_dep, m_dep, bfd_dep, dependency('libfound-desktop-4')],
  include_directories: [conf_inc, st_inc, include_directories('tray'), include_directories('ui'), include_directories('applets')],
  c_args: cdos_cflags,
  link_with: [libtray, libgvc],
  build_rpath: mutter_typelibdir,
  install_rpath: install_rpath,
  install_dir: pkglibdir,
  install: true
)

libcdos_dep = declare_dependency(link_with: libcdos)

libcdos_gir_includes = [
  'Clutter-@0@'.format(mutter_api_version),
  'ClutterX11-@0@'.format(mutter_api_version),
  'Meta-@0@'.format(mutter_api_version),
  'PolkitAgent-1.0'
]

if have_networkmanager
  libcdos_gir_includes += ['NM-1.0']
endif

if get_option('static_st')
  libcdos_gir_includes += [
    libgvc_gir[0]
  ]
else
  libcdos_gir_includes += [
    libgvc_gir[0],
    libst_gir[0]
  ]
endif

#gnome.generate_gir(libcdos,
#  sources: libcdos_gir_sources,
#  nsversion: '0.1',
#  namespace: 'Cdos',
#  includes: libcdos_gir_includes,
#  extra_args: ['--quiet'],
#  install_dir_gir: pkgdatadir,
#  install_dir_typelib: pkglibdir,
#  install: true
#)

executable('cdos-desktop', 'main.c',
  c_args: cdos_cflags,
  dependencies: cdos_desktop_deps + [mutter_dep, libcdos_dep, libst_dep],
  include_directories: [conf_inc, st_inc, include_directories('tray')],
  build_rpath: mutter_typelibdir,
  install_rpath: install_rpath,
  install: true
)

executable('cdos-user-verify', 'cdos-user-verify.c',
  dependencies: [gio_dep, pam_dep],
  include_directories: [conf_inc],
  install_rpath: install_rpath,
  install_dir: pkglibdir,
  install: true
)

apt_tools_cflags = [
  '-DLOCALEDIR="@0@"'.format(localedir),
  '-DG_LOG_DOMAIN="apt-tools-remove"'
]

executable('apt-tools-remove', 'applets/menu/apt-polkit.c',
  c_args: apt_tools_cflags,
  dependencies: [gio_dep, gtk_dep],
  include_directories: [conf_inc],
  install_rpath: install_rpath,
  install: true
)
