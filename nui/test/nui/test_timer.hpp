#pragma once

#include <gtest/gtest.h>

#include "common_test_fixture.hpp"
#include "engine/function.hpp"
#include "engine/global_object.hpp"
#include "engine/object.hpp"

#include <nui/frontend/api/timer.hpp>

#include <vector>

namespace Nui::Tests
{
    using namespace Engine;

    class TestTimer : public CommonTestFixture
    {
      protected:
        void SetUp() override
        {
            auto backend = Nui::val::object();
            backend.set("Nui::removeTimer", Function{[this](Nui::val id) {
                            stopped_.push_back(id.as<long long>());
                        }});

            globalObject.emplace("nui_rpc", Object{});
            Nui::val::global("nui_rpc").set("backend", backend);
            Nui::val::global("nui_rpc").set("frontend", Nui::val::object());
        }

        std::vector<long long> stopped_{};
    };

    TEST_F(TestTimer, AssigningAnotherTimerStopsTheOldOne)
    {
        TimerHandle handle{1};

        handle = TimerHandle{2};

        EXPECT_EQ(stopped_, std::vector<long long>{1});
        EXPECT_TRUE(handle.hasActiveTimer());
    }

    TEST_F(TestTimer, AssigningAnEmptyHandleStopsTheTimer)
    {
        TimerHandle handle{1};

        handle = TimerHandle{};

        EXPECT_EQ(stopped_, std::vector<long long>{1});
        EXPECT_FALSE(handle.hasActiveTimer());
    }
}
