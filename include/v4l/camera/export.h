#ifndef V4L_CAM_EXPORT_H
#define V4L_CAM_EXPORT_H

#if defined(_WIN32) || defined(__CYGWIN__)
#  if defined(V4L_CAM_STATIC)
#    define V4L_CAM_API
#  elif defined(V4L_CAM_BUILD)
#    define V4L_CAM_API __declspec(dllexport)
#  else
#    define V4L_CAM_API __declspec(dllimport)
#  endif
#elif defined(V4L_CAM_BUILD)
#  define V4L_CAM_API __attribute__((visibility("default")))
#else
#  define V4L_CAM_API
#endif

#if defined(__GNUC__) || defined(__clang__)
#  define V4L_CAM_HIDDEN __attribute__((visibility("hidden")))
#else
#  define V4L_CAM_HIDDEN
#endif

#endif // V4L_CAM_EXPORT_H
