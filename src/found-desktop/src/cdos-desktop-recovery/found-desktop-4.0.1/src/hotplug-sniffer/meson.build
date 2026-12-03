hotplug_sources = [
  'hotplug-mimetypes.h',
  'cdos-mime-sniffer.h',
  'cdos-mime-sniffer.c',
  'hotplug-sniffer.c'
]

executable('cdos-desktop-hotplug-sniffer', hotplug_sources,
  dependencies: [gio_dep, gdk_pixbuf_dep],
  include_directories: include_directories('../..'),
  install_dir: libexecdir,
  install: true
)
