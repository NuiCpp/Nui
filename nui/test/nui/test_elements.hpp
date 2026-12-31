#pragma once

#include <gtest/gtest.h>

#include "common_test_fixture.hpp"
#include "engine/global_object.hpp"
#include "engine/document.hpp"
#include "engine/object.hpp"

#include <nui/frontend/dom/element.hpp>
#include <nui/frontend/elements.hpp>
#include <nui/frontend/attributes.hpp>

namespace Nui::Tests
{
    using namespace Engine;
    using namespace std::string_literals;

    class TestElements : public CommonTestFixture
    {};

    TEST_F(TestElements, CanMakeStandaloneElement)
    {
        using Nui::Elements::div;

        EXPECT_NO_THROW(std::shared_ptr<Nui::Dom::Element> element = Nui::Dom::makeStandaloneElement(div{}("Test")));
    }

    TEST_F(TestElements, StandaloneElementIsOfCorrectType)
    {
        using Nui::Elements::button;

        std::shared_ptr<Nui::Dom::Element> element = Nui::Dom::makeStandaloneElement(button{}("Test"));

        EXPECT_EQ(element->tagName(), "button"s);
    }

    TEST_F(TestElements, StandaloneElementTestContentIsSet)
    {
        using Nui::Elements::div;

        std::shared_ptr<Nui::Dom::Element> element = Nui::Dom::makeStandaloneElement(div{}("Test"));

        EXPECT_EQ(element->val()["textContent"].as<std::string>(), "Test"s);
    }

    TEST_F(TestElements, AttributesOnStandaloneElementAreSet)
    {
        using Nui::Elements::div;
        using Nui::Attributes::class_;

        std::shared_ptr<Nui::Dom::Element> element = Nui::Dom::makeStandaloneElement(div{class_ = "hi"}("Test"));

        EXPECT_EQ(element->val()["attributes"]["class"].as<std::string>(), "hi"s);
    }

    TEST_F(TestElements, CanSetDeferredAttributesOnStandaloneElement)
    {
        using Nui::Elements::div;
        using Nui::Attributes::class_;

        std::function<void()> deferred;
        std::shared_ptr<Nui::Dom::Element> element = Nui::Dom::makeStandaloneElement(div{!class_ = "hi"}("Test"));

        EXPECT_EQ(element->val()["attributes"]["class"].as<std::string>(), "hi"s);
    }

    namespace
    {
        struct CopyCountingHandler
        {
            explicit CopyCountingHandler(int& copies)
                : copies{&copies}
            {}
            CopyCountingHandler(CopyCountingHandler const& other)
                : copies{other.copies}
            {
                ++*copies;
            }
            CopyCountingHandler(CopyCountingHandler&&) = default;
            CopyCountingHandler& operator=(CopyCountingHandler const&) = delete;
            CopyCountingHandler& operator=(CopyCountingHandler&&) = delete;
            ~CopyCountingHandler() = default;

            void operator()() const
            {}

            int* copies;
        };
    }

    TEST_F(TestElements, DescribingNestedElementsDoesNotCopyAttributes)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;
        using Nui::Attributes::id;
        using Nui::Attributes::onClick;

        int copies = 0;
        Nui::Attribute handler = onClick = std::function<void()>{CopyCountingHandler{copies}};
        copies = 0;

        Nui::ElementRenderer renderer = div{}(div{}(span{id = "a"}(), div{id = "b", std::move(handler)}("text")));

        EXPECT_EQ(copies, 0);
        const auto element = Nui::Dom::makeStandaloneElement(renderer);
        EXPECT_TRUE((*(*element)[0])[1]->val().hasOwnProperty("onclick"));
    }

    TEST_F(TestElements, DescribingAnyContentDoesNotCopyAttributes)
    {
        using Nui::Elements::div;
        using Nui::Attributes::onClick;

        int copies = 0;
        const auto copiesWith = [&copies](auto&& giveContent) {
            Nui::Attribute handler = onClick = std::function<void()>{CopyCountingHandler{copies}};
            copies = 0;
            Nui::ElementRenderer renderer = giveContent(div{std::move(handler)});
            return copies;
        };

        Nui::Observed<std::string> text{"text"};
        Nui::Observed<std::vector<int>> list{std::vector<int>{1, 2}};
        std::vector<int> plainList{1, 2};
        const auto row = [](long long, int) -> Nui::ElementRenderer {
            return div{}();
        };

        EXPECT_EQ(
            copiesWith([](div&& element) {
                return std::move(element)();
            }),
            0);
        EXPECT_EQ(
            copiesWith([](div&& element) {
                return std::move(element)("text"s);
            }),
            0);
        EXPECT_EQ(
            copiesWith([](div&& element) {
                return std::move(element)(std::string_view{"text"});
            }),
            0);
        EXPECT_EQ(
            copiesWith([](div&& element) {
                return std::move(element)(1);
            }),
            0);
        EXPECT_EQ(
            copiesWith([](div&& element) {
                return std::move(element)([]() {
                    return "text"s;
                });
            }),
            0);
        EXPECT_EQ(
            copiesWith([](div&& element) {
                return std::move(element)([]() -> Nui::ElementRenderer {
                    return div{}();
                });
            }),
            0);
        EXPECT_EQ(
            copiesWith([&](div&& element) {
                return std::move(element)(text);
            }),
            0);
        EXPECT_EQ(
            copiesWith([&](div&& element) {
                return std::move(element)(Nui::observe(text), []() -> Nui::ElementRenderer {
                    return div{}();
                });
            }),
            0);
        EXPECT_EQ(
            copiesWith([&](div&& element) {
                return std::move(element)(Nui::range(list), row);
            }),
            0);
        EXPECT_EQ(
            copiesWith([&](div&& element) {
                return std::move(element)(Nui::range(plainList, text), row);
            }),
            0);
    }

    TEST_F(TestElements, AttributeCanBeUsedForSeveralElements)
    {
        using Nui::Elements::div;
        using Nui::Attributes::class_;

        Nui::Attribute const shared = class_ = "shared";
        const auto element = Nui::Dom::makeStandaloneElement(div{shared}(div{shared}(), div{shared}("text")));

        EXPECT_EQ(element->val()["attributes"]["class"].as<std::string>(), "shared"s);
        EXPECT_EQ((*element)[0]->val()["attributes"]["class"].as<std::string>(), "shared"s);
        EXPECT_EQ((*element)[1]->val()["attributes"]["class"].as<std::string>(), "shared"s);
    }

    TEST_F(TestElements, AttributesAndChildrenCanBeGivenAsVectors)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;
        using Nui::Attributes::class_;
        using Nui::Attributes::id;

        std::vector<Nui::Attribute> attributes{class_ = "a", id = "b"};
        std::vector<Nui::ElementRenderer> children{span{}("first"), span{}("second")};

        for (int i = 0; i != 2; ++i)
        {
            const auto element = Nui::Dom::makeStandaloneElement(div{attributes}(children));

            EXPECT_EQ(element->val()["attributes"]["class"].as<std::string>(), "a"s);
            EXPECT_EQ(element->val()["attributes"]["id"].as<std::string>(), "b"s);
            ASSERT_EQ(element->childCount(), 2);
            EXPECT_EQ((*element)[1]->val()["textContent"].as<std::string>(), "second"s);
        }
    }

    TEST_F(TestElements, RendererCanBeUsedSeveralTimes)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;
        using Nui::Attributes::class_;

        Nui::ElementRenderer const renderer = div{class_ = "a"}(span{class_ = "b"}("text"));

        for (int i = 0; i != 2; ++i)
        {
            const auto element = Nui::Dom::makeStandaloneElement(renderer);

            EXPECT_EQ(element->val()["attributes"]["class"].as<std::string>(), "a"s);
            ASSERT_EQ(element->childCount(), 1);
            EXPECT_EQ((*element)[0]->val()["attributes"]["class"].as<std::string>(), "b"s);
            EXPECT_EQ((*element)[0]->val()["textContent"].as<std::string>(), "text"s);
        }
    }
}
