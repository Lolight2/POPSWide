#include "code_vm.h"

static unsigned int width(unsigned int op) {
    if ((op >= 0x30 && op <= 0x32) || (op >= 0xE0 && op <= 0xE3) ||
        op == 0xA8 || op == 0xC3 || op == 0xC4) return 1;
    if ((op >= 0x80 && op <= 0x82) || (op >= 0xD0 && op <= 0xD3) ||
        op == 0xA6 || op == 0xA7 || op == 0xC0 || op == 0xC5 || op == 0xC6) return 2;
    if ((op >= 0x90 && op <= 0x92) || (op >= 0xA0 && op <= 0xA4)) return 4;
    return 0;
}
static int conditional(unsigned int op) {
    return (op >= 0xA0 && op <= 0xA3) || (op >= 0xD0 && op <= 0xD3) || (op >= 0xE0 && op <= 0xE3);
}
static int block(unsigned int op) {
    return op == 0xA4 || op == 0xC0 || (op >= 0xC3 && op <= 0xC6);
}
static int write_op(unsigned int op) {
    return (op >= 0x30 && op <= 0x32) || (op >= 0x80 && op <= 0x82) ||
           (op >= 0x90 && op <= 0x92) || (op >= 0xA6 && op <= 0xA8);
}
static uint32_t mask(unsigned int w) { return w == 4 ? 0xFFFFFFFFU : (1U << (w * 8)) - 1U; }
int pw_vm_validate(const PwCode *code, unsigned int count) {
    unsigned int i;
    if (!code || !count || count > PW_VM_MAX_CODES) return PW_INVALID;
    for (i = 0; i < count; ++i) {
        unsigned int op = code[i].word >> 24, at = code[i].word & 0xFFFFFFU, w = width(op);
        uint32_t limit;
        if (!op) {
            if (code[i].word || (code[i].value != 0 && code[i].value != 0xFFFF)) return PW_INVALID;
            continue;
        }
        if (!w || at % w || at > 0x200000U - w) return PW_INVALID;
        limit = op == 0xA6 || op == 0xA7 ? 0xFFFFFFFFU : (op == 0xA8 ? 0xFFFF : mask(w));
        if (code[i].value > limit || (conditional(op) && i + 1 == count)) return PW_INVALID;
    }
    return PW_OK;
}
static int valid_bus(const PwBus *b) { return b && b->size >= 0x200000 && b->read && b->write; }
static int comparison(unsigned int op, uint32_t current, uint32_t value) {
    switch (op & 3U) {
        case 0: return current == value;
        case 1: return current != value;
        case 2: return current < value;
        default: return current > value;
    }
}
/* A failed chained condition skips through the next non-condition inclusive.
 * A failed block skips to the FIRST separator, matching source semantics. */
static unsigned int next(const PwBus *bus, const PwCode *code, unsigned int count, unsigned int i) {
    unsigned int op = code[i].word >> 24, w = width(op);
    uint32_t value = bus->read(bus->context, code[i].word & 0xFFFFFFU, w);
    int pass;
    if (conditional(op)) {
        if (comparison(op, value, code[i].value)) return i + 1;
        while (i < count && conditional(code[i].word >> 24)) ++i;
        return i < count ? i + 1 : count;
    }
    pass = op == 0xC3 || op == 0xC5 ? value < code[i].value :
           (op == 0xC4 || op == 0xC6 ? value > code[i].value : value == code[i].value);
    ++i;
    if (pass) return i;
    while (i < count) {
        if (!code[i].word && code[i].value == 0xFFFF) return i + 1;
        ++i;
    }
    return count;
}
int pw_vm_run_report(const PwBus *bus, const PwCode *code, unsigned int count,
                     PwVmState *state, unsigned int *changed, PwVmReport *report) {
    unsigned int i = 0;
    if (changed) *changed = 0;
    if (report) *report = (PwVmReport){0};
    if (!changed || !state || !valid_bus(bus) || pw_vm_validate(code, count)) return PW_INVALID;
    while (i < count) {
        unsigned int op = code[i].word >> 24, at = code[i].word & 0xFFFFFFU, w = width(op);
        uint32_t before, after;
        if (!op) { ++i; continue; }
        if (conditional(op) || block(op)) {
            unsigned int from = i; i = next(bus, code, count, i);
            if (report && i > from + 1) ++report->conditions_failed;
            continue;
        }
        before = bus->read(bus->context, at, w); after = code[i].value & mask(w);
        if (op == 0xA6 || op == 0xA7 || op == 0xA8) {
            uint32_t expected = code[i].value >> (w * 8);
            if (before != after) state->owned[i] = 0;
            if (before != expected) {
                if (report) {if(before==after) ++report->guards_already_applied;else ++report->guard_missed;}
                ++i; continue;
            }
        } else if ((op & 0xFU) == 1) after = before | after;
        else if ((op & 0xFU) == 2) after = before & ~after;
        if (before != after) {
            bus->write(bus->context, at, w, after);
            if (bus->read(bus->context, at, w) != after) return PW_MISMATCH;
            ++*changed;
            if (op == 0xA7 || op == 0xA8) state->owned[i] = 1;
            else if(state->snapshot) {
                if(state->owned[i]!=2 || before!=state->replacement[i]) state->original[i]=before;
                state->replacement[i]=after;state->owned[i]=2;
            }
        } else if (report) ++report->writes_unchanged;
        ++i;
    }
    return PW_OK;
}
int pw_vm_run(const PwBus *bus, const PwCode *code, unsigned int count,
              PwVmState *state, unsigned int *changed) {
    return pw_vm_run_report(bus,code,count,state,changed,0);
}
int pw_vm_restore_report(const PwBus *bus, const PwCode *code, unsigned int count,
                         PwVmState *state, unsigned int *changed, PwVmReport *report) {
    unsigned int i; int result=PW_OK;
    if (changed) *changed = 0;
    if (report) *report = (PwVmReport){0};
    if (!changed || !state || !valid_bus(bus) || pw_vm_validate(code, count)) return PW_INVALID;
    /* Snapshot writes restore in reverse instruction order. Source A7/A8
     * restoration below keeps its original semantics and ownership rules. */
    for(i=count;i>0;) {
        unsigned int at,w;--i;
        if(state->owned[i]!=2) continue;
        at=code[i].word&0xFFFFFFU;w=width(code[i].word>>24);
        if(bus->read(bus->context,at,w)==state->replacement[i]) {
            bus->write(bus->context,at,w,state->original[i]);
            if(bus->read(bus->context,at,w)!=state->original[i]) {result=PW_MISMATCH;continue;}
            ++*changed;
        } else if(report && bus->read(bus->context,at,w)!=state->original[i]) ++report->restore_conflicted;
        state->owned[i]=0;
    }
    /* Source disable ignores conditions. Ownership narrows it deliberately to
     * avoid reverting another plugin's pre-existing replacement. */
    for (i = 0; i < count; ++i) {
        unsigned int op = code[i].word >> 24, w = width(op), at = code[i].word & 0xFFFFFFU;
        if (state->owned[i] && (op == 0xA7 || op == 0xA8)) {
            if (bus->read(bus->context, at, w) == (code[i].value & mask(w))) {
                bus->write(bus->context, at, w, code[i].value >> (w * 8));
                if (bus->read(bus->context, at, w) != code[i].value >> (w * 8)) {
                    result=PW_MISMATCH; continue; /* Retain ownership for a later retry. */
                }
                ++*changed;
            } else if (report && bus->read(bus->context, at, w) != code[i].value >> (w * 8))
                ++report->restore_conflicted;
            state->owned[i] = 0;
        } else if (report && (op == 0xA7 || op == 0xA8)) {
            ++report->restore_skipped;
        }
    }
    return result;
}
int pw_vm_restore(const PwBus *bus, const PwCode *code, unsigned int count,
                  PwVmState *state, unsigned int *changed) {
    return pw_vm_restore_report(bus,code,count,state,changed,0);
}
int pw_vm_probe(const PwBus *bus, const PwCode *code, unsigned int count) {
    unsigned int i = 0;
    if (!valid_bus(bus) || pw_vm_validate(code, count)) return 0;
    while (i < count) {
        unsigned int op = code[i].word >> 24, w = width(op);
        if (conditional(op) || block(op)) { i = next(bus, code, count, i); continue; }
        if ((op == 0xA7 || op == 0xA8) &&
            bus->read(bus->context, code[i].word & 0xFFFFFFU, w) == code[i].value >> (w * 8)) return 1;
        ++i;
    }
    return 0;
}
int pw_vm_guarded_only(const PwCode *code, unsigned int count) {
    unsigned int i; int found = 0;
    if (pw_vm_validate(code, count)) return 0;
    for (i = 0; i < count; ++i) {
        unsigned int op = code[i].word >> 24;
        if (op == 0xA7 || op == 0xA8) found = 1;
        else if (write_op(op)) return 0;
    }
    return found;
}
