#pragma once
#include <stdbool.h>

#include "common_rtl.h"

/* Switches hooks and operands from recomp/bank*.cfg on and off. In gameplay.c. */
void PascalArm_Hooks(bool on, const uint32 *pcs, int count);
void PascalArm_Operand(bool on, uint32 pc, uint16 value);

#define ARM(on, ...) \
  PascalArm_Hooks(on, (const uint32[]){__VA_ARGS__}, sizeof((uint32[]){__VA_ARGS__}) / sizeof(uint32))
