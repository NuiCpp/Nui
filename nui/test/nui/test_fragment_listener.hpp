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
            Nui::val::global("window").set(
                "addEventListener", Function{[this](std::string event, Nui::val listener) -> Nui::val {
                    if (event == "hashchange")
                        hashChangeListener_ = listener;
                    return Nui::val::undefined();
                }});
        }

        void navigateTo(std::string const& url)
        {
            auto event = Nui::val::object();
            event.set("newURL", url);
            hashChangeListener_(event);
        }

        Nui::Observed<std::string> fragment_{"before"};
        Nui::val hashChangeListener_{Nui::val::undefined()};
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

    TEST_F(TestFragmentListener, NavigatingGivesTheFragmentOfTheNewAddress)
    {
        openPageWithHash("");
        Nui::listenToFragmentChanges(fragment_);

        navigateTo("http://localhost/#about");
        EXPECT_EQ(fragment_.value(), "about");

        navigateTo("http://localhost/");
        EXPECT_EQ(fragment_.value(), "");
    }

    TEST_F(TestFragmentListener, OpeningAndNavigatingGiveTheSameFragmentIfItContainsAHashSign)
    {
        openPageWithHash("#/search?color=#fff");
        Nui::listenToFragmentChanges(fragment_);
        EXPECT_EQ(fragment_.value(), "/search?color=#fff");

        navigateTo("http://localhost/#/search?color=#000");
        EXPECT_EQ(fragment_.value(), "/search?color=#000");
    }
}
