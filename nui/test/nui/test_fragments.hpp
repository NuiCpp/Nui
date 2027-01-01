#pragma once

#include <gtest/gtest.h>

#include "common_test_fixture.hpp"
#include "engine/array.hpp"
#include "engine/document.hpp"
#include "engine/global_object.hpp"

#include <nui/frontend/elements.hpp>
#include <nui/frontend/attributes.hpp>

#include <list>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace Nui::Tests
{
    class TestFragments : public CommonTestFixture
    {
      protected:
        /// The texts of the elements in the parent. The comments that mark the end of fragments are left out.
        static std::string shown(Nui::val const& parent)
        {
            constexpr int elementNode = 1;

            std::string texts;
            for (auto const& child : parent["childNodes"].as<Engine::Array&>())
            {
                Nui::val node{child};
                if (node["nodeType"].as<int>() == elementNode)
                    texts += node["textContent"].as<std::string>() + "|";
            }
            return texts;
        }

        static void sync()
        {
            globalEventContext.executeActiveEventsImmediately();
        }

        Nui::val parent_{};
    };

    TEST_F(TestFragments, ElementsOfAFragmentAreGoneWithTheRowAroundIt)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using Nui::Elements::fragment;
        using Nui::Elements::span;

        // In an application the text belongs to the row and is gone with it too.
        Observed<std::string> text{"text"};
        Observed<int> neverChanges{0};
        Observed<std::vector<int>> rows{{1, 2}};
        const auto token = std::make_shared<int>();
        int updated = 0;
        render(body{}(range(rows), [&](long long, int) -> Nui::ElementRenderer {
            return div{}(fragment(observe(neverChanges), [&, token]() -> Nui::ElementRenderer {
                return span{}(observe(text), [&](std::string const& value) {
                    ++updated;
                    return value;
                });
            }));
        }));
        updated = 0;

        text = "changed before the rows are erased";
        rows.clear();
        sync();
        EXPECT_EQ(updated, 0);

        text = "changed after the rows were erased";
        sync();
        EXPECT_EQ(updated, 0);
        EXPECT_EQ(token.use_count(), 1);
    }

    TEST_F(TestFragments, ReplacedRowDoesNotRenderItsOldFragment)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using Nui::Elements::fragment;
        using Nui::Elements::span;
        using namespace Nui::Attributes;

        Nui::val row;
        bool showOld = true;
        Observed<std::string> oldText{"old"};
        Observed<std::vector<int>> rows{{1}};
        render(body{}(range(rows), [&](long long, int) -> Nui::ElementRenderer {
            if (!showOld)
                return div{reference = row}(span{}("new"));
            return div{}(fragment(observe(oldText), [&]() -> Nui::ElementRenderer {
                return span{}(oldText.value());
            }));
        }));

        showOld = false;
        rows[0] = 2;
        sync();
        oldText = "changed";
        sync();
        EXPECT_EQ(shown(row), "new|");
    }

    TEST_F(TestFragments, SeveralFragmentsInOneParentChangeInPlace)
    {
        using Nui::Elements::body;
        using Nui::Elements::fragment;
        using Nui::Elements::span;
        using namespace Nui::Attributes;

        Observed<std::string> first{"a"};
        Observed<std::string> second{"b"};
        const auto show = [](Observed<std::string>& text) {
            return fragment(observe(text), [&text]() -> Nui::ElementRenderer {
                if (text.value().empty())
                    return nil();
                return span{}(text.value());
            });
        };
        render(
            body{reference = parent_}(span{}("1"), show(first), span{}("2"), show(second), show(first), span{}("3")));
        EXPECT_EQ(shown(parent_), "1|a|2|b|a|3|");

        first = "c";
        sync();
        EXPECT_EQ(shown(parent_), "1|c|2|b|c|3|");

        second = "";
        sync();
        EXPECT_EQ(shown(parent_), "1|c|2|c|3|");

        first = "d";
        second = "e";
        sync();
        EXPECT_EQ(shown(parent_), "1|d|2|e|d|3|");
    }

    TEST_F(TestFragments, FragmentCanReturnAFragment)
    {
        using Nui::Elements::body;
        using Nui::Elements::fragment;
        using Nui::Elements::span;
        using namespace Nui::Attributes;

        Observed<bool> loggedIn{false};
        render(
            body{reference = parent_}(
                fragment(
                    observe(loggedIn),
                    [&]() -> Nui::ElementRenderer {
                        if (loggedIn.value())
                            return fragment(span{}("name"), span{}("log out"));
                        return span{}("log in");
                    }),
                span{}("end")));

        for (int round = 0; round != 2; ++round)
        {
            EXPECT_EQ(shown(parent_), "log in|end|") << round;
            loggedIn = true;
            sync();
            EXPECT_EQ(shown(parent_), "name|log out|end|") << round;
            loggedIn = false;
            sync();
        }
    }

    TEST_F(TestFragments, ManyElementsOfAFragmentAreRemovedWhenItChanges)
    {
        using Nui::Elements::body;
        using Nui::Elements::fragment;
        using Nui::Elements::span;
        using namespace Nui::Attributes;

        Observed<std::string> text{"a"};
        render(
            body{reference = parent_}(
                span{}("start"),
                fragment(
                    observe(text),
                    [&]() -> Nui::ElementRenderer {
                        const auto element = [&]() {
                            return span{}(text.value());
                        };
                        return fragment(element(), element(), element(), element(), element(), element());
                    }),
                span{}("end")));

        text = "b";
        sync();
        EXPECT_EQ(shown(parent_), "start|b|b|b|b|b|b|end|");
    }

    TEST_F(TestFragments, FragmentCanShowText)
    {
        using Nui::Elements::body;
        using Nui::Elements::fragment;
        using Nui::Elements::span;
        using namespace Nui::Attributes;

        const auto textOf = [](Nui::val const& parent) {
            constexpr int textNode = 3;

            // The text can be set on the parent or be a node of its own.
            std::string text;
            if (parent.hasOwnProperty("textContent"))
                text = parent["textContent"].as<std::string>();
            for (auto const& child : parent["childNodes"].as<Engine::Array&>())
            {
                Nui::val node{child};
                if (node["nodeType"].as<int>() == textNode)
                    text += node["nodeValue"].as<std::string>();
            }
            return text;
        };

        Observed<std::string> text{"a"};
        render(body{reference = parent_}(fragment(text)));
        EXPECT_EQ(textOf(parent_), "a");

        text = "b";
        sync();
        EXPECT_EQ(textOf(parent_), "b");

        render(body{reference = parent_}(fragment("never changes")));
        EXPECT_EQ(textOf(parent_), "never changes");
    }

    TEST_F(TestFragments, FragmentInAFragmentChangesOnItsOwn)
    {
        using Nui::Elements::body;
        using Nui::Elements::fragment;
        using Nui::Elements::span;
        using namespace Nui::Attributes;

        Observed<std::string> outer{"a"};
        Observed<std::string> inner{"1"};
        int outerRendered = 0;
        int innerRendered = 0;
        render(
            body{reference = parent_}(
                span{}("start"),
                fragment(
                    observe(outer),
                    [&]() -> Nui::ElementRenderer {
                        ++outerRendered;
                        return fragment(
                            span{}(outer.value()),
                            fragment(
                                observe(inner),
                                [&]() -> Nui::ElementRenderer {
                                    ++innerRendered;
                                    return span{}(inner.value());
                                }),
                            span{}(outer.value()));
                    }),
                span{}("end")));
        EXPECT_EQ(shown(parent_), "start|a|1|a|end|");

        outerRendered = 0;
        inner = "2";
        sync();
        EXPECT_EQ(shown(parent_), "start|a|2|a|end|");
        EXPECT_EQ(outerRendered, 0);

        outer = "b";
        sync();
        EXPECT_EQ(shown(parent_), "start|b|2|b|end|");

        // The fragment that was rendered before does not render anymore.
        innerRendered = 0;
        inner = "3";
        sync();
        EXPECT_EQ(shown(parent_), "start|b|3|b|end|");
        EXPECT_EQ(innerRendered, 1);
    }

    TEST_F(TestFragments, ElementWithObservedValuesCanShowAFragmentWithOthers)
    {
        using Nui::Elements::body;
        using Nui::Elements::fragment;
        using Nui::Elements::span;
        using namespace Nui::Attributes;

        Observed<std::string> tab{"files"};
        Observed<int> count{1};
        render(body{reference = parent_}(observe(tab), [&]() -> Nui::ElementRenderer {
            return fragment(observe(count), [&]() -> Nui::ElementRenderer {
                return span{}(tab.value() + std::to_string(count.value()));
            });
        }));

        tab = "logs";
        sync();
        EXPECT_EQ(shown(parent_), "logs1|");

        count = 2;
        sync();
        EXPECT_EQ(shown(parent_), "logs2|");
    }

    TEST_F(TestFragments, CaseOfASwitchCanBeAFragment)
    {
        using namespace Nui::Attributes;
        using Nui::Elements::body;
        using Nui::Elements::case_;
        using Nui::Elements::default_;
        using Nui::Elements::fragment;
        using Nui::Elements::span;
        using Nui::Elements::switch_;

        Observed<int> page{0};
        render(
            body{reference = parent_}(switch_(page)(
                default_()(span{}("default")),
                case_(0)(fragment(span{}("a"), span{}("b"))),
                case_(1)(fragment(span{}("c"), span{}("d"))))));
        EXPECT_EQ(shown(parent_), "a|b|");

        page = 1;
        sync();
        EXPECT_EQ(shown(parent_), "c|d|");

        page = 2;
        sync();
        EXPECT_EQ(shown(parent_), "default|");
    }

#ifndef NDEBUG
    TEST_F(TestFragments, FragmentAsChildOfARangeIsReported)
    {
        using Nui::Elements::body;
        using Nui::Elements::fragment;
        using Nui::Elements::span;

        Observed<int> value{0};
        const auto fragments = std::vector<Nui::ElementRenderer>{
            fragment(span{}("a"), span{}("b")), fragment(observe(value), []() -> Nui::ElementRenderer {
                return span{}("a");
            })};

        Observed<std::vector<int>> vector{{1}};
        Observed<std::list<int>> list{{1}};
        Observed<std::map<int, int>> map{{{1, 1}}};
        const auto expectReported = [&](auto& container) {
            for (auto const& renderer : fragments)
            {
                const auto row = [](long long, auto const&) -> Nui::ElementRenderer {
                    return span{}("row");
                };
                EXPECT_NO_THROW(render(body{}(range(container).before(span{}("a")).after(span{}("b")), row)));
                EXPECT_THROW(render(body{}(range(container).before(renderer), row)), std::runtime_error);
                EXPECT_THROW(render(body{}(range(container).after(renderer), row)), std::runtime_error);
                EXPECT_THROW(
                    render(
                        body{}(
                            range(container),
                            [&](long long, auto const&) -> Nui::ElementRenderer {
                                return renderer;
                            })),
                    std::runtime_error);
            }
        };
        expectReported(vector);
        expectReported(list);
        expectReported(map);
    }

    TEST_F(TestFragments, FragmentAsNewOrChangedRowIsReported)
    {
        using Nui::Elements::body;
        using Nui::Elements::fragment;
        using Nui::Elements::span;

        const auto row = [](long long, int value) -> Nui::ElementRenderer {
            if (value == 0)
                return span{}("row");
            return fragment(span{}("a"));
        };

        Observed<std::vector<int>> inserted{};
        render(body{}(range(inserted), row));
        inserted.push_back(1);
        EXPECT_THROW(sync(), std::runtime_error);

        Observed<std::vector<int>> changed{{0}};
        render(body{}(range(changed), row));
        changed[0] = 1;
        EXPECT_THROW(sync(), std::runtime_error);
    }
#endif
}
