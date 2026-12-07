/*
This file is part of Prime Capacitor
key-audit.hpp
Author(s): Gabriel Mongefranco
Created: 2026-11-30
Last Modified: 2026-12-07
Summary: C++17 interface of the public key audit: reading public moduli from
         text, batch greatest common divisors, the ROCA fingerprint, the
         search for primes that are too close together, and an audit that
         runs every check on a list of moduli.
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

#ifndef PRIME_CAPACITOR_KEY_AUDIT_HPP
#define PRIME_CAPACITOR_KEY_AUDIT_HPP

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "big-integer.hpp"
#include "number-theory.hpp"
#include "prime-capacitor.h"

namespace prime_capacitor {

// ### Public Key Audit ###
//
// These functions look for known weaknesses in public moduli: moduli
// that repeat, small factors, moduli that are not composite, primes shared
// between moduli, primes that are too close together, primes p for which
// p - 1, p + 1, or an elliptic curve group has an order made of small primes,
// and the fingerprint of the ROCA weakness. A finding is a weakness that the
// library proved or recognized. Finding nothing does not prove that a key is
// safe, because only the weaknesses listed here are checked.
//
// Give these functions public values only. None of them runs in constant
// time, and the time they take depends on the values, so a private key, a
// prime factor of a modulus in use, or any other secret value given to them
// could be learned by someone who measures that time.
//
// Every function here is safe to call from several threads at once. The ROCA
// tables are built once, at the first call that needs them, and never change.
//
// The times below were measured on 2026-11-30 on one core of a 2026 Intel
// Xeon processor with the AVX-512 IFMA instructions, in a Release build with
// GCC 13.3. The checks of single moduli were timed on products of two random
// 1,024-bit primes, and batch_gcd on random odd numbers of 2,048 bits, whose
// arithmetic costs the same. With the default options, audit_moduli takes
// about 0.03 seconds for each 2,048-bit modulus, plus the batch greatest
// common divisors over the whole list, which take about 1 second for 1,000
// such moduli and 37 seconds for 10,000.

// ### Limits ###

/// The largest modulus the audit accepts: 16,384 bits.
inline constexpr std::size_t maximum_audit_modulus_bits = 16384;

/// The most moduli in one input text or in one call: 1,048,576 (2^20).
inline constexpr std::size_t maximum_audit_modulus_count = 1048576;

/// The largest sum of the bit lengths of the moduli in one call of batch_gcd
/// or audit_moduli: 2^28 bits, for example 131,072 moduli of 2,048 bits.
/// Each level of the product tree holds about this many bits, 32 MiB.
///
/// The time of batch_gcd grows a little faster than the total size to the
/// power 1.6, because the arithmetic uses the Karatsuba method. Measured as
/// described above, on moduli of 2,048 bits: 1,000 moduli (about 2^21 bits) took
/// 0.96 seconds, 10,000 moduli took 37 seconds and a peak of 89 MiB of
/// memory for the whole program, 32,768 moduli (2^26 bits) took 237 seconds
/// and 317 MiB, and 131,072 moduli (2^28 bits, this limit) took 2,147
/// seconds (36 minutes) and 1,336 MiB. The limit keeps one call of
/// batch_gcd under about an hour and 2 GB on such a computer.
///
/// The limit does not bound the checks of single moduli in audit_moduli,
/// whose time grows faster than the size of each modulus. With the default
/// options, one modulus took about 0.03 seconds at 2,048 bits and 0.07
/// seconds at 4,096 bits, for products of two primes. Random odd numbers
/// with no prime factor up to 65,536, which took 15 to 20 percent less at
/// those sizes, took 0.3 seconds at 8,192 bits and 1.2 to 1.3 seconds at
/// 16,384 bits. Most of the time for large moduli goes to the exponent
/// window. So at this limit, with the default options, the checks of single
/// moduli add about 1 hour for 131,072 moduli of 2,048 bits, about 3 hours
/// for 32,768 moduli of 8,192 bits, and about 6 hours for 16,384 moduli of
/// 16,384 bits. Options that turn on longer searches add their own time for
/// each modulus, as KeyAuditOptions lists. When many moduli share primes
/// with each other, as in a chain, step 4 of audit_moduli can also take
/// several times the time of batch_gcd, as audit_moduli describes.
inline constexpr std::uint64_t maximum_audit_total_bits = std::uint64_t{1} << 28;

/// The most positions that one finding of audit_moduli lists in
/// related_moduli: 10. A modulus repeated k times, or shared primes among k
/// moduli, would otherwise give each of the k moduli a list of about k
/// positions, so memory and output would grow with k squared. With this
/// limit they grow in proportion to the number of moduli.
inline constexpr std::size_t maximum_audit_related_moduli = 10;

/// The longest input line that read_moduli and parse_modulus accept: 8,192
/// bytes, not counting the line ending, before spaces are trimmed.
inline constexpr std::size_t maximum_audit_line_length = 8192;

/// The most error messages that read_moduli keeps: 100. It counts the rest.
inline constexpr std::size_t maximum_audit_stored_errors = 100;

/// audit_moduli looks for the ROCA fingerprint only in moduli of at least
/// 512 bits, the smallest key size that the ROCA paper describes for the
/// affected library.
inline constexpr std::size_t roca_minimum_modulus_bits = 512;

// ### Reading Moduli ###

/// One modulus read from text, with the number of the line it came from,
/// counting from 1.
struct ModulusLine {
    std::size_t line_number = 0;
    BigInteger modulus;
};

/// One line that could not be read. message starts with "line N: ", where N
/// is line_number. It never holds the bytes of the line themselves, but it
/// may give the position and the hexadecimal value of one byte that is not
/// allowed.
struct ModulusInputError {
    std::size_t line_number = 0;
    std::string message;
};

/// The result of read_moduli: the moduli in the order of their lines, the
/// first maximum_audit_stored_errors errors, and the count of all errors.
struct ModulusList {
    std::vector<ModulusLine> moduli;
    std::vector<ModulusInputError> errors;
    std::size_t error_count = 0;
};

/// Reads one modulus from the text of one line, without its line ending.
///
/// Spaces and tabs at both ends are removed. What is left must be either one
/// or more decimal digits 0 to 9, or "0x" or "0X" followed by one or more
/// hexadecimal digits 0 to 9, a to f, and A to F. Leading zeros are allowed.
/// Nothing else is accepted: no sign, no spaces or separators inside the
/// number, no "Modulus=" prefix, and no exponent. The value must be at least
/// 3 and have at most maximum_audit_modulus_bits bits.
///
/// Throws InvalidNumberError for text that is empty, has a byte that is not
/// allowed, is "0x" with no digits, or has a value below 3. For a byte that
/// is not allowed, the message gives its position in the line, counting from
/// 1, and its value as two hexadecimal digits, never the byte itself. Throws
/// std::length_error for text longer than maximum_audit_line_length bytes,
/// which is checked first, or a value of more than
/// maximum_audit_modulus_bits bits, which is checked from the number of
/// digits before the value is built. No message holds any part of the text.
/// Throws std::bad_alloc when memory runs out. Safe to use from several
/// threads at once. It does not run in constant time, so give it only public
/// values.
PRIME_CAPACITOR_API BigInteger parse_modulus(std::string_view text);

/// Reads moduli from text, one per line.
///
/// The text is split into lines at each line feed (\n), and one carriage
/// return (\r) at the end of a line is removed, so files with Windows line
/// endings work. Lines are numbered from 1, and a last line without a line
/// feed still counts. A line that is empty after removing spaces and tabs,
/// or whose first other byte is #, is skipped. Skipped lines may hold any
/// bytes, such as text in any language, and are never shown, but they must
/// still fit in maximum_audit_line_length bytes. Every other line goes to
/// parse_modulus. A line that fails adds an error "line N: <reason>" and
/// reading goes on, so one pass reaches every bad line. The answer keeps the
/// first maximum_audit_stored_errors messages and error_count counts every
/// bad line, so a text with more bad lines than that reports how many were
/// left without a message.
///
/// After maximum_audit_modulus_count moduli, the next line that is not
/// skipped adds the error "line N: the input has more than 1,048,576 moduli;
/// split it into smaller files" and reading stops.
///
/// Measured as described above, on a 128 MiB text of 2,048-bit moduli,
/// read_moduli read about 330 MB per second in decimal and about 1,080 MB
/// per second in hexadecimal.
///
/// Throws only std::bad_alloc, when memory runs out. Safe to use from several
/// threads at once. It does not run in constant time, so give it only public
/// values.
PRIME_CAPACITOR_API ModulusList read_moduli(std::string_view text);

// ### Single Checks ###

/// For each numbers[i], the greatest common divisor of numbers[i] and the
/// product of all the other numbers, found for all of them at once with a
/// product tree and a remainder tree (Heninger, Durumeric, Wustrow, and
/// Halderman, "Mining Your Ps and Qs: Detection of Widespread Weak Keys in
/// Network Devices", USENIX Security 2012, section 3.3, Algorithm 1).
///
/// An answer above 1 means that the number shares a prime with another
/// number in the list. For public moduli, an answer strictly between 1 and the
/// modulus is a prime factor of it. An answer equal to the modulus means that
/// each of its primes is shared with some other modulus; the paper reports
/// this case and finds those factors with pairwise greatest common divisors,
/// as audit_moduli does. Equal numbers give each other themselves. One number
/// gives {1}, and an empty list gives an empty list.
///
/// Every number must be at least 1, the list may hold at most
/// maximum_audit_modulus_count numbers, each of at most
/// maximum_audit_modulus_bits bits, and the bit lengths may add up to at
/// most maximum_audit_total_bits. Throws std::invalid_argument for a 0,
/// std::length_error when a limit is exceeded (checked before any
/// arithmetic), std::bad_alloc when memory runs out, and InternalError only
/// if the library detects a defect in itself; each answer is checked to
/// divide its number. Safe to use from several threads at once. It does not
/// run in constant time, so give it only public values.
///
/// The time grows a little faster than the total size to the power 1.6: for
/// moduli of 2,048 bits, about 1 second for 1,000 moduli, 37 seconds for
/// 10,000, and 237 seconds for 32,768, on the processor described above.
/// maximum_audit_total_bits gives the time and memory at the limit.
PRIME_CAPACITOR_API std::vector<BigInteger> batch_gcd(const std::vector<BigInteger>& numbers);

/// True when the modulus has the fingerprint of the ROCA weakness (CVE-2017-15361).
///
/// Nemec, Sys, Svenda, Klinec, and Matyas, "The Return of Coppersmith's
/// Attack: Practical Factorization of Widely Used RSA Moduli", ACM CCS 2017,
/// found that a widely used public-key library made every prime as
/// p = k * M + (65537^a mod M), where M is the product of the primes up to
/// some bound (section 2.1, equation (1)). Every such M is a multiple of
/// M = 2 * 3 * 5 * ... * 167, so the modulus of such a key is a power of 65537
/// modulo that M (equation (3)). The fingerprint is that this power exists,
/// that is, that the modulus modulo M lies in the group generated by 65537
/// (section 2.2), with the M above for every key size (section 3.1).
///
/// The test is exact. For each of the 39 primes p from 2 to 167, it finds the
/// exponent t_p with 65537^t_p = modulus (mod p), in a table built at the
/// first call, and the order o_p of 65537 modulo p. A modulus divisible by p,
/// or with no such exponent, has no fingerprint. One exponent that works for
/// every p at once exists exactly when t_p = t_q modulo gcd(o_p, o_q) for
/// every pair p, q, which is the usual condition for a set of congruences
/// whose moduli need not be coprime. This gives the same answer as the
/// discrete logarithm by the Pohlig-Hellman method that the paper and its
/// detection tool use. The first call also checks that the order of 65537
/// modulo M, the least common multiple of the o_p, is
/// 2^4 * 3^4 * 5^2 * 7 * 11 * 13 * 17 * 23 * 29 * 37 * 41 * 53 * 83 =
/// 2,454,106,387,091,158,800 (section 2.2.1), and throws InternalError if not.
///
/// The paper estimates the chance that a random 512-bit modulus has the
/// fingerprint at 2^-154 (section 2.2.2), and found none among a million keys
/// made by OpenSSL (section 3.1). A modulus without the fingerprint can still
/// be weak in other ways.
///
/// 1 and 2 give false, as in the detection tool of the paper's authors,
/// because a modulus of 2 or less is not a public modulus (and 1 = 65537^0).
/// Throws std::invalid_argument for 0, and InternalError only if the library
/// detects a defect in itself. Safe to use from several threads at once. It
/// does not run in constant time, so give it only public values.
///
/// It takes about 4 microseconds for a 2,048-bit modulus, on the processor
/// described above.
PRIME_CAPACITOR_API bool has_roca_fingerprint(const BigInteger& modulus);

/// The largest number of Fermat steps that find_close_prime_factor accepts:
/// 2^32.
inline constexpr std::uint64_t maximum_fermat_steps = std::uint64_t{1} << 32;

/// The largest exponent window that find_close_prime_factor accepts: 40
/// bits, which takes 16 MiB of memory.
inline constexpr unsigned maximum_exponent_window_bits = 40;

/// Looks for a factor d of n with 1 < d <= sqrt(n) when the two largest
/// factors of n are close together. Returns no value when it finds none,
/// which proves nothing about n.
///
/// When either method below is on, the function first checks whether n is a
/// perfect square, and returns its square root if so.
///
/// Fermat's method tries a = isqrt(n) + 1, isqrt(n) + 2, and so on, for
/// fermat_steps values, until a^2 - n is a square b^2, and returns a - b.
/// Each step costs a few operations on small numbers: a^2 - n is followed
/// modulo 64, 63, 65, and 11, and the exact square root is taken only when
/// all four say that a square is possible. It finds n = p * q when
/// (q - p)^2 / (8 sqrt(n)) is below about fermat_steps, that is when
/// |q - p| < sqrt(8 * fermat_steps) * n^(1/4).
///
/// The exponent window uses 2^(n + 1) = 2^(p + q) (mod n), which holds for
/// n = p * q because (p - 1)(q - 1) = n + 1 - (p + q). With W =
/// exponent_window_bits and m = 2^ceil(W / 2), it looks for s = p + q from
/// isqrt(4n) up to isqrt(4n) + m^2 by baby steps and giant steps: m powers of
/// 2 are stored, then m giant steps each multiply by 2^-m. Each match gives
/// a candidate s, which counts only when s^2 - 4n is a square r^2 and
/// (s - r) / 2 divides n. It finds p and q when |q - p| < 2^(W / 2 + 1) *
/// n^(1/4). It takes 16 bytes of memory for each stored power: 16 MiB at
/// W = 40. When 2^j = 1 (mod n) for some j below m, the order of 2 is too
/// small for the window to tell p + q apart from other values: each giant
/// step would match about m / j stored powers. This method then stops at
/// once and leaves the search to Fermat's method. That happens, for
/// example, for n = 2^61 - 1 or for a product of factors of 2^k - 1 with a
/// small k. Otherwise the stored powers all differ, so each giant step
/// equals at most one of them. The powers are looked up by a 64-bit
/// fingerprint of all their words, and a power whose fingerprint matches is
/// rebuilt and compared in full before its candidate is checked. The search
/// therefore checks at most m candidates, also for n near a power of 2, such
/// as 2^4097 - 1, where most powers of 2 share their low 64 bits.
///
/// Fermat's method found public keys with close primes in the devices that
/// Böck describes in "Fermat Factorization in the Wild", Cryptology ePrint
/// Archive, report 2023/026 (CVE-2022-26320).
///
/// n must be odd, at least 3, and of at most maximum_audit_modulus_bits
/// bits; fermat_steps must be at most maximum_fermat_steps and
/// exponent_window_bits at most maximum_exponent_window_bits. 0 turns either
/// method off. Throws std::invalid_argument when an argument breaks these
/// rules, std::length_error when n is too large, std::bad_alloc when memory
/// runs out, and InternalError only if the library detects a defect in
/// itself; a factor is checked to divide n before it is returned. Safe to
/// use from several threads at once. It does not run in constant time, so
/// give it only public values.
///
/// For a 2,048-bit n, on the processor described above, 2^20 Fermat steps
/// (the default of audit_moduli) took about 0.021 seconds, and the exponent
/// window took about 0.006 seconds at 24 bits, 0.07 seconds at 32 bits, and
/// 1.6 seconds at 40 bits. 2^32 Fermat steps take about 90 seconds.
PRIME_CAPACITOR_API std::optional<BigInteger> find_close_prime_factor(const BigInteger& n, std::uint64_t fermat_steps,
                                                                      unsigned exponent_window_bits);

// ### Whole Audit ###

/// The checks of audit_moduli, in the order in which findings are listed.
enum class KeyCheck {
    /// The same modulus appears more than once in the list.
    duplicate_modulus,
    /// The modulus has a small prime factor, or is below 2^64 and composite.
    small_factor,
    /// The library could not show that the modulus is composite: it is prime,
    /// or it passed the strong probable-prime test to base 2. Almost every
    /// product of two primes fails that test, but a few pass it, so this
    /// finding can also mark a valid public modulus. One example is
    /// 769,602,407,941 * 1,539,204,815,881 = 1,184,575,732,616,401,157,311,021.
    not_proven_composite,
    /// The modulus shares a prime with another modulus in the list.
    shared_prime,
    /// The two largest factors of the modulus are close together.
    close_primes,
    /// Pollard's p - 1 method found a factor.
    p_minus_1,
    /// Williams' p + 1 method found a factor.
    p_plus_1,
    /// The elliptic curve method found a factor.
    ecm,
    /// The modulus has the fingerprint of the ROCA weakness.
    roca_fingerprint
};

/// The name of a check as written in its enum value, such as
/// "shared_prime", or "unknown" for a value outside the enum. The
/// command-line tool prints these names.
PRIME_CAPACITOR_API const char* key_check_name(KeyCheck check) noexcept;

/// One weakness found in one modulus.
struct KeyFinding {
    KeyCheck check = KeyCheck::small_factor;
    /// A divisor d of the modulus with 1 < d < modulus, when the check found
    /// one. The library checks that it divides the modulus before storing
    /// it. A factor of a public modulus reveals the private key, so treat
    /// it as a secret.
    std::optional<BigInteger> factor;
    /// The positions of other moduli in the list, in ascending order: the
    /// other copies for duplicate_modulus, and the moduli that share a prime
    /// with this one for shared_prime. Empty for the other checks. It holds
    /// at most maximum_audit_related_moduli positions. For duplicate_modulus
    /// they are the first other copies in the list; for shared_prime, which
    /// related moduli are listed is not specified, but it is the same on
    /// every run.
    std::vector<std::size_t> related_moduli;
    /// True when more moduli are related than related_moduli lists.
    bool more_related_moduli = false;
};

/// The findings for one modulus, in the order of KeyCheck. index is the
/// position of the modulus in the list given to audit_moduli.
struct ModulusAudit {
    std::size_t index = 0;
    std::vector<KeyFinding> findings;
};

/// A function that audit_moduli calls to report progress: check is the
/// step that is running, done the number of moduli it has finished, and
/// total the number it will look at.
using KeyAuditProgress = std::function<void(KeyCheck check, std::size_t done, std::size_t total)>;

/// The settings of audit_moduli. The defaults run every check except the
/// p - 1, p + 1, and elliptic curve searches, which are off until given
/// bounds.
///
/// For one 2,048-bit modulus, on the processor described above: trial
/// division up to 65,536 with the base-2 test of the cofactor, about 0.002
/// seconds (the test alone takes 0.0015 seconds and is not repeated by the
/// composite check); the ROCA fingerprint, 4 microseconds; 2^20 Fermat steps,
/// 0.021 seconds; the exponent window, 0.006 seconds at 24 bits and 0.07
/// seconds at 32 bits. When turned on, the p - 1 method with B1 = 100,000 and
/// B2 = 10,000,000 took 0.63 seconds, the p + 1 method with the same bounds
/// and 3 starting values 2.1 seconds, and one elliptic curve with
/// B1 = 11,000 took 0.14 seconds without a second stage and 0.25 seconds with
/// B2 = 1,900,000.
struct KeyAuditOptions {
    /// Trial division of each modulus by the primes up to this bound. 0
    /// turns the check off; otherwise it must be from 2 to
    /// maximum_factor_bound.
    std::uint64_t small_factor_bound = 65536;
    /// The test that shows a modulus is composite.
    bool primality_check = true;
    /// Batch greatest common divisors across the list.
    bool shared_prime_check = true;
    /// The ROCA fingerprint, for moduli of at least roca_minimum_modulus_bits bits.
    bool roca_check = true;
    /// Steps of Fermat's method, from 0 (off) to maximum_fermat_steps.
    std::uint64_t fermat_steps = std::uint64_t{1} << 20;
    /// The exponent window in bits, from 0 (off) to
    /// maximum_exponent_window_bits.
    unsigned exponent_window_bits = 24;
    /// The bounds of Pollard's p - 1 method. A b1 of 0 turns the method off
    /// and b2 is then not used. Otherwise b1 must be at least 2, and b1 and
    /// b2 below maximum_search_bound; the second stage runs when b2 > b1.
    std::uint64_t p_minus_1_b1 = 0;
    std::uint64_t p_minus_1_b2 = 0;
    /// The bounds of Williams' p + 1 method, with the same rules, and the
    /// number of starting values, from 1 to 10 when the method is on.
    std::uint64_t p_plus_1_b1 = 0;
    std::uint64_t p_plus_1_b2 = 0;
    unsigned p_plus_1_seeds = 3;
    /// The bounds of the elliptic curve method, with the same rules, the
    /// number of curves, at least 1 when the method is on, and the first
    /// curve parameter, at least 6 and with ecm_first_sigma + ecm_curves
    /// below 2^63.
    std::uint64_t ecm_b1 = 0;
    std::uint64_t ecm_b2 = 0;
    unsigned ecm_curves = 0;
    std::uint64_t ecm_first_sigma = 6;
    /// Called to report progress when not empty. An exception it throws
    /// stops the audit and reaches the caller of audit_moduli.
    KeyAuditProgress progress;
};

/// Runs the checks of KeyCheck on a list of public moduli and returns one
/// entry for each modulus, in the order of the list, with the findings for
/// it. A modulus with no finding has an empty list of findings, which does
/// not prove that it is safe.
///
/// The steps run in this order, each on the whole list:
///
/// 1. duplicate_modulus: equal moduli are found by sorting. Each copy gets a
///    finding that lists the other copies, up to
///    maximum_audit_related_moduli of them. The later steps run once, on the
///    first copy, and every copy gets the same findings.
/// 2. small_factor, when small_factor_bound is not 0: factor_with_bound. The
///    finding's factor is the smallest prime found below the modulus. A
///    modulus below 2^64 is factored completely whatever the bound, so every
///    composite modulus below 2^64 gets this finding, and a prime one gets
///    none, since its only prime is the modulus itself.
/// 3. not_proven_composite, when primality_check is on: a modulus below 2^64
///    that is prime, by the exact test, or an odd modulus from 2^64 to
///    maximum_tested_cofactor_bits bits that passes the strong probable-prime
///    test to base 2 (the answer of step 2 is reused when it has one). An
///    even modulus of 4 or more is composite and a modulus with a small
///    factor too, so neither gets this finding. Larger moduli are not tested.
/// 4. shared_prime, when shared_prime_check is on and the list holds at
///    least two different moduli: batch_gcd over the different moduli. The
///    finding lists moduli that share a prime with this one, up to
///    maximum_audit_related_moduli of them, and its factor is the batch
///    answer when that is below the modulus. Two moduli share a prime
///    exactly when their batch answers share one, so partners are looked
///    for only among the moduli with an answer above 1, grouped by equal
///    answers. When batch_gcd over the different answers shows that some of
///    them share a prime, as in a chain of moduli p1 * p2, p2 * p3, p3 * p4,
///    and so on, those answers are split into a coprime base: numbers above
///    1 that share no prime with each other, such that each answer is a
///    product of powers of them. The base is built by halving the list of
///    answers, building the base of each half, and merging the two bases.
///    A merge finds the pairs of parts that share a prime with batches over
///    halves of the two bases, so its work grows with the number of such
///    pairs, which is at most the number of primes, and never with the
///    square of the number of answers. Two answers share a prime exactly
///    when they have a common part. When each prime of the modulus is
///    shared, its factor is its smallest part, when that is below the
///    modulus; a modulus whose answer is one part and not a power of a
///    smaller one gets no factor, since no greatest common divisor with the
///    other moduli splits it.
/// 5. roca_fingerprint, when roca_check is on and the modulus has at least
///    roca_minimum_modulus_bits bits: has_roca_fingerprint.
/// 6. close_primes, when fermat_steps or exponent_window_bits is not 0 and
///    the modulus is odd: find_close_prime_factor.
/// 7. p_minus_1, p_plus_1, and ecm, each when its b1 is not 0, on odd moduli
///    that no earlier step found a factor of: find_factor_p_minus_1,
///    find_factor_p_plus_1, and find_factor_ecm with the bounds of options.
///
/// When options.progress is not empty, it is called after each modulus of
/// each step, and once after the duplicate check and once after batch_gcd.
///
/// The options are checked before any work. The settings of a search are
/// checked only when that search is on, that is when its b1 is not 0. With
/// p_plus_1_b1 at 0, for example, a p_plus_1_seeds of 0 is accepted and the
/// method does not run. Throws std::invalid_argument
/// for an option outside its range (the message names it) or a modulus
/// below 3, std::length_error when the list breaks a limit of batch_gcd,
/// std::bad_alloc when memory runs out, whatever the progress function
/// throws, and InternalError only if the library detects a defect in
/// itself; every factor is checked to divide its modulus. Safe to use from
/// several threads at once. It does not run in constant time, so give it
/// only public values.
///
/// With the default options, a 2,048-bit modulus takes about 0.03 seconds,
/// plus its share of batch_gcd; KeyAuditOptions lists the cost of each
/// check. The checks of single moduli take longer for larger moduli, and
/// maximum_audit_total_bits gives the time for a list at that limit.
///
/// Step 4 takes longest when every batch answer shares a prime with another
/// answer, as in a chain p1 * p2, p2 * p3, and so on, where every modulus
/// but the two ends shares both of its primes. Because of the coprime base,
/// the command-line tool running only this check then took about 6 to 7.5
/// times as long as for the same number of moduli that share nothing, on
/// the processor described above: a chain of 10,000 moduli of 122 bits took
/// 3.3 seconds, against 0.44 seconds for moduli that share nothing; 80,000
/// such moduli took 73 seconds, against 11 seconds; and a chain of 3,000
/// moduli of 1,024 bits took 10.8 seconds, against 1.8 seconds. Memory
/// stays in proportion to the size of the list.
PRIME_CAPACITOR_API std::vector<ModulusAudit> audit_moduli(const std::vector<BigInteger>& moduli,
                                                           const KeyAuditOptions& options);

/// audit_moduli with the default options.
PRIME_CAPACITOR_API std::vector<ModulusAudit> audit_moduli(const std::vector<BigInteger>& moduli);

} // namespace prime_capacitor

#endif // PRIME_CAPACITOR_KEY_AUDIT_HPP
