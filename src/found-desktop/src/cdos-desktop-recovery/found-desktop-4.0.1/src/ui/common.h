#ifndef __CDOS_UI_COMMON_H__
#define __CDOS_UI_COMMON_H__

#if !defined(true)
#define true 1
#endif
#if !defined(false)
#define false 0
#endif

#undef max
#undef MAX
#if defined __USE_GNU && __GNUC__ >= 5
#define max(a,b) ({__auto_type _a=(a);\
                   __auto_type _b=(b);\
                   _a > _b ? _a : _b;\
                  })
#else
#define max(a,b) (a)>(b)?(a):(b)
#endif
#define MAX(a,b) max(a, b)

#undef min
#undef MIN
#if defined __USE_GNU && __GNUC__ >= 5
#define min(a,b) ({__auto_type _a=(a);\
                   __auto_type _b=(b);\
                   _a > _b ? _b : _a;\
                 })
#else
#define min(a,b) (a)>(b)?(b):(a)
#endif
#define MIN(a,b) min(a,b)

#if defined __USE_GNU && __GNUC__ >= 5
#define mod(a,b) ({__auto_type _a=(a);\
                   __auto_type _b=(b);\
                   (_a+_b)%_b;\
                  })
#else
#define mod(a,b) ((a)+(b))%(b)
#endif
#define MOD(a,b) mod(a,b)

#define _add_actor(actor,child) clutter_actor_add_child((ClutterActor *)actor, (ClutterActor *)child)
#define _remove_actor(actor,child) clutter_actor_remove_child((ClutterActor *)actor, (ClutterActor *)child)

#endif // __CDOS_UI_COMMON_H__
