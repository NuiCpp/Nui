#pragma once

#include <CoreFoundation/CoreFoundation.h>

#include <deque>
#include <functional>
#include <mutex>
#include <utility>

namespace Nui::MacOs
{
    /**
     * @brief Runs the function on the main thread, in the order of the calls.
     *
     * Does not use the main dispatch queue: it starts nothing else while one of its functions is active, and destroying
     * a window waits for that queue. A function that destroys a window would never return.
     */
    inline void runOnMainThread(std::function<void()> func)
    {
        struct Queue
        {
            std::mutex guard{};
            std::deque<std::function<void()>> functions{};
        };
        // Never destroyed, other threads may still use it while the process exits.
        static auto* const queue = new Queue{};
        {
            std::scoped_lock lock{queue->guard};
            queue->functions.push_back(std::move(func));
        }
        // Takes the oldest function, not its own, which keeps the order when a function runs the loop itself.
        CFRunLoopPerformBlock(CFRunLoopGetMain(), kCFRunLoopCommonModes, ^{
            []() noexcept {
                std::function<void()> next;
                {
                    std::scoped_lock lock{queue->guard};
                    next = std::move(queue->functions.front());
                    queue->functions.pop_front();
                }
                next();
            }();
        });
        CFRunLoopWakeUp(CFRunLoopGetMain());
    }
}
