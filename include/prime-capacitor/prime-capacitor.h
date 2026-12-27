/*
This file is part of Prime Capacitor
prime-capacitor.h
Author(s): Gabriel Mongefranco
Created: 2026-11-28
Last Modified: 2026-12-27
Summary: C interface of the exact library: is prime, next prime, and previous
         prime for unsigned 64-bit integers and for decimal numbers of up to
         131,072 bits, the optional larger prime table, prime counts,
         factoring and helpers modulo a prime for 64-bit integers,
         factoring of decimal numbers of up to 2,097,152 bits, and the
         primality proofs for large numbers with their certificates.
Notes: See README file for documentation and full license information.

Copyright © 2026 Gabriel Mongefranco

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>.
*/

#ifndef PRIME_CAPACITOR_PRIME_CAPACITOR_H
#define PRIME_CAPACITOR_PRIME_CAPACITOR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Marks the functions that a shared library exports. PRIME_CAPACITOR_SHARED is
 * defined by the build system when the library is built or used as a shared
 * library; a static library needs no marking.
 */
#if defined(PRIME_CAPACITOR_SHARED)
#  if defined(_WIN32)
#    if defined(PRIME_CAPACITOR_BUILDING)
#      define PRIME_CAPACITOR_API __declspec(dllexport)
#    else
#      define PRIME_CAPACITOR_API __declspec(dllimport)
#    endif
#  else
#    define PRIME_CAPACITOR_API __attribute__((visibility("default")))
#  endif
#else
#  define PRIME_CAPACITOR_API
#endif

/*
 * Marks a C++ exception class that is defined in a header. On Linux and macOS
 * the program and a shared library must agree on the identity of the class, or
 * the program cannot catch the exception by its type. Windows matches
 * exception types by name and needs no marking.
 */
#if defined(_WIN32)
#  define PRIME_CAPACITOR_TYPE_API
#elif defined(__GNUC__) || defined(__clang__)
#  define PRIME_CAPACITOR_TYPE_API __attribute__((visibility("default")))
#else
#  define PRIME_CAPACITOR_TYPE_API
#endif

/* The largest prime that fits in 64 bits: 2^64 - 59. No next prime is reported at or above it. */
#define PC_LARGEST_PRIME_U64 UINT64_C(18446744073709551557)

/*
 * The largest table limit that pc_table_create accepts: 2^40. A table with this
 * limit needs about 36.7 GB of memory, because a table uses one byte for every
 * 30 integers.
 */
#define PC_TABLE_MAX_LIMIT UINT64_C(1099511627776)

/* The largest x that pc_count_primes_u64 accepts: 10^14. */
#define PC_COUNT_MAX_LIMIT UINT64_C(100000000000000)

/* The largest n that pc_nth_prime_u64 accepts: the number of primes up to 10^14. */
#define PC_NTH_PRIME_MAX_INDEX UINT64_C(3204941750802)

/*
 * The largest number of bits that the functions for large numbers accept:
 * 131,072 (2^17). A number of this size has up to 39,457 decimal digits.
 */
#define PC_BIG_INTEGER_MAX_BITS 131072

/*
 * A buffer of this many characters holds any result of the functions for
 * large numbers: 39,457 digits for a 131,072-bit number plus the closing null
 * character.
 */
#define PC_DECIMAL_BUFFER_SIZE 39458

/*
 * The largest number of bits that the C++ BigInteger class can hold:
 * 2,097,152 (2^21). Arithmetic on BigInteger values works up to this size,
 * while is prime, next prime, and previous prime accept only numbers of up to
 * PC_BIG_INTEGER_MAX_BITS bits.
 */
#define PC_BIG_INTEGER_CAPACITY_BITS 2097152

/*
 * A buffer of this many characters holds any number of up to
 * PC_BIG_INTEGER_CAPACITY_BITS bits in decimal: 631,306 digits for
 * 2^2097152 - 1 plus the closing null character.
 */
#define PC_CAPACITY_DECIMAL_BUFFER_SIZE 631307

/*
 * The largest thread count that the functions for large numbers with a
 * thread count accept: 64.
 */
#define PC_MAX_THREAD_COUNT 64

/*
 * The thread count that asks for one thread for each processor, as the
 * system reports it, and at most PC_MAX_THREAD_COUNT. When the system reports
 * no count, the call uses one thread.
 */
#define PC_ALL_PROCESSORS 0

/*
 * The most distinct prime factors that a 64-bit number can have: 15. The
 * product of the first 16 primes is above 2^64, so a buffer of this many
 * pc_prime_factor entries holds the factors of any 64-bit number.
 */
#define PC_MAX_PRIME_FACTORS_U64 15

/* The number of primes below 2^64. The n-th prime fits in 64 bits for every n up to this value. */
#define PC_PRIMES_BELOW_2_TO_64 UINT64_C(425656284035217743)

#ifdef __cplusplus
extern "C" {
#endif

/* Outcome of a call that can fail or that can have no answer. */
typedef enum pc_status {
    PC_OK = 0,               /* The call succeeded and the result was stored. */
    PC_NO_RESULT = 1,        /* The answer does not exist or does not fit in 64 bits. */
    PC_INVALID_ARGUMENT = 2, /* A required pointer was null, or an argument was outside its range. */
    PC_LIMIT_TOO_LARGE = 3,  /* The table limit is above PC_TABLE_MAX_LIMIT or does not fit in memory addressing. */
    PC_OUT_OF_MEMORY = 4,    /* The memory for a prime table could not be allocated. */
    PC_INTERNAL_ERROR = 5,   /* The library detected a defect in itself. Please report it. */
    PC_INVALID_NUMBER = 6,   /* The text is not a decimal integer. */
    PC_NUMBER_TOO_LARGE = 7, /* The number has more bits than the caller's maximum allows. */
    PC_BUFFER_TOO_SMALL = 8, /* The result does not fit in the buffer the caller gave. */
    PC_NO_PROOF = 9          /* No method that strict mode allows could decide the number. */
} pc_status;

/*
 * Returns the version of the library that the program is linked with, as text
 * of the form "major.minor.patch". The build system sets it when it builds the
 * library; a library built without that setting returns "unknown". The text is
 * owned by the library and stays valid for the life of the program.
 */
PRIME_CAPACITOR_API const char *pc_version_string(void);

/*
 * Returns a short English sentence that describes a status and says what the
 * caller can do about it. The text is owned by the library and stays valid for
 * the life of the program. An unknown status value gets a generic sentence.
 */
PRIME_CAPACITOR_API const char *pc_status_message(pc_status status);

/*
 * Is prime. Returns true when n is prime. The answer is exact for every n.
 * 0 and 1 are not prime. Inputs below 1,048,590 are looked up in the built-in
 * prime table; larger inputs use the fixed-base test. The call cannot fail,
 * allocates no memory, and is safe to use from several threads at once.
 */
PRIME_CAPACITOR_API bool pc_is_prime_u64(uint64_t n);

/*
 * Next prime. Stores the smallest prime greater than n in *result and returns
 * PC_OK. The search is strict: the next prime after 7 is 11. For n below 2 the
 * result is 2.
 *
 * Returns PC_NO_RESULT when n is PC_LARGEST_PRIME_U64 or more, because the next
 * prime does not fit in 64 bits. Returns PC_INVALID_ARGUMENT when result is
 * null. *result is changed only when the function returns PC_OK.
 */
PRIME_CAPACITOR_API pc_status pc_next_prime_u64(uint64_t n, uint64_t *result);

/*
 * Previous prime. Stores the largest prime less than n in *result and returns
 * PC_OK. The search is strict: the previous prime before 7 is 5.
 *
 * Returns PC_NO_RESULT when n is 2 or less, because no smaller prime exists.
 * Returns PC_INVALID_ARGUMENT when result is null. *result is changed only when
 * the function returns PC_OK.
 */
PRIME_CAPACITOR_API pc_status pc_prev_prime_u64(uint64_t n, uint64_t *result);

/*
 * Strict mode for 64-bit integers. These three functions give the same
 * answers as the functions above, but above the built-in prime table they
 * prove primality with the bounded-base test instead of the fixed-base test. The bounded-base test tries
 * every prime base up to ln(n)^2 (up to 2 * ln(n)^2 below 3,000), which is up
 * to 297 bases for a 64-bit input, so it is much slower for prime inputs.
 * Use strict mode when the answer must not depend on the computed list of
 * pseudoprimes that the fixed-base test relies on.
 */
PRIME_CAPACITOR_API bool pc_is_prime_strict_u64(uint64_t n);
PRIME_CAPACITOR_API pc_status pc_next_prime_strict_u64(uint64_t n, uint64_t *result);
PRIME_CAPACITOR_API pc_status pc_prev_prime_strict_u64(uint64_t n, uint64_t *result);

/*
 * A larger prime table that the caller creates and destroys. The table is
 * read-only after creation, so several threads may use one table at once.
 */
typedef struct pc_table pc_table;

/*
 * Builds a prime table with an entry for every integer below the limit and
 * stores it in *table. The limit is rounded up to a multiple of 30;
 * pc_table_limit reports the value in use. The table uses one byte for every
 * 30 integers: about 33 MB for a limit of 10^9 and 143 MB for 2^32. Building
 * takes time in proportion to the limit.
 *
 * Returns PC_LIMIT_TOO_LARGE when limit is above PC_TABLE_MAX_LIMIT,
 * PC_OUT_OF_MEMORY when the memory cannot be allocated, and
 * PC_INVALID_ARGUMENT when table is null. *table is changed only when the
 * function returns PC_OK. Destroy the table with pc_table_destroy.
 *
 * The limit decides how much memory and time the call uses. Check a limit that
 * comes from an untrusted source before passing it in.
 */
PRIME_CAPACITOR_API pc_status pc_table_create(uint64_t limit, pc_table **table);

/* Frees a table made by pc_table_create. A null pointer is accepted and ignored. */
PRIME_CAPACITOR_API void pc_table_destroy(pc_table *table);

/* Returns the table limit in use: every integer below it has an entry. A null table gives 0. */
PRIME_CAPACITOR_API uint64_t pc_table_limit(const pc_table *table);

/*
 * The three operations with a caller-owned table. Inputs below the table limit
 * are answered from the table, and other inputs are answered as by the
 * functions without a table. The answers are always the same as theirs; only
 * the speed differs. A null table is accepted and means "no larger table".
 */
PRIME_CAPACITOR_API bool pc_table_is_prime_u64(const pc_table *table, uint64_t n);
PRIME_CAPACITOR_API pc_status pc_table_next_prime_u64(const pc_table *table, uint64_t n, uint64_t *result);
PRIME_CAPACITOR_API pc_status pc_table_prev_prime_u64(const pc_table *table, uint64_t n, uint64_t *result);

/*
 * Prime counts. pc_count_primes_u64 stores the number of primes less than or
 * equal to x, for x up to PC_COUNT_MAX_LIMIT. pc_count_primes_between_u64
 * stores the number of primes p with low <= p <= high, for any 64-bit range.
 * pc_nth_prime_u64 stores the n-th prime, counting 2 as the first, for n from
 * 1 to PC_NTH_PRIME_MAX_INDEX.
 *
 * Each returns PC_OK on success; PC_INVALID_ARGUMENT for a null result, a low
 * above high, or an n of 0; PC_NUMBER_TOO_LARGE for an x or n above its
 * maximum; and PC_OUT_OF_MEMORY when memory runs out. *result is changed only
 * on PC_OK. The time grows with the size of the input: counting up to 10^12
 * takes about half a second, and up to 10^14 about 20 seconds.
 */
PRIME_CAPACITOR_API pc_status pc_count_primes_u64(uint64_t x, uint64_t *result);
PRIME_CAPACITOR_API pc_status pc_count_primes_between_u64(uint64_t low, uint64_t high, uint64_t *result);
PRIME_CAPACITOR_API pc_status pc_nth_prime_u64(uint64_t n, uint64_t *result);

/*
 * Large numbers. These functions take and return decimal text, so they work
 * for numbers of any size up to PC_BIG_INTEGER_MAX_BITS bits. They use
 * standard mode. Inputs below 2^64 are answered as by the 64-bit functions.
 * Inputs of 2^64 and above are proven prime with APR-CL from 768 to
 * PC_APR_CL_MAX_BITS bits and with the bounded-base test at every other
 * size. A prime takes much longer than a composite number, and longer for a
 * larger number. On one core of a processor with the AVX-512 IFMA
 * instructions, a 1,024-bit prime takes about 1.3 seconds. Above 4,096 bits a
 * prime takes from many minutes to many hours.
 *
 * pc_is_prime_decimal and pc_is_prime_decimal_threads also have fast exact
 * tests for two special forms, which cost about as much as one base of the
 * bounded-base test: Mersenne numbers 2^p - 1 (the Lucas-Lehmer test) and
 * Proth numbers k * 2^m + 1 with k odd and k < 2^m, which include the Fermat
 * numbers, and numbers of that shape with k up to 2^(2m), which the same
 * power decides with one extra check on k. These are the practical way to prove a prime of more than about
 * 4,096 bits; for example, 2^44497 - 1 takes about 5 seconds and 2^86243 - 1
 * about 35 seconds on one core. The searches use them too, so a search that
 * reaches such a number proves it with the same test. These
 * functions never return PC_NO_PROOF; the strict decimal functions further
 * below can.
 *
 * text and text_length give the digits 0 to 9, with no sign, spaces, or
 * separators, and no closing null character is needed. Leading zeros are
 * allowed. maximum_bits is the largest input size, from 1 to
 * PC_BIG_INTEGER_MAX_BITS, that the caller accepts. A program that reads
 * numbers from untrusted users should keep it as small as its purpose allows.
 *
 * The searches write the result as decimal text with a closing null
 * character into buffer, which holds buffer_size characters. A buffer of
 * PC_DECIMAL_BUFFER_SIZE characters always suffices.
 *
 * Every function returns PC_OK on success; PC_INVALID_ARGUMENT for a null
 * pointer or a maximum_bits outside its range; PC_INVALID_NUMBER when the
 * text is not a decimal integer; PC_NUMBER_TOO_LARGE when the input has more
 * than maximum_bits bits, or the next prime more than PC_BIG_INTEGER_MAX_BITS
 * bits; PC_BUFFER_TOO_SMALL when the result does not fit; and
 * PC_OUT_OF_MEMORY when memory runs out. The output is changed only when the
 * function returns PC_OK.
 */
PRIME_CAPACITOR_API pc_status pc_is_prime_decimal(const char *text, size_t text_length, size_t maximum_bits,
                                                  bool *result);

/* Writes the smallest prime greater than the input. */
PRIME_CAPACITOR_API pc_status pc_next_prime_decimal(const char *text, size_t text_length, size_t maximum_bits,
                                                    char *buffer, size_t buffer_size);

/* Writes the largest prime less than the input. Returns PC_NO_RESULT when the input is 2 or less. */
PRIME_CAPACITOR_API pc_status pc_prev_prime_decimal(const char *text, size_t text_length, size_t maximum_bits,
                                                    char *buffer, size_t buffer_size);

/*
 * Large numbers with a thread count. These three functions give exactly the
 * same answers as the three above, which use one thread. They spread the
 * bounded-base test or APR-CL over thread_count threads, counting the calling
 * thread, so a prime of 2^64 or above is proven sooner on a computer with
 * several processors. Inputs below 2^64 always run on the calling thread.
 *
 * thread_count is from 0 to PC_MAX_THREAD_COUNT. 1 uses only the calling
 * thread, and PC_ALL_PROCESSORS (0) uses one thread for each processor. The
 * extra threads start only after base 2, and in the bounded-base test only
 * after the first group of other bases, pass, so a composite number almost
 * never starts a thread. The threads are
 * joined before the function returns. If the system cannot start a thread,
 * the call uses the threads that did start. A library built without thread
 * support runs every count on the calling thread; see pc_threads_supported.
 *
 * The other parameters and the status values are those of the functions
 * above. A thread_count above PC_MAX_THREAD_COUNT gives PC_INVALID_ARGUMENT.
 */
PRIME_CAPACITOR_API pc_status pc_is_prime_decimal_threads(const char *text, size_t text_length, size_t maximum_bits,
                                                          unsigned thread_count, bool *result);
PRIME_CAPACITOR_API pc_status pc_next_prime_decimal_threads(const char *text, size_t text_length,
                                                            size_t maximum_bits, unsigned thread_count, char *buffer,
                                                            size_t buffer_size);
PRIME_CAPACITOR_API pc_status pc_prev_prime_decimal_threads(const char *text, size_t text_length,
                                                            size_t maximum_bits, unsigned thread_count, char *buffer,
                                                            size_t buffer_size);

/*
 * Returns true when the library was built with thread support, so that a
 * thread count above 1 can use more than the calling thread. Returns false
 * when it was built without it; the functions with a thread count still work
 * then and give the same answers, but run on the calling thread only.
 */
PRIME_CAPACITOR_API bool pc_threads_supported(void);

/* One prime factor and the number of times it divides a number. */
typedef struct pc_prime_factor {
    uint64_t prime;
    uint32_t exponent;
} pc_prime_factor;

/*
 * Factoring. pc_factor_u64 stores the prime factors of n in factors, in
 * ascending order, and their number in *count. For an n of 1 it stores no factors.
 * capacity is the number of entries in factors; PC_MAX_PRIME_FACTORS_U64
 * entries are always enough. Returns PC_OK on success; PC_INVALID_ARGUMENT
 * for an n of 0 or a null count, or a null factors with a capacity above 0;
 * PC_BUFFER_TOO_SMALL, with *count set to the number needed, when capacity is
 * too small; PC_OUT_OF_MEMORY when memory runs out; and PC_INTERNAL_ERROR if
 * the library detects a defect in itself. The answer is exact, and most
 * inputs take a few microseconds.
 *
 * pc_factor_range_u64 calls visit once for each n from first to last, both
 * included, in ascending order, with the factors of n, their number, and
 * user_data. The factors stay valid only during that call. A non-zero return
 * from visit stops the run. Returns PC_OK when every number was visited or
 * visit stopped the run; PC_INVALID_ARGUMENT for a first of 0, a first above
 * last, or a null visit; PC_OUT_OF_MEMORY; and PC_INTERNAL_ERROR. A long
 * range costs much less per number than separate calls to pc_factor_u64.
 *
 * pc_prime_power_u64 stores p and e when n is p^e for a prime p and an e of
 * at least 2, and returns PC_NO_RESULT otherwise, including for 0, 1, and
 * primes. It returns PC_INVALID_ARGUMENT for a null pointer.
 */
PRIME_CAPACITOR_API pc_status pc_factor_u64(uint64_t n, pc_prime_factor *factors, size_t capacity, size_t *count);

typedef int (*pc_factor_visitor)(uint64_t n, const pc_prime_factor *factors, size_t count, void *user_data);
PRIME_CAPACITOR_API pc_status pc_factor_range_u64(uint64_t first, uint64_t last, pc_factor_visitor visit,
                                                  void *user_data);
PRIME_CAPACITOR_API pc_status pc_prime_power_u64(uint64_t n, uint64_t *prime, uint32_t *exponent);

/* What is known about one part of a large factorization. */
typedef enum pc_part_status {
    PC_PART_PRIME = 0,     /* Proven prime. */
    PC_PART_COMPOSITE = 1, /* Proven composite, but no divisor of it was found. */
    /*
     * Not proven either way: too large to test or to prove. A part above the
     * 8,192-bit screening limit that is a Mersenne or Proth number and is
     * within maximum_proof_bits is proven instead, by the exact test for its
     * shape, unless the Proth test finds no usable base, which leaves the part
     * unknown. A certified order can settle a part of any shape that either
     * limit would otherwise leave unknown; see pc_certified_orders.
     */
    PC_PART_UNKNOWN = 2
} pc_part_status;

/* The defaults and limits of pc_factor_options. */
#define PC_DEFAULT_TRIAL_DIVISION_BOUND 1048576u /* 2^20 */
#define PC_MAXIMUM_TRIAL_DIVISION_BOUND 16777216u /* 2^24 */
#define PC_DEFAULT_SEARCH_DIGITS 20u
#define PC_MAXIMUM_SEARCH_DIGITS 65u
#define PC_DEFAULT_MAXIMUM_PROOF_BITS 1024u
/* The bounds of the factor search must be below this value: the square of 1,048,590. */
#define PC_MAXIMUM_SEARCH_BOUND UINT64_C(1099540988100)

/* The largest number of claims that one certified-order list holds: 8. */
#define PC_MAX_CERTIFIED_ORDERS 8u

/*
 * A list of claims about the order of a base at every prime factor of the
 * number you are factoring. You create the list, add claims to it, name it in
 * pc_factor_options, and destroy it after the call returns.
 *
 * One claim is a base b, the order d you claim b has at every prime factor of
 * the number, and the distinct prime divisors of d. A number written as a
 * formula often tells you that order before you know any factor.
 *
 * A claim is a hint, never a fact the answer rests on. pc_factor_decimal
 * proves it again against every part it holds, with arithmetic on that part
 * alone. A claim that is wrong for your number costs a few modular powers and
 * changes no answer. A claim that holds can split a part, and can prove a
 * small enough part prime without a primality test. The C++ type
 * CertifiedOrder in number-theory.hpp and the "Certified orders" section of
 * docs/usage.md say what a claim is worth and where one comes from.
 *
 * A list is read, never written, while pc_factor_decimal runs, so several
 * threads may factor with one list at the same time. Adding a claim while
 * another thread is factoring with the same list is not safe.
 */
typedef struct pc_certified_orders pc_certified_orders;

/*
 * Creates an empty list and stores it in *orders. Returns PC_OK;
 * PC_INVALID_ARGUMENT when orders is null; and PC_OUT_OF_MEMORY. *orders is
 * changed only when the function returns PC_OK. Destroy the list with
 * pc_certified_orders_destroy.
 */
PRIME_CAPACITOR_API pc_status pc_certified_orders_create(pc_certified_orders **orders);

/* Frees a list made by pc_certified_orders_create. A null pointer is accepted and ignored. */
PRIME_CAPACITOR_API void pc_certified_orders_destroy(pc_certified_orders *orders);

/* Returns the number of claims in the list. A null list gives 0. */
PRIME_CAPACITOR_API size_t pc_certified_orders_count(const pc_certified_orders *orders);

/*
 * Adds one claim to the list. base and order are decimal text, as for
 * pc_is_prime_decimal, of up to PC_BIG_INTEGER_MAX_BITS bits each.
 * order_primes holds order_prime_count entries, each the decimal text of one
 * distinct prime divisor of order, smallest first. order_prime_lengths holds
 * their lengths, in the same order; pass null instead when every entry ends
 * with a closing null character.
 *
 * This function only reads the numbers. Whether the claim makes sense is
 * decided by pc_factor_decimal, which reports a claim it refuses as
 * PC_INVALID_ARGUMENT: the base and the order must be at least 2, every
 * listed number must be prime, and the list must name every prime divisor of
 * the order. Checking it there means one check, by the code the C++ interface
 * uses, and it is why a bad claim is reported by the call that factors rather
 * than by this one.
 *
 * Returns PC_OK; PC_INVALID_ARGUMENT for a null pointer, an
 * order_prime_count of 0 or above PC_BIG_INTEGER_MAX_BITS, or a list that
 * already holds PC_MAX_CERTIFIED_ORDERS claims; PC_INVALID_NUMBER when a text
 * is not a decimal integer; PC_NUMBER_TOO_LARGE when a number has more than
 * PC_BIG_INTEGER_MAX_BITS bits; and PC_OUT_OF_MEMORY. The list is left
 * unchanged unless the function returns PC_OK.
 */
PRIME_CAPACITOR_API pc_status pc_certified_orders_add(pc_certified_orders *orders, const char *base,
                                                      size_t base_length, const char *order, size_t order_length,
                                                      const char *const *order_primes,
                                                      const size_t *order_prime_lengths, size_t order_prime_count);

/*
 * How much work pc_factor_decimal does. Fill it with
 * pc_factor_options_default, then change the fields you need.
 *
 * - struct_size: the size of this struct in bytes, which
 *   pc_factor_options_default writes for you. It lets a later version of the
 *   library add a field and still recognize a struct filled in by a program
 *   that was built against an earlier header. A size the library does not
 *   know gives PC_INVALID_ARGUMENT, so an older library refuses a newer
 *   struct instead of reading fields it cannot honor.
 * - trial_division_bound: the primes up to it are found exactly. From 2 to
 *   PC_MAXIMUM_TRIAL_DIVISION_BOUND.
 * - search_digits: the size, in decimal digits, of the factors that the
 *   search is set up to find. 0 turns the search off, so no time is spent
 *   looking for a factor; a part is still split when the test to base 2
 *   exposes a divisor of it as a by-product of work already done. The
 *   divisor itself is nearly free, but the two new parts go through the rest
 *   of the steps, so a part that splits can cost one or two primality proofs
 *   of parts no larger than maximum_proof_bits. Other values up to
 *   PC_MAXIMUM_SEARCH_DIGITS are rounded up to 20, 25, 30, and so on.
 * - maximum_proof_bits: the largest part that is proven prime. It also
 *   decides whether a part above the 8,192-bit screening limit that is a
 *   Mersenne or Proth number is settled by the exact test for its shape.
 *   From 0 to PC_BIG_INTEGER_MAX_BITS.
 * - thread_count: the threads for the proofs, as for
 *   pc_is_prime_decimal_threads.
 * - certified_orders: a list from pc_certified_orders_create, or null for
 *   none, which is the default and costs nothing. The list must stay alive
 *   and unchanged until the call returns.
 */
typedef struct pc_factor_options {
    size_t struct_size;
    uint64_t trial_division_bound;
    uint32_t search_digits;
    uint32_t maximum_proof_bits;
    uint32_t thread_count;
    const pc_certified_orders *certified_orders;
} pc_factor_options;

/*
 * Fills options with the defaults, struct_size among them. Call it before you
 * change any field. Does nothing when options is null.
 */
PRIME_CAPACITOR_API void pc_factor_options_default(pc_factor_options *options);

/*
 * Called by pc_factor_decimal once for each part, in ascending order. digits
 * holds digit_count decimal digits followed by a closing null character, and
 * stays valid only during the call. A non-zero return stops the run.
 */
typedef int (*pc_factor_part_visitor)(const char *digits, size_t digit_count, uint32_t exponent,
                                      pc_part_status status, void *user_data);

/*
 * Factors a large number given as decimal text, as described for the C++
 * function factor(const BigInteger&, const FactorOptions&) in
 * number-theory.hpp. The parts have no common factor with each other, and
 * their product, each raised to its exponent, is the input. An input of 1
 * has no parts.
 *
 * text, text_length, and maximum_bits are as for pc_is_prime_decimal, except
 * that maximum_bits may be up to PC_BIG_INTEGER_CAPACITY_BITS. options may be
 * null for the defaults.
 *
 * Returns PC_OK when every part was visited or visit stopped the run;
 * PC_INVALID_ARGUMENT for a null text or visit, an input of 0, a
 * maximum_bits or an option outside its range, a struct_size the library does
 * not know, or a certified order the library refuses; PC_INVALID_NUMBER;
 * PC_NUMBER_TOO_LARGE; PC_OUT_OF_MEMORY; and PC_INTERNAL_ERROR if the
 * library detects a defect in itself. visit is called only after the whole
 * factorization is done.
 */
PRIME_CAPACITOR_API pc_status pc_factor_decimal(const char *text, size_t text_length, size_t maximum_bits,
                                                const pc_factor_options *options, pc_factor_part_visitor visit,
                                                void *user_data);

/*
 * Helpers modulo a prime p. Each returns PC_OK and stores its answer;
 * PC_NO_RESULT when no answer exists; PC_INVALID_ARGUMENT for a null
 * pointer, a p that is not prime, or another argument outside its range;
 * PC_OUT_OF_MEMORY; and PC_INTERNAL_ERROR if the library detects a defect in
 * itself. The answers are exact.
 *
 * - pc_smallest_nonresidue_u64: the smallest quadratic non-residue modulo an
 *   odd prime p. A p of 2 gives PC_INVALID_ARGUMENT.
 * - pc_sqrt_mod_prime_u64: the smaller square root of a modulo p, which is
 *   a mod 2 when p is 2.
 * - pc_kth_root_mod_prime_u64: a k-th root of a modulo p. A k of 0 gives
 *   PC_INVALID_ARGUMENT.
 * - pc_primitive_root_u64: the smallest primitive root modulo p.
 */
PRIME_CAPACITOR_API pc_status pc_smallest_nonresidue_u64(uint64_t p, uint64_t *result);
PRIME_CAPACITOR_API pc_status pc_sqrt_mod_prime_u64(uint64_t a, uint64_t p, uint64_t *result);
PRIME_CAPACITOR_API pc_status pc_kth_root_mod_prime_u64(uint64_t a, uint64_t k, uint64_t p, uint64_t *result);
PRIME_CAPACITOR_API pc_status pc_primitive_root_u64(uint64_t p, uint64_t *result);

/*
 * Sums of squares. pc_two_squares_u64 stores x and y with x^2 + y^2 = n and
 * x >= y, choosing the largest x, or returns PC_NO_RESULT when n is not a sum
 * of two squares. pc_four_squares_u64 stores four values in descending order
 * whose squares add up to n; every n has them. Both return
 * PC_INVALID_ARGUMENT for a null pointer.
 */
PRIME_CAPACITOR_API pc_status pc_two_squares_u64(uint64_t n, uint64_t *x, uint64_t *y);
PRIME_CAPACITOR_API pc_status pc_four_squares_u64(uint64_t n, uint64_t squares[4]);

/*
 * Primes in a progression. pc_least_prime_in_progression_u64 stores the
 * least prime p with p = a (mod q). pc_next_prime_in_progression_u64 stores
 * the smallest such prime greater than n. Both return PC_NO_RESULT when the
 * prime does not fit in 64 bits, and PC_INVALID_ARGUMENT for a null result, a
 * q of 0, or an a that shares a factor with q.
 */
PRIME_CAPACITOR_API pc_status pc_least_prime_in_progression_u64(uint64_t a, uint64_t q, uint64_t *result);
PRIME_CAPACITOR_API pc_status pc_next_prime_in_progression_u64(uint64_t n, uint64_t a, uint64_t q,
                                                                uint64_t *result);

/*
 * Proven bounds. pc_prime_count_bounds_u64 stores bounds with lower <= pi(x)
 * <= upper for the number of primes up to x. pc_nth_prime_bounds_u64 stores
 * bounds with lower <= p <= upper for the n-th prime p. Both are exact below
 * the built-in table limit and come from Schoenfeld's proven limit above it.
 * They return PC_INVALID_ARGUMENT for a null pointer or an n of 0, and
 * PC_NUMBER_TOO_LARGE for an n above PC_PRIMES_BELOW_2_TO_64.
 */
PRIME_CAPACITOR_API pc_status pc_prime_count_bounds_u64(uint64_t x, uint64_t *lower, uint64_t *upper);
PRIME_CAPACITOR_API pc_status pc_nth_prime_bounds_u64(uint64_t n, uint64_t *lower, uint64_t *upper);

/*
 * Primality proofs for large numbers, and their certificates. See
 * prime-capacitor/primality-proof.hpp for the C++ interface, which these
 * functions call.
 *
 * pc_prove_prime_apr_cl_decimal proves the decimal number in text prime or
 * composite with the APR-CL test, whose answers do not depend on the
 * generalized Riemann hypothesis. maximum_bits is from 1 to
 * PC_APR_CL_MAX_BITS.
 *
 * pc_prove_prime_ecpp_decimal proves the number prime with elliptic curve
 * primality proving. When *result is PC_PROOF_PRIME and write_certificate is
 * not null, it calls write_certificate once, with the whole certificate,
 * before it returns; the text is valid only during that call. maximum_bits
 * is from 1 to PC_CERTIFICATE_MAX_BITS. seed chooses the curve points; the
 * same number, seed and library version give the same certificate.
 *
 * pc_check_certificate checks that the certificate proves the decimal number
 * in text prime. It returns PC_OK whenever the check ran, whatever its
 * verdict, and stores the verdict in *valid, *problem and *line. A
 * certificate larger than PC_CERTIFICATE_MAX_BYTES is a verdict, not a
 * status: *valid is false and *problem is PC_CERTIFICATE_TOO_LARGE.
 * maximum_bits is from 1 to PC_CERTIFICATE_MAX_BITS.
 *
 * Each function returns PC_INVALID_ARGUMENT for a null pointer, a
 * thread_count above PC_MAX_THREAD_COUNT or a maximum_bits outside its range;
 * PC_INVALID_NUMBER when text is not a decimal integer; PC_NUMBER_TOO_LARGE
 * when the number has more than maximum_bits bits; PC_OUT_OF_MEMORY when
 * memory runs out; and PC_INTERNAL_ERROR if the library detects a defect in
 * itself. The outputs are changed only when the function returns PC_OK.
 */
#define PC_APR_CL_MAX_BITS 4096
#define PC_CERTIFICATE_MAX_BITS 16384

/* The smallest size that pc_construct_prime_decimal builds. */
#define PC_CONSTRUCTED_PRIME_MIN_BITS 2
#define PC_CERTIFICATE_MAX_LINE_LENGTH 5000
#define PC_CERTIFICATE_MAX_DIGITS 4933
#define PC_CERTIFICATE_MAX_BYTES 33554432
#define PC_CERTIFICATE_MAX_WORK UINT64_C(268435456)

typedef enum pc_proof_result {
    PC_PROOF_COMPOSITE = 0, /* Proven not prime. */
    PC_PROOF_PRIME = 1,     /* Proven prime. */
    PC_PROOF_UNKNOWN = 2    /* Neither proven within the method's limits. */
} pc_proof_result;

typedef enum pc_certificate_problem {
    PC_CERTIFICATE_VALID = 0,
    PC_CERTIFICATE_TOO_LARGE = 1,
    PC_CERTIFICATE_LINE_TOO_LONG = 2,
    PC_CERTIFICATE_BAD_CHARACTER = 3,
    PC_CERTIFICATE_MISSING_LINE_FEED = 4,
    PC_CERTIFICATE_WRONG_HEADER = 5,
    PC_CERTIFICATE_UNSUPPORTED_VERSION = 6,
    PC_CERTIFICATE_UNEXPECTED_LINE = 7,
    PC_CERTIFICATE_BAD_NUMBER = 8,
    PC_CERTIFICATE_NUMBER_TOO_LARGE = 9,
    PC_CERTIFICATE_MISSING_SMALL_STEP = 10,
    PC_CERTIFICATE_MISSING_END = 11,
    PC_CERTIFICATE_TEXT_AFTER_END = 12,
    PC_CERTIFICATE_TOO_MUCH_WORK = 13,
    PC_CERTIFICATE_WRONG_NUMBER = 14,
    PC_CERTIFICATE_TOO_MANY_STEPS = 15,
    PC_CERTIFICATE_VALUE_OUT_OF_RANGE = 16,
    PC_CERTIFICATE_NOT_COPRIME_TO_6 = 17,
    PC_CERTIFICATE_SINGULAR_CURVE = 18,
    PC_CERTIFICATE_POINT_NOT_ON_CURVE = 19,
    PC_CERTIFICATE_ORDER_OUT_OF_RANGE = 20,
    PC_CERTIFICATE_Q_DOES_NOT_DIVIDE_M = 21,
    PC_CERTIFICATE_Q_TOO_LARGE = 22,
    PC_CERTIFICATE_Q_TOO_SMALL = 23,
    PC_CERTIFICATE_SMALL_STEP_NOT_PRIME = 24,
    PC_CERTIFICATE_POCKLINGTON_FAILED = 25,
    PC_CERTIFICATE_POINT_ARITHMETIC_FAILED = 26,
    PC_CERTIFICATE_POINT_ORDER_WRONG = 27
} pc_certificate_problem;

/* The number of pc_certificate_problem values. */
#define PC_CERTIFICATE_PROBLEM_COUNT 28

/* Receives text that the library owns for the duration of the call. */
typedef void (*pc_text_visitor)(const char *text, size_t text_length, void *user_data);

PRIME_CAPACITOR_API pc_status pc_prove_prime_apr_cl_decimal(const char *text, size_t text_length,
                                                            size_t maximum_bits, unsigned thread_count,
                                                            pc_proof_result *result);
PRIME_CAPACITOR_API pc_status pc_prove_prime_ecpp_decimal(const char *text, size_t text_length, size_t maximum_bits,
                                                          unsigned thread_count, uint64_t seed,
                                                          pc_text_visitor write_certificate, void *user_data,
                                                          pc_proof_result *result);

/*
 * pc_construct_prime_decimal builds a prime of exactly bits bits, from
 * PC_CONSTRUCTED_PRIME_MIN_BITS to PC_CERTIFICATE_MAX_BITS, together with the
 * certificate that proves it, and writes the prime in decimal into buffer.
 *
 * The prime depends only on bits and seed and is the same on every platform,
 * so it is a public value that anyone who knows the seed can rebuild. Never
 * use it as a secret key or as a factor of an RSA modulus.
 *
 * write_certificate receives the certificate text once, before buffer is
 * written, and may be NULL. buffer receives the decimal digits and a closing
 * null character; PC_CERTIFICATE_MAX_DIGITS + 1 characters always suffice.
 * Returns PC_BUFFER_TOO_SMALL without calling write_certificate when the
 * buffer cannot hold the result, and PC_INVALID_ARGUMENT when bits is outside
 * the range or buffer is NULL. Outputs change only when the result is PC_OK.
 */
PRIME_CAPACITOR_API pc_status pc_construct_prime_decimal(size_t bits, uint64_t seed,
                                                         pc_text_visitor write_certificate, void *user_data,
                                                         char *buffer, size_t buffer_size);
PRIME_CAPACITOR_API pc_status pc_check_certificate(const char *certificate, size_t certificate_length,
                                                   const char *text, size_t text_length, size_t maximum_bits,
                                                   bool *valid, pc_certificate_problem *problem, uint64_t *line);

/* The sentence and the name of certificate_problem_message and
   certificate_problem_name in the C++ interface. Never null. */
PRIME_CAPACITOR_API const char *pc_certificate_problem_message(pc_certificate_problem problem);
PRIME_CAPACITOR_API const char *pc_certificate_problem_name(pc_certificate_problem problem);

/*
 * Strict mode for large numbers. These give the answers of
 * pc_is_prime_decimal_threads, pc_next_prime_decimal_threads and
 * pc_prev_prime_decimal_threads with strict mode, as pc_is_prime_strict_u64
 * does for 64-bit numbers. Every answer for 2^64 and above comes from the
 * tests for Mersenne and Proth numbers, the strong test to base 2, APR-CL up
 * to PC_APR_CL_MAX_BITS bits, or ECPP with a checked certificate up to
 * PC_CERTIFICATE_MAX_BITS bits, none of which depends on the generalized
 * Riemann hypothesis. When none of them decides a number, the functions
 * return PC_NO_PROOF and change no output. Up to 4,096 bits APR-CL decides;
 * above that ECPP usually ends without an answer after seconds to a few
 * minutes, and above 16,384 bits no proof is tried; usage.md lists the
 * measured times. A search returns PC_NO_PROOF as soon as one candidate
 * cannot be decided. The other parameters and status values are those of
 * the functions with the same name without _strict.
 */
PRIME_CAPACITOR_API pc_status pc_is_prime_strict_decimal(const char *text, size_t text_length, size_t maximum_bits,
                                                         unsigned thread_count, bool *result);
PRIME_CAPACITOR_API pc_status pc_next_prime_strict_decimal(const char *text, size_t text_length,
                                                           size_t maximum_bits, unsigned thread_count, char *buffer,
                                                           size_t buffer_size);
PRIME_CAPACITOR_API pc_status pc_prev_prime_strict_decimal(const char *text, size_t text_length,
                                                           size_t maximum_bits, unsigned thread_count, char *buffer,
                                                           size_t buffer_size);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* PRIME_CAPACITOR_PRIME_CAPACITOR_H */
