#ifndef LP_CPUID_H
#define LP_CPUID_H
#include "lp_model.h"
#include <stddef.h>
/* Copies the 48 byte CPUID brand string without the spaces around it, as Linux does:
 * Intel pads it on the left, AMD on the right. */
void lp_cpu_brand(char *out, size_t n, const char raw[48]);
/* Fills vendor, model_name, family, model, stepping and flags from the CPUID
 * instruction. Works in user mode on any x86_64 OS. On other CPUs it writes
 * "unknown" values and returns -1. Does not touch ncpu or mhz. */
int lp_cpu_from_cpuid(lp_cpu_t *c);
#endif
