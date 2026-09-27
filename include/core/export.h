#ifndef VNTLIB_EXPORT_H
#define VNTLIB_EXPORT_H

#ifdef VNTLIB_SHARED
    #ifdef _MSC_VER
        #ifdef VNTLIB_EXPORTS
            #define VNTLIB_API __declspec(dllexport)
        #else
            #define VNTLIB_API __declspec(dllimport)
        #endif
    #else
        #ifdef VNTLIB_EXPORTS
            #define VNTLIB_API __attribute__((visibility("default")))
        #else
            #define VNTLIB_API
        #endif
    #endif
#else
    #define VNTLIB_API
#endif


#define __NAMESPACE__ nvt

#define __NVT_BEGIN namespace __NAMESPACE__ {
#define __NVT_END }

#endif // VNTLIB_EXPORT_H
