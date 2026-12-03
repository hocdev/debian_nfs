st_headers = [
  'st-adjustment.h',
  'st-bin.h',
  'st-border-image.h',
  'st-box-layout.h',
  'st-button.h',
  'st-clipboard.h',
  'st-drawing-area.h',
  'st-entry.h',
  'st-focus-manager.h',
  'st-icon.h',
  'st-icon-colors.h',
  'st-im-text.h',
  'st-image-content.h',
  'st-label.h',
  'st-scrollable.h',
  'st-scroll-bar.h',
  'st-scroll-view.h',
  'st-scroll-view-fade.h',
  'st-settings.h',
  'st-shadow.h',
  'st-texture-cache.h',
  'st-theme.h',
  'st-theme-context.h',
  'st-theme-node.h',
  'st-types.h',
  'st-viewport.h',
  'st-widget.h',
  'st-widget-accessible.h'
]

st_includes = []
foreach include : st_headers
  st_includes += '#include <@0@>'.format(include)
endforeach

st_h_data = configuration_data()
st_h_data.set('includes', '\n'.join(st_includes))

st_h = configure_file(
  input: 'st.h.in',
  output: 'st.h',
  configuration: st_h_data
)

st_inc = include_directories('.', '..')

st_private_headers = [
  'st-private.h',
  'st-theme-private.h',
  'st-theme-node-private.h',
  'st-theme-node-transition.h'
]

# please, keep this sorted alphabetically
st_sources = [
  'st-adjustment.c',
  'st-bin.c',
  'st-border-image.c',
  'st-box-layout.c',
  'st-button.c',
  'st-clipboard.c',
  'st-drawing-area.c',
  'st-entry.c',
  'st-focus-manager.c',
  'st-icon.c',
  'st-icon-colors.c',
  'st-im-text.c',
  'st-image-content.c',
  'st-label.c',
  'st-private.c',
  'st-scrollable.c',
  'st-scroll-bar.c',
  'st-scroll-view.c',
  'st-scroll-view-fade.c',
  'st-settings.c',
  'st-shadow.c',
  'st-texture-cache.c',
  'st-theme.c',
  'st-theme-context.c',
  'st-theme-node.c',
  'st-theme-node-drawing.c',
  'st-theme-node-transition.c',
  'st-tooltip.c',
  'st-viewport.c',
  'st-widget.c'
]

st_enums = gnome.mkenums_simple('st-enum-types',
  #h_template: 'st-enum-types.h.in',
  #c_template: 'st-enum-types.c.in',
  sources: st_headers,
  header_prefix:'''
#if !defined(ST_H_INSIDE) && !defined(ST_COMPILATION)
#error "Only <st/st.h> can be include directly."
#endif'''
)

st_gir_sources = st_sources + st_headers + st_enums

st_cflags = [
  '-I@0@/src'.format(meson.source_root()),
  '-I@0@'.format(meson.build_root()),
  '-DPREFIX="@0@"'.format(prefix),
  '-DLIBDIR="@0@"'.format(libdir),
  '-DG_LOG_DOMAIN="St"',
  '-DST_COMPILATION',
  '-DCLUTTER_ENABLE_EXPERIMENTAL_API',
  '-DCOGL_ENABLE_EXPERIMENTAL_API',
  '-DPACKAGE_DATA_DIR="@0@"'.format(pkgdatadir)
]

enable_static = get_option('static_st')

if enable_static
  libst_static = static_library('st',
    sources: st_gir_sources,
    c_args: st_cflags,
    dependencies: [clutter_dep,
                   cogl_dep,
                   gtk_dep,
                   croco_dep,
                   m_dep,
                   mutter_dep],
    build_rpath: mutter_typelibdir,
    )
  libst = libst_static
else
  # Currently meson requires a shared library for building girs
  libst_shared = library('st-1.0',
    sources: st_gir_sources,
    c_args: st_cflags,
    dependencies: [clutter_dep,
                   cogl_dep,
#                  cogl_pango_dep,
                   gtk_dep,
                   croco_dep,
                   m_dep,
                   mutter_dep],
    build_rpath: mutter_typelibdir,
    #link_args: '-Wl,-rpath=' + mutter_typelibdir,
    install_rpath: mutter_typelibdir,
    install_dir: pkglibdir,
    install: true
  )
  libst = libst_shared
endif

libst_dep = declare_dependency(link_with: libst,
  sources: st_enums[1],
)

test_theme = executable('test-theme',
  sources: 'test-theme.c',
  c_args: st_cflags,
  dependencies: [mutter_dep, gtk_dep],
  build_rpath: mutter_typelibdir,
  link_with: libst
)

test('CSS styling support', test_theme,
  workdir: meson.current_source_dir()
)

if not enable_static
  libst_gir = gnome.generate_gir(libst,
    sources: st_gir_sources,
    nsversion: '1.0',
    namespace: 'St',
    includes: ['Clutter-' + mutter_api_version, 'Meta-' + mutter_api_version, 'Gtk-3.0'],
    dependencies: [mutter_dep],
    include_directories: include_directories('..', mutter_typelibdir),
    extra_args: ['-DST_COMPILATION', '--quiet'],
    install_dir_gir: pkgdatadir,
    install_dir_typelib: pkglibdir,
    install: true
  )
endif
