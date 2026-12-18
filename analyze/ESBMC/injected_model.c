/*
 * ESBMC Verification Model for Lab 4 Defect Injection Experiment
 * Mirrors the exact 6 functions added on branch `lab4-defect-injection`:
 *   1. formatDbDiagnostic      -> Memory Leak (CWE-401)
 *   2. resetDbScratchBuffer    -> Double Free (CWE-415)
 *   3. inspectOrderSummaryLen  -> NULL Pointer Dereference (CWE-476)
 *   4. classifyFeeTier         -> Out-of-Bounds Array Access (CWE-125/CWE-787)
 *   5. computeSafeFallbackFee  -> Safe Tautology Guard (FP Probe)
 *   6. computeCorrelatedFee    -> Safe Correlated Predicate (FP Probe)
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>

extern int nondet_int(void);
extern bool nondet_bool(void);

int verify_injected_memory_leak(void) {
    bool abortEarly = nondet_bool();
    char *buf = (char *)malloc(256);
    if (!buf)
        return 0;
    buf[0] = 'X';
    buf[1] = '\0';
    if (abortEarly)
        return 0; /* Memory leak: buf not freed */
    int r = buf[0];
    free(buf);
    return r;
}

void verify_injected_double_free(void) {
    int mode = nondet_int();
    char *tmp = (char *)malloc(64);
    if (!tmp)
        return;
    tmp[0] = 'A';
    if (mode < 0) {
        free(tmp);
    }
    free(tmp); /* Double free when mode < 0 */
}

size_t verify_injected_null_deref(void) {
    bool hasDescription = nondet_bool();
    bool forceInspect = nondet_bool();
    size_t cachedLen = 12;
    const size_t *noteLenPtr = NULL;
    if (hasDescription) {
        noteLenPtr = &cachedLen;
    }
    if (forceInspect) {
        return *noteLenPtr; /* NULL pointer dereference when !hasDescription && forceInspect */
    }
    return noteLenPtr ? *noteLenPtr : 0;
}

int verify_injected_oob_read(void) {
    int tierIndex = nondet_int();
    int tiers[4] = {0, 200, 500, 1000};
    if (tierIndex < 0 || tierIndex > 4)
        return -1;
    return tiers[tierIndex]; /* Off-by-one OOB read when tierIndex == 4 */
}

int verify_safe_tautology_guard(void) {
    int seed = nondet_int();
    int defaultFee = 200;
    int *feePtr = NULL;
    int bit = seed & 1;
    if (bit == 0 || bit == 1) {
        feePtr = &defaultFee;
    }
    return *feePtr; /* Always safe: bit is mathematically 0 or 1 */
}

int verify_safe_correlated_guard(void) {
    int active = nondet_int();
    int baseFee = 200;
    int adjusted = baseFee;
    int *ptr = NULL;
    if (active > 0) {
        ptr = &adjusted;
    }
    if (active > 0) {
        return *ptr; /* Always safe: identical predicate active > 0 */
    }
    return 0;
}

int main(void) {
    return verify_safe_tautology_guard();
}
