#ifndef __CDOS_TYPES_H__
#define __CDOS_TYPES_H__

typedef struct
{
    int x;
    int y;
} vec2i;

typedef struct
{
    float x;
    float y;
} vec2f;

typedef struct
{
    double x;
    double y;
} vec2d;

typedef struct
{
    float x;
    float y;
    double scale;
} vec3fd;

typedef struct
{
    int width;
    int height;
} sizei;

typedef struct
{
    float width;
    float height;
} sizef;

typedef struct
{
    double width;
    double height;
} sized;
#endif // __CDOS_TYPES_H__
