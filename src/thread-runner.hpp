/*
This file is part of Prime Capacitor
thread-runner.hpp
Author(s): Gabriel Mongefranco
Created: 2026-12-28
Last Modified: 2026-12-28
Summary: Runs one body on several threads and joins them whatever happens,
         including when an exception leaves the function that started them.
         The APR-CL test and the factor search both use it.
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

#ifndef PRIME_CAPACITOR_THREAD_RUNNER_HPP
#define PRIME_CAPACITOR_THREAD_RUNNER_HPP

#include <atomic>
#include <exception>
#include <vector>

#if defined(PRIME_CAPACITOR_THREADS)
#  include <system_error>
#  include <thread>
#endif

namespace prime_capacitor::detail {

#if defined(PRIME_CAPACITOR_THREADS)
/// Joins every thread in a list when it goes out of scope, after asking them
/// to stop, so that no thread outlives the values it reads, even when an
/// exception leaves the function that started them.
class ThreadJoiner {
public:
    ThreadJoiner(std::vector<std::thread>& threads, std::atomic<bool>& stop) noexcept
        : threads_(threads), stop_(stop) {}
    ThreadJoiner(const ThreadJoiner&) = delete;
    ThreadJoiner& operator=(const ThreadJoiner&) = delete;
    ~ThreadJoiner() {
        stop_.store(true, std::memory_order_relaxed);
        join_all();
    }

    void join_all() noexcept {
        for (std::thread& thread : threads_) {
            if (thread.joinable()) {
                thread.join();
            }
        }
    }

private:
    std::vector<std::thread>& threads_;
    std::atomic<bool>& stop_;
};
#endif

/// Runs body(worker) once on the calling thread, as worker 0, and once on
/// each of up to thread_count - 1 extra threads, as workers 1 and up. The
/// bodies share their work through counters of their own, so a thread that
/// the system cannot start leaves its work to the others. An exception in
/// any body sets stop and is thrown again here once every thread has been
/// joined.
template <typename Body>
void run_on_threads(unsigned thread_count, std::atomic<bool>& stop, Body&& body) {
#if defined(PRIME_CAPACITOR_THREADS)
    if (thread_count > 1) {
        std::vector<std::exception_ptr> errors(thread_count);
        const auto guarded = [&body, &errors, &stop](unsigned worker) noexcept {
            try {
                body(worker);
            } catch (...) {
                errors[worker] = std::current_exception();
                stop.store(true, std::memory_order_relaxed);
            }
        };
        std::vector<std::thread> threads;
        threads.reserve(thread_count - 1);
        {
            ThreadJoiner joiner(threads, stop);
            for (unsigned worker = 1; worker < thread_count; ++worker) {
                try {
                    threads.emplace_back(guarded, worker);
                } catch (const std::system_error&) {
                    break; // The threads that did start take the remaining work.
                }
            }
            guarded(0);
            joiner.join_all();
        }
        for (const std::exception_ptr& error : errors) {
            if (error) {
                std::rethrow_exception(error);
            }
        }
        return;
    }
#else
    // Without thread support every body runs here, and nothing sets stop.
    static_cast<void>(thread_count);
    static_cast<void>(stop);
#endif
    body(0u);
}

} // namespace prime_capacitor::detail

#endif // PRIME_CAPACITOR_THREAD_RUNNER_HPP
