#pragma once

#include "fake_window.hpp"

#include <rpc_addons/throttle.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <string>
#include <thread>

namespace Nui::Tests
{
    class TestThrottle : public ::testing::Test
    {
      protected:
        TestThrottle()
        {
            registerThrottle(hub_);
        }

        int makeThrottle(int period, bool callWhenReady)
        {
            return window_.request("Nui::throttle", {period, callWhenReady}).get<int>();
        }

        bool mayCall(int id)
        {
            return window_.request("Nui::mayCallThrottled", {id}).get<bool>();
        }

        static std::string readyName(int id)
        {
            return "Nui::throttledCallWhenReady_" + std::to_string(id);
        }

        FakeWindow window_{};
        RpcHub hub_{window_.window()};
    };

    TEST_F(TestThrottle, OnlyOneCallIsAllowedPerPeriod)
    {
        const auto id = makeThrottle(200, false);
        EXPECT_TRUE(mayCall(id));
        EXPECT_FALSE(mayCall(id));
        std::this_thread::sleep_for(std::chrono::milliseconds{250});
        EXPECT_TRUE(mayCall(id));
    }

    TEST_F(TestThrottle, RefusedCallsAreNotMadeUpForByDefault)
    {
        const auto id = makeThrottle(30, false);
        EXPECT_TRUE(mayCall(id));
        EXPECT_FALSE(mayCall(id));
        std::this_thread::sleep_for(std::chrono::milliseconds{100});
        EXPECT_TRUE(window_.callsOf(readyName(id)).empty());
    }

    TEST_F(TestThrottle, RefusedCallsAreMadeUpForOnceWhenReady)
    {
        const auto id = makeThrottle(60, true);
        EXPECT_TRUE(mayCall(id));
        EXPECT_FALSE(mayCall(id));
        EXPECT_FALSE(mayCall(id));
        ASSERT_TRUE(window_.waitForCalls(readyName(id), 1));
        std::this_thread::sleep_for(std::chrono::milliseconds{150});
        EXPECT_EQ(window_.callsOf(readyName(id)).size(), 1u);
    }

    TEST_F(TestThrottle, TheMadeUpCallCountsForTheNextPeriod)
    {
        const auto id = makeThrottle(150, true);
        EXPECT_TRUE(mayCall(id));
        EXPECT_FALSE(mayCall(id));
        ASSERT_TRUE(window_.waitForCalls(readyName(id), 1));
        EXPECT_FALSE(mayCall(id));
    }

    TEST_F(TestThrottle, RemovedThrottleDoesNotCallAnymore)
    {
        const auto id = makeThrottle(60, true);
        EXPECT_TRUE(mayCall(id));
        EXPECT_FALSE(mayCall(id));
        window_.callBackend("Nui::removeThrottle", {id});
        std::this_thread::sleep_for(std::chrono::milliseconds{150});
        EXPECT_TRUE(window_.callsOf(readyName(id)).empty());
    }

    TEST_F(TestThrottle, ThrottlesAreIndependent)
    {
        const auto first = makeThrottle(5000, false);
        const auto second = makeThrottle(5000, false);
        EXPECT_TRUE(mayCall(first));
        EXPECT_TRUE(mayCall(second));
        EXPECT_FALSE(mayCall(first));
    }
}
