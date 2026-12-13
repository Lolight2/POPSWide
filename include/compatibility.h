#ifndef POPSWIDE_COMPATIBILITY_H
#define POPSWIDE_COMPATIBILITY_H
#include "code_vm.h"
/* Conservative generic subset for source codes without original values:
 * non-overlapping 8/16/32-bit constant writes to MIPS immediate instructions.
 * Byte writes must lie in the low immediate half; all widths preserve opcode/registers.
 * Runtime requires unchanged opcode/register fields and loaded neighbours.
 * This is instruction-shape evidence, never an exact executable revision. */
int pw_direct_shape(const PwCode *,unsigned int);
/* 0 = mismatched/not loaded, 1 = already replaced, 2 = ready to change. */
int pw_direct_ready(const PwBus *,const PwCode *,unsigned int);
/* Empty/no matching serial: 0; chosen id matches: 1; other id: -1; malformed: -2. */
int pw_candidate_choice(const char *,const char *,const unsigned char *);
#endif
