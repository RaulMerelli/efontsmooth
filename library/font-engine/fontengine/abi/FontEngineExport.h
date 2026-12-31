#ifndef FONT_ENGINE_EXPORT_H
#define FONT_ENGINE_EXPORT_H

#if defined(_WIN32) && defined(FONT_ENGINE_BUILD)
#define FE_FONTENGINE_API __declspec(dllexport)
#elif defined(_WIN32)
#define FE_FONTENGINE_API __declspec(dllimport)
#elif defined(__GNUC__)
#define FE_FONTENGINE_API __attribute__((visibility("default")))
#else
#define FE_FONTENGINE_API
#endif

#endif
