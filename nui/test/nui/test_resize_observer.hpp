#pragma once

#include <gtest/gtest.h>

#include "common_test_fixture.hpp"
#include "engine/function.hpp"
#include "engine/global_object.hpp"
#include "engine/object.hpp"

#include <nui/frontend/api/resize_observer.hpp>

#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace Nui::Tests
{
    using namespace Engine;

    class TestResizeObserver : public CommonTestFixture
    {
      protected:
        // The mocked val can be made from any function, a lambda would be ambiguous.
        using OnResize =
            std::function<void(std::vector<WebApi::ResizeObserverEntry> const&, WebApi::ResizeObserver const&)>;

        void SetUp() override
        {
            globalObject.emplace("ResizeObserver", Object{});
            Nui::val::global("ResizeObserver").set("constructor", Function{[this](Nui::val callback) -> Nui::val {
                                                       const auto index = static_cast<int>(callbacks_.size());
                                                       callbacks_.push_back(callback);
                                                       auto observer = Nui::val::object();
                                                       observer.set("disconnect", Function{[this, index]() {
                                                                        disconnected_.push_back(index);
                                                                    }});
                                                       return observer;
                                                   }});
        }

        static WebApi::ResizeObserver makeObserver()
        {
            return WebApi::ResizeObserver{OnResize{[](auto const&, auto const&) {}}};
        }

        std::vector<Nui::val> callbacks_{};
        std::vector<int> disconnected_{};
    };

    TEST_F(TestResizeObserver, MovedObserverStillCallsItsFunction)
    {
        WebApi::ResizeObserver const* calledWith = nullptr;
        const OnResize onResize = [&calledWith](auto const&, auto const& observer) {
            calledWith = &observer;
        };
        auto original = std::make_unique<WebApi::ResizeObserver>(onResize);
        const WebApi::ResizeObserver moved{std::move(*original)};
        original.reset();
        EXPECT_TRUE(disconnected_.empty());

        callbacks_.at(0)(Nui::val::array(), Nui::val::undefined());

        EXPECT_EQ(calledWith, &moved);
    }

    TEST_F(TestResizeObserver, AssigningAnotherObserverDisconnectsTheOldOne)
    {
        auto observer = makeObserver();

        observer = makeObserver();

        EXPECT_EQ(disconnected_, std::vector<int>{0});
    }

    TEST_F(TestResizeObserver, ObserverThatIsAssignedAfterAMoveIsDisconnected)
    {
        auto observer = std::make_unique<WebApi::ResizeObserver>(makeObserver());
        const auto moved = std::move(*observer);
        *observer = makeObserver();

        observer.reset();

        EXPECT_EQ(disconnected_, std::vector<int>{1});
    }
}
