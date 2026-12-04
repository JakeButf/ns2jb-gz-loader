// Test-only newlib lock types required by the official libounce FS headers.
// The verifier never uses locking; no target SDK declaration is replaced.
#pragma once
#include <stdint.h>
typedef uint32_t _LOCK_T;
typedef struct { _LOCK_T lock; uint32_t counter; } _LOCK_RECURSIVE_T;
typedef uint32_t _COND_T;
