#pragma once

#include "fake_window.hpp"

#include <rpc_addons/timer.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <string>
#include <thread>

namespace Nui::Tests
{
    class TestTimer : public ::testing::Test
    {
      protected:
        TestTimer()
        {
            registerTimer(hub_);
        }

        static std::string callName(int id)
        {
            return "Nui::timerCall_" + std::to_string(id);
        }

        FakeWindow window_{};
        RpcHub hub_{window_.window()};
    };

    TEST_F(TestTimer, TimeoutFiresOnceAfterItsPeriod)
    {
        const auto start = std::chrono::steady_clock::now();
        const auto id = window_.request("Nui::setTimeout", {30}).get<int>();
        ASSERT_TRUE(window_.waitForCalls(callName(id), 1));
        EXPECT_GE(window_.callsOf(callName(id)).front().time - start, std::chrono::milliseconds{29});

        std::this_thread::sleep_for(std::chrono::milliseconds{100});
        EXPECT_EQ(window_.callsOf(callName(id)).size(), 1u);
    }

    TEST_F(TestTimer, IntervalKeepsFiringUntilItIsRemoved)
    {
        const auto id = window_.request("Nui::setInterval", {10}).get<int>();
        ASSERT_TRUE(window_.waitForCalls(callName(id), 3));

        window_.callBackend("Nui::removeTimer", {id});
        // one call may be on its way already
        std::this_thread::sleep_for(std::chrono::milliseconds{50});
        const auto count = window_.callsOf(callName(id)).size();
        std::this_thread::sleep_for(std::chrono::milliseconds{100});
        EXPECT_EQ(window_.callsOf(callName(id)).size(), count);
    }

    TEST_F(TestTimer, TimeoutRemovedBeforeItsPeriodDoesNotFire)
    {
        const auto id = window_.request("Nui::setTimeout", {80}).get<int>();
        window_.callBackend("Nui::removeTimer", {id});
        std::this_thread::sleep_for(std::chrono::milliseconds{160});
        EXPECT_TRUE(window_.callsOf(callName(id)).empty());
    }

    TEST_F(TestTimer, TimersRunIndependently)
    {
        const auto slow = window_.request("Nui::setTimeout", {120}).get<int>();
        const auto fast = window_.request("Nui::setTimeout", {20}).get<int>();
        EXPECT_NE(slow, fast);
        ASSERT_TRUE(window_.waitForCalls(callName(slow), 1));
        ASSERT_EQ(window_.callsOf(callName(fast)).size(), 1u);
        EXPECT_LT(window_.callsOf(callName(fast)).front().time, window_.callsOf(callName(slow)).front().time);
        // The timer may still be cleaning up, and uses the hub for it.
        std::this_thread::sleep_for(std::chrono::milliseconds{50});
    }

    TEST_F(TestTimer, RemovingATimerThatFiredLeavesTheOthersRunning)
    {
        const auto fired = window_.request("Nui::setTimeout", {5}).get<int>();
        const auto other = window_.request("Nui::setInterval", {20}).get<int>();
        ASSERT_TRUE(window_.waitForCalls(callName(fired), 1));
        std::this_thread::sleep_for(std::chrono::milliseconds{20});

        window_.callBackend("Nui::removeTimer", {fired});
        const auto count = window_.callsOf(callName(other)).size();
        EXPECT_TRUE(window_.waitForCalls(callName(other), count + 2));
    }
}
