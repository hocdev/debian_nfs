project('mutter', 'c',
  version: '3.36.9',
  meson_version: '>= 0.50.0',
  license: 'GPLv2+'
)

cc = meson.get_compiler('c')
pkg = import('pkgconfig')
gnome = import('gnome')
libmutter_api_version = '6'
pkgname = 'mutter-' + libmutter_api_version
prefix = get_option('prefix')
pkglibdir = join_paths(prefix, get_option('libdir'), pkgname)
pcdir = join_paths(prefix, get_option('libdir'), 'pkgconfig')
includedir = join_paths(prefix, get_option('includedir'))
localedir = join_paths(prefix, get_option('localedir'))

have_gl = true
have_gles2 = true
have_x11 = true
have_glx = true
have_egl = true
have_egl_xlib = true
have_wayland = true
have_profiler = false
have_introspection = false
# The packaged Cogl library exports its linked test fixtures.
have_cogl_tests = true
have_installed_tests = false

m_dep = cc.find_library('m')
glib_dep = dependency('glib-2.0')
gobject_dep = dependency('gobject-2.0')
graphene_dep = dependency('graphene-gobject-1.0')
cairo_dep = dependency('cairo')
gmodule_no_export_dep = dependency('gmodule-no-export-2.0')
gdk_pixbuf_dep = dependency('gdk-pixbuf-2.0')
wayland_server_dep = dependency('wayland-server')
egl_dep = dependency('egl')
x11_dep = dependency('x11')
xext_dep = dependency('xext')
xfixes_dep = dependency('xfixes')
xdamage_dep = dependency('xdamage')
xcomposite_dep = dependency('xcomposite')
xrandr_dep = dependency('xrandr')
gl_dep = dependency('gl')
gles2_dep = dependency('glesv2')
pango_dep = dependency('pango')
pangocairo_dep = dependency('pangocairo')

gl_libname = 'libGL.so.1'
gles2_libname = 'libGLESv2.so.2'
add_project_arguments('-D_GNU_SOURCE', language: 'c')
subdir('cogl')

sysconfdir = get_option('sysconfdir')
have_native_backend = true
have_pango_ft2 = true
have_libwacom = true
atk_dep = dependency('atk')
cairo_gobject_dep = dependency('cairo-gobject')
gio_dep = dependency('gio-unix-2.0')
json_glib_dep = dependency('json-glib-1.0')
fribidi_dep = dependency('fribidi')
gthread_dep = dependency('gthread-2.0')
pangoft2_dep = dependency('pangoft2')
wayland_egl_dep = dependency('wayland-egl')
xi_dep = dependency('xi')
xtst_dep = dependency('xtst')
libwacom_dep = dependency('libwacom')

subdir('clutter')
