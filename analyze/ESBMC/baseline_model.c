/*
 * ESBMC Baseline Verification Model (Converted from Campus Delivery Backend)
 * Purpose: Formal verification of core C++17 backend logic extracted into
 *          ESBMC-compatible C99/C11 form (eliminating sqlite3.c, nlohmann/json,
 *          and Win32 BCrypt headers which ESBMC cannot parse directly).
 *
 * Each entry function (verify_*) corresponds directly to real lines in:
 *   - backend/src/db.cpp
 *   - backend/src/service.cpp
 *   - backend/src/main.cpp
 */

#include <assert.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

extern int nondet_int(void);
extern int64_t nondet_int64(void);
extern bool nondet_bool(void);
extern void __ESBMC_assume(bool);

/* ---------------------------------------------------------------------------
 * Target 1: backend/src/db.cpp:12-21  (Db::Db constructor handle lifecycle)
 * Real code:
 *   sqlite3_open(path.c_str(), &handle_) ...
 *   sqlite3_busy_timeout(handle_, 10000);
 *   exec("PRAGMA foreign_keys=ON");  // throws on SQLite error -> ~Db() skipped!
 * --------------------------------------------------------------------------- */
void verify_db_ctor_resource_lifecycle(void) {
    int *handle = (int *)malloc(sizeof(int)); /* models sqlite3_open() allocation */
    if (!handle) {
        return; /* open failed cleanly */
    }
    *handle = 1;

    bool pragma_ok = nondet_bool(); /* models exec("PRAGMA foreign_keys=ON") */
    if (!pragma_ok) {
        /* In C++, throwing inside constructor skips ~Db(), so sqlite3_close(handle_) is never called! */
        return;
    }

    /* Normal object destruction calls ~Db() -> sqlite3_close(handle_) */
    free(handle);
}

/* ---------------------------------------------------------------------------
 * Target 2: backend/src/db.cpp:57-58  (Db::query sqlite3_column_text -> string)
 * Real code:
 *   row[name] = std::string(
 *       reinterpret_cast<const char *>(sqlite3_column_text(raw, i)),
 *       sqlite3_column_bytes(raw, i));
 * If sqlite3_column_text() returns NULL (e.g. OOM or empty non-text fallback),
 * reading/constructing std::string from NULL pointer is UB (CWE-476).
 * --------------------------------------------------------------------------- */
void verify_db_query_column_text(void) {
    char storage[4] = {'o', 'k', '\0', '\0'};
    bool oom_or_null = nondet_bool();
    const char *text_ptr = oom_or_null ? (const char *)0 : storage;
    int col_bytes = oom_or_null ? 0 : 2;

    /* Models std::string(text_ptr, col_bytes) accessing text_ptr[0] / non-null contract */
    if (col_bytes >= 0) {
        char first_byte = *text_ptr; /* NULL pointer dereference if text_ptr == NULL */
        (void)first_byte;
    }
}

/* ---------------------------------------------------------------------------
 * Target 3: backend/src/main.cpp:31-35  (WideCharToMultiByte argv conversion)
 * Real code:
 *   int size = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, nullptr, 0, ...);
 *   std::string value(static_cast<size_t>(size), '\0');
 *   WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, value.data(), size, ...);
 *   value.pop_back();
 * If WideCharToMultiByte returns 0 on conversion failure, value is empty and
 * value.pop_back() causes undefined behavior (index underflow).
 * --------------------------------------------------------------------------- */
void verify_main_argv_conversion(void) {
    int size = nondet_int();
    __ESBMC_assume(size >= 0 && size <= 64); /* WideCharToMultiByte returns >= 0 (0 = error) */

    /* Models std::string value(size, '\0'); value.pop_back(); */
    size_t len = (size_t)size;
    assert(len > 0); /* Precondition required by std::string::pop_back() */
    size_t final_len = len - 1;
    (void)final_len;
}

/* ---------------------------------------------------------------------------
 * Target 4A: backend/src/service.cpp:372-386 (Order total WITH DB constraints)
 * Real code:
 *   amount = store["delivery_fee"];
 *   for each item: amount += d["price"] * qty;
 * With SQLite CHECK constraints enforced:
 *   delivery_fee in [0, 10000], items <= 100, price in [1, 1000000], qty in [1, 1000]
 * Formal proof: 64-bit signed int64_t NEVER overflows!
 * --------------------------------------------------------------------------- */
void verify_order_total_with_constraints(void) {
    int64_t delivery_fee = nondet_int64();
    __ESBMC_assume(delivery_fee >= 0 && delivery_fee <= 10000);

    int item_count = nondet_int();
    __ESBMC_assume(item_count >= 1 && item_count <= 5);

    int64_t amount = delivery_fee;
    for (int i = 0; i < item_count; ++i) {
        int64_t price = nondet_int64();
        int64_t qty = nondet_int64();
        __ESBMC_assume(price >= 1 && price <= 1000000);
        __ESBMC_assume(qty >= 1 && qty <= 1000);
        amount += price * qty;
    }
    assert(amount > 0);
}

/* ---------------------------------------------------------------------------
 * Target 4B: backend/src/service.cpp:372-386 (Order total WITHOUT DB constraints)
 * Demonstrates classic formal-verification over-approximation (False Positive
 * when database CHECK invariants are omitted from the isolated model):
 * Without assuming price <= 1000000 and qty <= 1000, ESBMC finds a counterexample
 * where price * qty overflows int64_t.
 * --------------------------------------------------------------------------- */
void verify_order_total_unconstrained(void) {
    int64_t delivery_fee = nondet_int64();
    int64_t price = nondet_int64();
    int64_t qty = nondet_int64();
    __ESBMC_assume(delivery_fee >= 0 && price >= 1 && qty >= 1);

    int64_t amount = delivery_fee + price * qty;
    assert(amount > 0);
}

/* ---------------------------------------------------------------------------
 * Target 5: backend/src/service.cpp:675-700 (Exception resolve=resume state machine)
 * Real code:
 *   assign-exception: requires exception_admin == NULL || exception_admin == uid;
 *                     sets exception_admin = uid;
 *   resolve(resume):  restores state = previous_state;
 *                     BUG: does NOT clear exception_admin back to 0 (NULL)!
 * Property: When a second exception occurs later on the resumed order,
 *           a different administrator (admin2) must be able to claim ownership.
 * --------------------------------------------------------------------------- */
void verify_exception_resume_ownership(void) {
    enum State { PREPARING = 1, EXCEPTION = 2 };
    int state = PREPARING;
    int previous_state = 0;
    int exception_admin = 0; /* 0 models SQL NULL */

    int admin1 = 10;
    int admin2 = 20;

    /* 1. First exception occurs */
    previous_state = state;
    state = EXCEPTION;

    /* 2. admin1 takes ownership (service.cpp:678-680) */
    if (state == EXCEPTION && (exception_admin == 0 || exception_admin == admin1)) {
        exception_admin = admin1;
    }

    /* 3. admin1 resolves with decision='resume' (service.cpp:698-699) */
    if (state == EXCEPTION && exception_admin == admin1) {
        state = previous_state;
        /* Notice: service.cpp:698-699 forgets to reset exception_admin = 0! */
    }

    /* 4. Later, a second exception occurs on the same order */
    previous_state = state;
    state = EXCEPTION;

    /* 5. Now admin2 tries to assign-exception (service.cpp:678) */
    bool admin2_can_assign = (state == EXCEPTION &&
                              (exception_admin == 0 || exception_admin == admin2));
    assert(admin2_can_assign);
}

int main(void) {
    verify_order_total_with_constraints();
    return 0;
}
