panels_list += cappletname
desktop = 'found-@0@-panel.desktop'.format(cappletname)

desktop_in = configure_file(
  input: desktop + '.in.in',
  output: desktop + '.in',
  configuration: desktop_conf
)

i18n.merge_file(
  type: 'desktop',
  input: desktop_in,
  output: desktop,
  po_dir: po_dir,
  install: true,
  install_dir: control_center_desktopdir
)

sources = files(
  'cc-info-contact-panel.c'
)

resource_data = files(
  'cc-info-contact-panel.ui'
)

pixmap_dir = join_paths(control_center_pkgdatadir, 'pixmaps')

install_data(
  'found-contact.png',
  'found-ltd.png',
  'found-service.png',
  install_dir: pixmap_dir
)

sources += gnome.compile_resources(
  'cc-' + cappletname + '-resources',
  cappletname + '.gresource.xml',
  c_name: 'cc_' + cappletname.underscorify (),
  dependencies: resource_data,
  export: true
)

deps = common_deps + [
  dependency('libgtop-2.0')
]

panels_libs += static_library(
  cappletname,
  sources: sources,
  include_directories: [ top_inc, common_inc ],
  dependencies: deps,
  c_args: cflags
)
