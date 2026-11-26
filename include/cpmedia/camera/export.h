#ifndef CPMEDIA_CAMERA_EXPORT_H
#define CPMEDIA_CAMERA_EXPORT_H

#if defined(_WIN32) || defined(__CYGWIN__)
#  if defined(CPMEDIA_CAMERA_STATIC)
#    define CPMEDIA_CAMERA_API
#  elif defined(CPMEDIA_CAMERA_BUILD)
#    define CPMEDIA_CAMERA_API __declspec(dllexport)
#  else
#    define CPMEDIA_CAMERA_API __declspec(dllimport)
#  endif
#elif defined(CPMEDIA_CAMERA_BUILD)
#  define CPMEDIA_CAMERA_API __attribute__((visibility("default")))
#else
#  define CPMEDIA_CAMERA_API
#endif

#if defined(__GNUC__) || defined(__clang__)
#  define CPMEDIA_CAMERA_HIDDEN __attribute__((visibility("hidden")))
#else
#  define CPMEDIA_CAMERA_HIDDEN
#endif

#endif // CPMEDIA_CAMERA_EXPORT_H
