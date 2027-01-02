#pragma once

#include <gtest/gtest.h>

#include "common_test_fixture.hpp"
#include "engine/function.hpp"
#include "engine/global_object.hpp"
#include "engine/object.hpp"

#include <nui/frontend/rpc_client.hpp>

#include <memory>
#include <utility>

namespace Nui::Tests
{
    using namespace Engine;

    class TestAutoUnregister : public CommonTestFixture
    {
      protected:
        void SetUp() override
        {
            globalObject.emplace("nui_rpc", Object{});
            Nui::val::global("nui_rpc").set("frontend", Nui::val::object());
        }

        static bool isRegistered(char const* name)
        {
            return Nui::val::global("nui_rpc")["frontend"].hasOwnProperty(name);
        }
    };

    TEST_F(TestAutoUnregister, AssigningAnotherFunctionUnregistersTheOldOne)
    {
        auto registration = RpcClient::autoRegisterFunction("first", []() {});

        registration = RpcClient::autoRegisterFunction("second", []() {});

        EXPECT_FALSE(isRegistered("first"));
        EXPECT_TRUE(isRegistered("second"));
    }

    TEST_F(TestAutoUnregister, AssigningAnEmptyOneUnregistersTheFunction)
    {
        auto registration = RpcClient::autoRegisterFunction("first", []() {});

        registration = RpcClient::AutoUnregister{};

        EXPECT_FALSE(isRegistered("first"));
    }

    TEST_F(TestAutoUnregister, ReplacedFunctionCanOwnTheAssignedOne)
    {
        auto next = std::make_unique<OnDestroy>([]() {});
        auto& nextReference = *next;
        OnDestroy onDestroy{[next = std::shared_ptr<OnDestroy>{std::move(next)}]() {}};

        onDestroy = std::move(nextReference);
    }

    TEST_F(TestAutoUnregister, ReplacedFunctionIsCalledOnce)
    {
        int calls = 0;
        OnDestroy onDestroy{[]() {}};
        onDestroy = OnDestroy{[&calls, &onDestroy]() {
            if (++calls < 5)
                onDestroy.trigger();
        }};

        onDestroy = OnDestroy{[]() {}};

        EXPECT_EQ(calls, 1);
    }

    TEST_F(TestAutoUnregister, FunctionThatReplacesOneWithTheSameNameStaysRegistered)
    {
        {
            auto registration = RpcClient::autoRegisterFunction("first", []() {});

            registration = RpcClient::autoRegisterFunction("first", []() {});

            EXPECT_TRUE(isRegistered("first"));
        }
        EXPECT_FALSE(isRegistered("first"));
    }
}
