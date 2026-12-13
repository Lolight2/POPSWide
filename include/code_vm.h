#ifndef POPSWIDE_CODE_VM_H
#define POPSWIDE_CODE_VM_H
#include "patch_engine.h"
#define PW_VM_MAX_CODES 512
typedef struct { uint32_t word, value; } PwCode;
typedef struct {
    unsigned char owned[PW_VM_MAX_CODES];
    /* Opt-in POPS adaptation: snapshot eligible ordinary writes in RAM only. */
    unsigned int snapshot;
    uint32_t original[PW_VM_MAX_CODES], replacement[PW_VM_MAX_CODES];
} PwVmState;
typedef struct {
    unsigned int conditions_failed, guard_missed, writes_unchanged, guards_already_applied;
    unsigned int restore_skipped, restore_conflicted;
} PwVmReport;
/* Original ordered GameShark/DuckStation memory semantics, 2 MiB RAM only.
 * Entire program is validated before callbacks or writes. Unsupported = reject.
 * A7/A8 restore source originals. Explicit snapshot mode also restores owned
 * ordinary writes from RAM snapshots; it never invents upstream originals. */
int pw_vm_validate(const PwCode *code, unsigned int count);
int pw_vm_run(const PwBus *bus, const PwCode *code, unsigned int count,
              PwVmState *state, unsigned int *changed);
int pw_vm_run_report(const PwBus *bus, const PwCode *code, unsigned int count,
                     PwVmState *state, unsigned int *changed, PwVmReport *report);
int pw_vm_restore(const PwBus *bus, const PwCode *code, unsigned int count,
                  PwVmState *state, unsigned int *changed);
int pw_vm_restore_report(const PwBus *bus, const PwCode *code, unsigned int count,
                         PwVmState *state, unsigned int *changed, PwVmReport *report);
/* Non-mutating eligibility probe: at least one currently reachable A7/A8
 * expected value must match. This is candidate evidence, NOT a revision hash. */
int pw_vm_probe(const PwBus *bus, const PwCode *code, unsigned int count);
int pw_vm_guarded_only(const PwCode *code, unsigned int count);
#endif
