#pragma once
#ifndef LANG_H
#define LANG_H

// Sulfur++ (sfpp) Language Constants
// All language-level constants, version info, keywords, limits

#define SFPP_LANG_NAME        "Sulfur++"
#define SFPP_LANG_SHORT_NAME  "sfpp"
#define SFPP_FILE_EXT         ".sfpp"

// Version - single source of truth
#define SFPP_VERSION_MAJOR    2
#define SFPP_VERSION_MINOR    0
#define SFPP_VERSION_PATCH    0
#define SFPP_VERSION_STAGE    "R"    // A=Alpha, B=Beta, T=Test, R=Release
#define SFPP_VERSION_CODENAME "H₂SO₄"
#define SFPP_VERSION_STRING   "V2.0 - H₂SO₄"

// All versions derive from single source
#define SFPP_LANG_VERSION_STRING  SFPP_VERSION_STRING
#define SFPP_RUNTIME_VERSION      SFPP_VERSION_STRING
#define SFPP_COMPILER_VERSION     SFPP_VERSION_STRING

// Language specification version
#define SFPP_SPEC_VERSION     "2.0"

// Build info
#define SFPP_BUILD_DATE       __DATE__
#define SFPP_BUILD_TIME       __TIME__

// Language limits
#define SFPP_MAX_IDENT_LEN        256
#define SFPP_MAX_STRING_LEN       (1024 * 1024)   // 1MB
#define SFPP_MAX_ARRAY_LEN        (1024 * 1024)
#define SFPP_MAX_RECURSION_DEPTH  1000
#define SFPP_MAX_CALL_STACK       5000
#define SFPP_MAX_COROUTINES       10000
#define SFPP_COROUTINE_STACK_SIZE (256 * 1024)    // 256KB per coroutine
#define SFPP_CORO_STACK_SIZE      SFPP_COROUTINE_STACK_SIZE  // alias

// Type sizes (bytes)
#define SFPP_SIZE_INT       8
#define SFPP_SIZE_FLOAT     8
#define SFPP_SIZE_BOOL      1
#define SFPP_SIZE_CHAR      1
#define SFPP_SIZE_PTR       8

// Default values
#define SFPP_DEFAULT_INT    0
#define SFPP_DEFAULT_FLOAT  0.0
#define SFPP_DEFAULT_BOOL   false
#define SFPP_DEFAULT_CHAR   '\0'

// Keywords (count for validation)
#define SFPP_KEYWORD_COUNT  58

// Language version alias
#define SFPP_LANG_VERSION_STRING  SFPP_VERSION_STRING

// Built-in functions count
#define SFPP_BUILTIN_FN_COUNT  85

// Feature flags
#define SFPP_FEATURE_COROUTINES    1
#define SFPP_FEATURE_ASYNC_AWAIT   1
#define SFPP_FEATURE_PIPELINE      1
#define SFPP_FEATURE_PATTERN_MATCH 1
#define SFPP_FEATURE_GENERICS      1
#define SFPP_FEATURE_TRAITS        1
#define SFPP_FEATURE_MODULES       1
#define SFPP_FEATURE_FFI           1
#define SFPP_FEATURE_JIT           1  // JIT compilation
#define SFPP_FEATURE_AOT           1  // AOT compilation / embedded support

// Standard library modules
#define SFPP_STD_MODULES \
    "std/io", "std/string", "std/math", "std/time", \
    "std/collections", "std/json", "std/fs", "std/net", \
    "std/process", "std/encoding", "std/crypto", "std/rand", \
    "std/ffi", "std/os", "std/thread", "std/async"

// Built-in functions count
#define SFPP_BUILTIN_FN_COUNT  85

// Runtime constants
#define SFPP_GC_THRESHOLD      (64 * 1024 * 1024)  // 64MB
#define SFPP_GC_MIN_INTERVAL   10000               // 10ms
#define SFPP_STACK_SIZE        (8 * 1024 * 1024)   // 8MB main stack

// Debug
#ifdef NDEBUG
#define SFPP_DEBUG 0
#else
#define SFPP_DEBUG 1
#endif

// Export macro for shared library
#if defined(_WIN32)
    #ifdef SFPP_EXPORTS
    #define SFPP_API __declspec(dllexport)
    #else
    #define SFPP_API __declspec(dllimport)
    #endif
#else
    #define SFPP_API __attribute__((visibility("default")))
#endif

#endif // LANG_H