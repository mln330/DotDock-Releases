#pragma once
#include <stddef.h>
#include <cstring>
inline void esp_fill_random(void* p,size_t n){std::memset(p,7,n);}
