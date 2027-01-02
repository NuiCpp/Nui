#pragma once

#include <gtest/gtest.h>

#include "../common_test_fixture.hpp"

#include <nui/frontend/components/text_input.hpp>

#include <string>

namespace Nui::Tests
{
    using namespace Engine;

    class TestTextInput : public CommonTestFixture
    {};

    // The mocked DOM does not connect the attribute and the property like a browser does, the property has to be set.
    TEST_F(TestTextInput, ChangeFromCodeIsShownAfterTyping)
    {
        Observed<std::string> model{"Joe"};

        render(Components::TextInput(model)());

        auto element = Nui::val::global("document")["body"];
        ASSERT_TRUE(element.hasOwnProperty("value"));
        EXPECT_EQ(element["value"].as<std::string>(), "Joe");

        element.set("value", "typed");
        Nui::val event = Nui::val::object();
        event.set("target", element);
        element["oninput"](event);
        EXPECT_EQ(model.value(), "typed");

        model = "";
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(element["value"].as<std::string>(), "");

        model = "changed";
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(element["value"].as<std::string>(), "changed");
    }
}
