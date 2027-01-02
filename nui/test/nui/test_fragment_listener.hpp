#pragma once

#include <gtest/gtest.h>

#include "common_test_fixture.hpp"
#include "engine/function.hpp"
#include "engine/global_object.hpp"
#include "engine/object.hpp"

#include <nui/frontend/utility/fragment_listener.hpp>

#include <string>

namespace Nui::Tests
{
    using namespace Engine;
    using namespace std::string_literals;

    class TestFragmentListener : public CommonTestFixture
    {
      protected:
        void openPageWithHash(std::string const& hash)
        {
            globalObject.emplace("location", Object{});
            Nui::val::global("location").set("hash", hash);

            globalObject.emplace("window", Object{});
            Nui::val::global("window").set("addEventListener", Function{[](std::string, Nui::val) -> Nui::val {
                                               return Nui::val::undefined();
                                           }});
        }

        Nui::Observed<std::string> fragment_{"before"};
    };

    TEST_F(TestFragmentListener, AddressWithoutFragmentGivesEmptyFragment)
    {
        openPageWithHash("");

        Nui::listenToFragmentChanges(fragment_);

        EXPECT_EQ(fragment_.value(), "");
    }

    TEST_F(TestFragmentListener, FragmentOfTheAddressIsTakenWithoutTheHashSign)
    {
        openPageWithHash("#about");

        Nui::listenToFragmentChanges(fragment_);

        EXPECT_EQ(fragment_.value(), "about");
    }
}
