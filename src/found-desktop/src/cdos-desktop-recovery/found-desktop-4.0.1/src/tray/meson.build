tray_sources = [
  'na-tray-child.c',
  'na-tray-child.h',
  'na-tray-manager.c',
  'na-tray-manager.h'
]

libtray = static_library('tray', tray_sources,
  dependencies: [clutter_dep, gtk_dep],
  include_directories: conf_inc
)
