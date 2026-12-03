icon_sizes = [
  '16x16',
  '24x24',
  '32x32',
  '48x48',
  '64x64',
  '96x96'
]

foreach icon_size: icon_sizes
  install_data(
    join_paths(icon_size, 'icon-theme-symbolic.symbolic.png'),
    install_dir: join_paths(control_center_icondir, 'Adwaita', icon_size, 'apps')
  )
endforeach

