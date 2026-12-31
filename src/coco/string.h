/* cmoc has all of its library in one header, except this. */
#ifndef BLUFFER_STRING_H
#define BLUFFER_STRING_H

#include <cmoc.h>

/* The program only looks at how strings begin; this is smaller. */
#define strncmp(a, b, n) memcmp(a, b, n)

char *strncat(char *to, const char *from, size_t max);

#endif
