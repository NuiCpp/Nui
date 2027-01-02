#pragma once

#include <gtest/gtest.h>

#include "common_test_fixture.hpp"
#include "engine/function.hpp"
#include "engine/global_object.hpp"
#include "engine/object.hpp"

#include <nui/frontend/filesystem/file.hpp>

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Nui::Tests
{
    using namespace Engine;

    class TestAsyncFile : public CommonTestFixture
    {
      protected:
        void SetUp() override
        {
            auto backend = Nui::val::object();
            backend.set("Nui::openFile", Function{[this](Nui::val backChannel, Nui::val, Nui::val) {
                            auto answer = Nui::val::object();
                            answer.set("success", true);
                            answer.set("id", ++lastId_);
                            Nui::val::global("nui_rpc")["frontend"].call<void>(
                                backChannel.as<std::string>().c_str(), answer);
                        }});
            backend.set("Nui::closeFile", Function{[this](Nui::val id) {
                            closed_.push_back(id.as<long long>());
                        }});

            globalObject.emplace("nui_rpc", Object{});
            Nui::val::global("nui_rpc").set("backend", backend);
            Nui::val::global("nui_rpc").set("frontend", Nui::val::object());
            Nui::val::global("nui_rpc").set("tempId", 0);
        }

        static std::optional<AsyncFile> open()
        {
            std::optional<AsyncFile> result{};
            openFile("file", std::ios_base::in, [&result](std::optional<AsyncFile>&& file) {
                result.emplace(std::move(*file));
            });
            return result;
        }

        int lastId_{0};
        std::vector<long long> closed_{};
    };

    TEST_F(TestAsyncFile, FileThatIsMovedOutOfTheCallbackStaysOpen)
    {
        auto file = open();
        EXPECT_TRUE(closed_.empty());

        file.reset();
        EXPECT_EQ(closed_, std::vector<long long>{1});
    }

    TEST_F(TestAsyncFile, AssigningAnotherFileClosesTheOldOne)
    {
        auto first = open();
        auto second = open();

        *first = std::move(*second);

        EXPECT_EQ(closed_, std::vector<long long>{1});
    }
}
