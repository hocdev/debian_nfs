gresources = gnome.compile_resources(
  'nemo-resources', 'nemo.gresource.xml',
  source_dir: '.',
  c_name: 'nemo',
  install_header: false,
  install: false
)


install_data('nemo-style-application.css',
        install_dir:  join_paths('/usr/share/themes/', 'Panda/gtk-3.0'),
        rename: 'gtk-nemo.css',
)
install_data('nemo-dark-style-application.css',
        install_dir:  join_paths('/usr/share/themes/', 'DarkPanda/gtk-3.0'),
        rename: 'gtk-nemo.css',

)