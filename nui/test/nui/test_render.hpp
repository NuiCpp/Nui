#pragma once

#include <gtest/gtest.h>

#include "common_test_fixture.hpp"
#include "engine/global_object.hpp"
#include "engine/document.hpp"
#include "engine/function.hpp"

#include <nui/frontend/elements.hpp>
#include <nui/frontend/attributes.hpp>
#include <nui/frontend/svg_elements.hpp>
#include <nui/frontend/svg_attributes.hpp>
#include <nui/frontend/dom/reference.hpp>
#include <nui/frontend/utility/stabilize.hpp>

#include <cctype>
#include <list>
#include <map>
#include <vector>
#include <string>

namespace Nui::Tests
{
    using namespace Engine;

    class TestRender : public CommonTestFixture
    {
      protected:
        /// Counts how often the node is removed by itself.
        static void countRemovals(Nui::val node, int& removals)
        {
            node.set("remove", Function{[&removals, remove = node["remove"]]() mutable -> Nui::val {
                         ++removals;
                         return remove();
                     }});
        }

        /// The ids of the elements in the given one, in their order.
        static std::vector<std::string> shownIds(Nui::val parent = Nui::val::global("document")["body"])
        {
            std::vector<std::string> ids;
            auto children = parent["children"];
            for (long long i = 0, end = children["length"].as<long long>(); i != end; ++i)
            {
                // Comments are children in the mocked DOM too.
                if (children[i].hasOwnProperty("attributes"))
                    ids.push_back(children[i]["attributes"]["id"].as<std::string>());
            }
            return ids;
        }
    };

    TEST_F(TestRender, CanRenderBasicDiv)
    {
        using Nui::Elements::div;

        render(div{}());

        EXPECT_EQ(Nui::val::global("document")["body"]["tagName"].as<std::string>(), "div");
    }

    TEST_F(TestRender, CanRenderSpan)
    {
        using Nui::Elements::span;

        render(span{}());

        EXPECT_EQ(Nui::val::global("document")["body"]["tagName"].as<std::string>(), "span");
    }

    TEST_F(TestRender, SingleChildIsRendered)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;

        render(div{}(span{}()));

        ASSERT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["tagName"].as<std::string>(), "span");
    }

    TEST_F(TestRender, MultipleChildrenAreRendered)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;
        render(div{}(span{}(), div{}()));
        ASSERT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 2);
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["tagName"].as<std::string>(), "span");
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][1]["tagName"].as<std::string>(), "div");
    }

    TEST_F(TestRender, CanRenderText)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;
        render(div{}(span{}("Hello World")));
        ASSERT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["textContent"].as<std::string>(), "Hello World");
    }

    TEST_F(TestRender, TextBodyCanBeObservedVariable)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;
        using namespace Nui::Attributes;

        Nui::val elem;
        Observed<std::string> textContent{"Hello World"};

        render(div{}(span{reference = elem}(textContent)));

        EXPECT_EQ(elem["textContent"].as<std::string>(), "Hello World");
        textContent = "Changed";
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(elem["textContent"].as<std::string>(), "Changed");
    }

    TEST_F(TestRender, TextBodyCanBeObservedIntegral)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;
        using namespace Nui::Attributes;

        Nui::val elem;
        Observed<int> textContent{13};

        render(div{}(span{reference = elem}(textContent)));

        EXPECT_EQ(elem["textContent"].as<std::string>(), "13");
        textContent = 31;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(elem["textContent"].as<std::string>(), "31");
    }

    TEST_F(TestRender, TextBodyCanBeObservedFloatingPoint)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;
        using namespace Nui::Attributes;

        Nui::val elem;
        Observed<double> textContent{13.5};

        render(div{}(span{reference = elem}(textContent)));

        EXPECT_DOUBLE_EQ(std::stod(elem["textContent"].as<std::string>()), 13.5);
        textContent = 31.5;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_DOUBLE_EQ(std::stod(elem["textContent"].as<std::string>()), 31.5);
    }

    TEST_F(TestRender, CanRenderUsingRendererFunction)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        render(body{}([]() {
            return div{}();
        }));

        EXPECT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["tagName"].as<std::string>(), "div");
    }

    TEST_F(TestRender, CanRenderUsingFunctionReturningString)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        render(body{}([]() {
            return std::string{"testContent"};
        }));

        EXPECT_EQ(Nui::val::global("document")["body"]["textContent"].as<std::string>(), "testContent");
    }

    TEST_F(TestRender, CanRenderUsingFunctionDependingOnObserved)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        Nui::val nested;
        Observed<bool> toggle{true};

        render(body{}(observe(toggle), [&toggle, &nested]() {
            if (*toggle)
            {
                return div{reference = nested}("Hello");
            }
            else
            {
                return div{reference = nested}("Goodbye");
            }
        }));

        EXPECT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 1);
        EXPECT_EQ(nested["textContent"].as<std::string>(), "Hello");
        toggle = false;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(nested["textContent"].as<std::string>(), "Goodbye");
    }

    TEST_F(TestRender, CanRenderUsingFunctionDependingOnMultipleObserved)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        Nui::val nested;
        Observed<bool> toggle{true};
        Observed<std::string> text{"Hello"};

        render(body{}(observe(toggle, text), [&toggle, &nested, &text]() -> ElementRenderer {
            if (*toggle)
            {
                return div{reference = nested}(*text);
            }
            else
            {
                return div{reference = nested}("Goodbye");
            }
        }));

        EXPECT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 1);
        EXPECT_EQ(nested["textContent"].as<std::string>(), "Hello");

        text = "Changed";
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(nested["textContent"].as<std::string>(), "Changed");

        toggle = false;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(nested["textContent"].as<std::string>(), "Goodbye");
    }

    TEST_F(TestRender, CanRenderRange)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        Observed<std::vector<char>> vec{{'A', 'B', 'C', 'D'}};

        render(body{}(range(vec), [&vec](long long i, auto const& element) {
            return div{}(std::string{element} + ":" + std::to_string(i));
        }));

        EXPECT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 4);

        for (int i = 0; i != vec.size(); ++i)
        {
            EXPECT_EQ(
                Nui::val::global("document")["body"]["children"][i]["textContent"].as<std::string>(),
                std::string{vec[i]} + ":" + std::to_string(i));
        }
    }

    TEST_F(TestRender, UpdateInRangeUpdatesDom)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        Observed<std::vector<char>> vec{{'A', 'B', 'C', 'D'}};

        auto verifyParity = [&vec]() {
            EXPECT_EQ(
                Nui::val::global("document")["body"]["children"]["length"].as<long long>(),
                static_cast<long long>(vec.size()));
            for (int i = 0; i != vec.size(); ++i)
            {
                EXPECT_EQ(
                    Nui::val::global("document")["body"]["children"][i]["textContent"].as<std::string>(),
                    std::string{vec[i]} + ":" + std::to_string(i));
            }
        };

        render(body{}(range(vec), [&vec](long long i, auto const& element) {
            return div{}(std::string{element} + ":" + std::to_string(i));
        }));

        verifyParity();

        vec[2] = 'X';
        globalEventContext.executeActiveEventsImmediately();
        verifyParity();
    }

    TEST_F(TestRender, CanRenderReactively)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;

        Nui::Observed<std::string> str{"test"};
        Nui::Observed<int> number{0};

        const auto ui = div{}(
            observe(str, number),
            // This function is recalled and regenerates its respective elements,
            // when 'str' or 'number' changes.
            [&str, &number]() {
                const auto result = *str + std::to_string(*number);
                return span{}(result);
            });

        render(ui);

        EXPECT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["textContent"].as<std::string>(), "test0");

        str = "changed";
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["textContent"].as<std::string>(), "changed0");

        number = 1;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["textContent"].as<std::string>(), "changed1");
    }

    TEST_F(TestRender, CanNestElementsDeep)
    {
        using Nui::Elements::div;

        render(
            div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(
                div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(
                    div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}(div{}())))))))))))))))))))))))))))))))))))))))))));
    }

    TEST_F(TestRender, StableElementIsNotRerendered)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;
        using Nui::Elements::button;
        using namespace Nui::Attributes;

        Nui::Observed<bool> toggle{true};
        StableElement stable;

        // clang-format off
        render(div{}(
            observe(toggle),
            [&toggle, &stable]() -> Nui::ElementRenderer{
                if (!*toggle)
                    return nil();
                else
                {
                    static std::string once = "once";
                    static std::string onceClass = "onceClass";
                    const auto s = stabilize(
                        stable,
                        span{id = once}(button{class_ = onceClass}())
                    );
                    once = "X";
                    onceClass = "Y";
                    return s;
                }
            }
        ));
        // clang-format on

        ASSERT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["tagName"].as<std::string>(), "span");
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["attributes"]["id"].as<std::string>(), "once");
        EXPECT_EQ(
            Nui::val::global("document")["body"]["children"][0]["children"][0]["tagName"].as<std::string>(), "button");
        EXPECT_EQ(
            Nui::val::global("document")["body"]["children"][0]["children"][0]["attributes"]["class"].as<std::string>(),
            "onceClass");

        toggle = false;
        globalEventContext.executeActiveEventsImmediately();

        toggle = true;
        globalEventContext.executeActiveEventsImmediately();

        // once, not X
        ASSERT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["tagName"].as<std::string>(), "span");
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["attributes"]["id"].as<std::string>(), "once");
        EXPECT_EQ(
            Nui::val::global("document")["body"]["children"][0]["children"][0]["attributes"]["class"].as<std::string>(),
            "onceClass");
    }

    TEST_F(TestRender, StableElementCanHaveObservedAttributes)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;
        using namespace Nui::Attributes;

        Nui::Observed<bool> toggle{true};
        StableElement stable;
        Nui::Observed<std::string> spanId{"dynamic"};

        // clang-format off
        render(div{}(
            observe(toggle),
            [&toggle, &stable, &spanId]() -> Nui::ElementRenderer{
                if (!*toggle)
                    return nil();
                else
                {
                    return stabilize(
                        stable,
                        span{id = spanId}()
                    );
                }
            }
        ));
        // clang-format on

        ASSERT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["tagName"].as<std::string>(), "span");
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["attributes"]["id"].as<std::string>(), "dynamic");

        spanId = "changed";
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["attributes"]["id"].as<std::string>(), "changed");

        toggle = false;
        globalEventContext.executeActiveEventsImmediately();

        spanId = "changed again";
        globalEventContext.executeActiveEventsImmediately();

        toggle = true;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(
            Nui::val::global("document")["body"]["children"][0]["attributes"]["id"].as<std::string>(), "changed again");
    }

    TEST_F(TestRender, StableFragmentCreatesPhantomDiv)
    {
        using Nui::Elements::div;
        using Nui::Elements::a;
        using Nui::Elements::span;
        using Nui::Elements::fragment;
        using namespace Nui::Attributes;

        Nui::Observed<bool> toggle{true};
        StableElement stable;

        // clang-format off
        render(div{}(
            observe(toggle),
            [&toggle, &stable]() -> Nui::ElementRenderer{
                if (!*toggle)
                    return nil();
                else
                {
                    return stabilize(
                        stable,
                        // fragment is ignored and forms a div, because StableElements can only be one element
                        fragment(a{}(), span{}())
                    );
                }
            }
        ));
        // clang-format on

        ASSERT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["tagName"].as<std::string>(), "div");
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["children"][0]["tagName"].as<std::string>(), "a");
        EXPECT_EQ(
            Nui::val::global("document")["body"]["children"][0]["children"][1]["tagName"].as<std::string>(), "span");
    }

    TEST_F(TestRender, StableNilBecomesDiv)
    {
        using Nui::Elements::div;
        using Nui::nil;
        using namespace Nui::Attributes;

        Nui::Observed<bool> toggle{true};
        StableElement stable;

        // Does not make much sense, but is not causing any issues:
        // Becomes a div, because its not possible to have a stable nil.
        render(div{}(stabilize(stable, nil())));

        ASSERT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["tagName"].as<std::string>(), "div");
    }

    TEST_F(TestRender, CanResetStableElement)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;
        using Nui::Elements::button;
        using namespace Nui::Attributes;

        Nui::Observed<bool> toggle{true};
        StableElement stable;

        std::string once = "once";
        std::string onceClass = "onceClass";

        // clang-format off
        render(div{}(
            observe(toggle),
            [&toggle, &stable, &once, &onceClass]() -> Nui::ElementRenderer{
                if (!*toggle)
                    return nil();
                else
                {
                    const auto s = stabilize(
                        stable,
                        span{id = once}(button{class_ = onceClass}())
                    );
                    once = "X";
                    onceClass = "Y";
                    return s;
                }
            }
        ));
        // clang-format on

        ASSERT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["tagName"].as<std::string>(), "span");
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["attributes"]["id"].as<std::string>(), "once");
        EXPECT_EQ(
            Nui::val::global("document")["body"]["children"][0]["children"][0]["tagName"].as<std::string>(), "button");
        EXPECT_EQ(
            Nui::val::global("document")["body"]["children"][0]["children"][0]["attributes"]["class"].as<std::string>(),
            "onceClass");

        toggle = false;
        globalEventContext.executeActiveEventsImmediately();

        stable.reset();
        ASSERT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 0);

        toggle = true;
        globalEventContext.executeActiveEventsImmediately();

        ASSERT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["tagName"].as<std::string>(), "span");
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["attributes"]["id"].as<std::string>(), "X");
        EXPECT_EQ(
            Nui::val::global("document")["body"]["children"][0]["children"][0]["attributes"]["class"].as<std::string>(),
            "Y");
    }

    TEST_F(TestRender, FragmentPlacesItselfInParent)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;
        using Nui::Elements::fragment;

        const auto fragmentFunction = []() -> Nui::ElementRenderer {
            return fragment(span{}(), div{}());
        };

        render(div{}(fragmentFunction));

        ASSERT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 2);

        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["tagName"].as<std::string>(), "span");
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][1]["tagName"].as<std::string>(), "div");
    }

    TEST_F(TestRender, CanRenderPlainText)
    {
        using namespace Nui::Elements;

        render(div{}(text{"Hello World"}()));

        ASSERT_EQ(Nui::val::global("document")["body"]["childNodes"]["length"].as<long long>(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][0]["nodeValue"].as<std::string>(), "Hello World");
    }

    TEST_F(TestRender, PlainTextCanBeUpdated)
    {
        using namespace Nui::Elements;

        Nui::Observed<std::string> textContent{"Hello World"};

        render(div{}(text{textContent}()));

        ASSERT_EQ(Nui::val::global("document")["body"]["childNodes"]["length"].as<long long>(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][0]["nodeValue"].as<std::string>(), "Hello World");

        textContent = "Changed";
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][0]["nodeValue"].as<std::string>(), "Changed");
    }

    TEST_F(TestRender, PainTextDoesNotChangeWithoutExecutingEvents)
    {
        using namespace Nui::Elements;

        Nui::Observed<std::string> textContent{"Hello World"};

        render(div{}(text{textContent}()));

        ASSERT_EQ(Nui::val::global("document")["body"]["childNodes"]["length"].as<long long>(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][0]["nodeValue"].as<std::string>(), "Hello World");

        textContent = "Changed";

        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][0]["nodeValue"].as<std::string>(), "Hello World");
    }

    TEST_F(TestRender, PlainTextCanAppearAnywhereBetweenRegularElements)
    {
        using namespace Nui::Elements;

        render(div{}(span{}(), text{"Hello World"}(), div{}()));

        ASSERT_EQ(Nui::val::global("document")["body"]["childNodes"]["length"].as<long long>(), 3);
        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][0]["tagName"].as<std::string>(), "span");
        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][1]["nodeValue"].as<std::string>(), "Hello World");
        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][2]["tagName"].as<std::string>(), "div");
    }

    TEST_F(TestRender, PlainTextCanBeChangedAlongsideRegularElements)
    {
        using namespace Nui::Elements;

        Nui::Observed<std::string> textContent{"Hello World"};

        render(div{}(span{}(), text{textContent}(), div{}()));

        ASSERT_EQ(Nui::val::global("document")["body"]["childNodes"]["length"].as<long long>(), 3);
        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][0]["tagName"].as<std::string>(), "span");
        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][1]["nodeValue"].as<std::string>(), "Hello World");
        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][2]["tagName"].as<std::string>(), "div");

        textContent = "Changed";
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][1]["nodeValue"].as<std::string>(), "Changed");
    }

    TEST_F(TestRender, PlainTextCanBeChangedAlongsideRegularElementsAndStableElements)
    {
        using namespace Nui::Elements;

        Nui::Observed<std::string> textContent{"Hello World"};
        StableElement stable;

        render(div{}(span{}(), stabilize(stable, text{textContent}()), div{}()));

        ASSERT_EQ(Nui::val::global("document")["body"]["childNodes"]["length"].as<long long>(), 3);
        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][0]["tagName"].as<std::string>(), "span");
        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][1]["nodeValue"].as<std::string>(), "Hello World");
        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][2]["tagName"].as<std::string>(), "div");

        textContent = "Changed";
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][1]["nodeValue"].as<std::string>(), "Changed");
    }

    TEST_F(TestRender, PlainTextCanBeInsideFragment)
    {
        using namespace Nui::Elements;

        render(div{}(fragment(text{"Hello World"}())));

        ASSERT_EQ(Nui::val::global("document")["body"]["childNodes"]["length"].as<long long>(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][0]["nodeValue"].as<std::string>(), "Hello World");
    }

    TEST_F(TestRender, PlainTextCanBeUpdatedInsideFragment)
    {
        using namespace Nui::Elements;

        Nui::Observed<std::string> textContent{"Hello World"};

        render(div{}(fragment(text{textContent}())));

        ASSERT_EQ(Nui::val::global("document")["body"]["childNodes"]["length"].as<long long>(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][0]["nodeValue"].as<std::string>(), "Hello World");

        textContent = "Changed";
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][0]["nodeValue"].as<std::string>(), "Changed");
    }

    TEST_F(TestRender, PlainTextCanBeUpdatedAlongsideOtherElementsInsideFragment)
    {
        using namespace Nui::Elements;

        Nui::Observed<std::string> textContent{"Hello World"};

        render(div{}(fragment(span{}(), text{textContent}(), div{}())));

        ASSERT_EQ(Nui::val::global("document")["body"]["childNodes"]["length"].as<long long>(), 3);
        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][0]["tagName"].as<std::string>(), "span");
        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][1]["nodeValue"].as<std::string>(), "Hello World");
        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][2]["tagName"].as<std::string>(), "div");

        textContent = "Changed";
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(Nui::val::global("document")["body"]["childNodes"][1]["nodeValue"].as<std::string>(), "Changed");
    }

    TEST_F(TestRender, CanRenderSvgElement)
    {
        using namespace Nui::Elements;
        namespace se = Nui::Elements::Svg;
        namespace sa = Nui::Attributes::Svg;

        render(body{}(se::svg{}()));

        ASSERT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["tagName"].as<std::string>(), "svg");
    }

    TEST_F(TestRender, RenderedSvgNamespaceIsSetCorrectly)
    {
        using namespace Nui::Elements;
        namespace se = Nui::Elements::Svg;
        namespace sa = Nui::Attributes::Svg;

        render(body{}(se::svg{}()));

        ASSERT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 1);
        EXPECT_EQ(
            Nui::val::global("document")["body"]["children"][0].as<Nui::val>()["namespaceURI"].as<std::string>(),
            "http://www.w3.org/2000/svg");
    }

    TEST_F(TestRender, SvgElementChildIsAppended)
    {
        using namespace Nui::Elements;
        namespace se = Nui::Elements::Svg;
        namespace sa = Nui::Attributes::Svg;

        render(body{}(se::svg{}(se::circle{}())));

        ASSERT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 1);
        ASSERT_EQ(Nui::val::global("document")["body"]["children"][0]["children"]["length"].as<long long>(), 1);
        EXPECT_EQ(
            Nui::val::global("document")["body"]["children"][0]["children"][0]["tagName"].as<std::string>(), "circle");
    }

    TEST_F(TestRender, SvgElementAttributeIsSet)
    {
        using namespace Nui::Elements;
        namespace se = Nui::Elements::Svg;
        namespace sa = Nui::Attributes::Svg;

        render(body{}(se::svg{}(se::circle{sa::cx = 10}())));

        ASSERT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 1);
        ASSERT_EQ(Nui::val::global("document")["body"]["children"][0]["children"]["length"].as<long long>(), 1);
        EXPECT_EQ(
            Nui::val::global("document")["body"]["children"][0]["children"][0]["attributes"]["cx"].as<long long>(), 10);
    }

    TEST_F(TestRender, CanUseUnconditionalRendererFunction)
    {
        using namespace Nui::Elements;
        using namespace Nui::Attributes;
        using div = Nui::Elements::div;

        render(body{id = "body"}([]() -> Nui::ElementRenderer {
            return div{
                id = "inner",
            }();
        }));

        EXPECT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["attributes"]["id"].as<std::string>(), "inner");
    }

    TEST_F(TestRender, AttributesArePresentOnRangeChildWithRendererFunctionChildren)
    {
        using namespace Nui::Elements;
        using namespace Nui::Attributes;
        using div = Nui::Elements::div;
        using span = Nui::Elements::span;

        Nui::Observed<std::vector<std::string>> range{std::vector<std::string>{"A", "B", "C", "D"}};

        render(
            body{
                class_ = "range-parent",
            }(range.map([](long long, auto const& element) {
                return div{
                    class_ = "range-child",
                    id = element,
                }([]() -> Nui::ElementRenderer {
                    return span{
                        class_ = "range-child-child",
                    }();
                });
            })));

        auto children = Nui::val::global("document")["body"]["children"].as<Nui::Tests::Engine::Array>();
        ASSERT_EQ(children.size(), range.value().size());

        for (size_t i = 0; i < children.size(); ++i)
        {
            auto& child = children[i];
            std::string expectedId = range.value()[i];
            std::string expectedClass = "range-child";

            EXPECT_EQ(child["attributes"]["id"].as<std::string>(), expectedId);
            EXPECT_EQ(child["attributes"]["class"].as<std::string>(), expectedClass);
        }
    }

    TEST_F(TestRender, CanUseSharedObservedForObserve)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        Nui::val nested;
        auto toggle = std::make_shared<Observed<bool>>(true);

        render(body{}(observe(toggle), [&toggle, &nested]() {
            if (*toggle)
            {
                return div{reference = nested}("Hello");
            }
            else
            {
                return div{reference = nested}("Goodbye");
            }
        }));

        EXPECT_EQ(nested["textContent"].as<std::string>(), "Hello");

        *toggle = false;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(nested["textContent"].as<std::string>(), "Goodbye");
    }

    TEST_F(TestRender, CanUseWeakObservedForObserve)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        Nui::val nested;
        auto toggle = std::make_shared<Observed<bool>>(true);
        auto weak = std::weak_ptr<Observed<bool>>{toggle};

        render(body{}(observe(weak), [&toggle, &nested]() {
            if (*toggle)
            {
                return div{reference = nested}("Hello");
            }
            else
            {
                return div{reference = nested}("Goodbye");
            }
        }));

        EXPECT_EQ(nested["textContent"].as<std::string>(), "Hello");

        *toggle = false;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(nested["textContent"].as<std::string>(), "Goodbye");
    }

    TEST_F(TestRender, SharedObservedMayExpire)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        Nui::val nested;
        auto toggle = std::make_shared<Observed<bool>>(true);

        render(body{}(observe(toggle), [&toggle, &nested]() {
            if (*toggle)
            {
                return div{reference = nested}("Hello");
            }
            else
            {
                return div{reference = nested}("Goodbye");
            }
        }));

        EXPECT_EQ(nested["textContent"].as<std::string>(), "Hello");

        *toggle = false;
        toggle.reset();
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(nested["textContent"].as<std::string>(), "Hello");
    }

    TEST_F(TestRender, CanMixSharedWeakAndRegularObserved)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        Nui::val nested;
        Observed<bool> bla{true};
        auto toggle = std::make_shared<Observed<bool>>(true);
        auto weak = std::weak_ptr<Observed<bool>>{toggle};

        render(body{}(observe(toggle, weak, bla), [&toggle, &nested]() {
            if (*toggle)
            {
                return div{reference = nested}("Hello");
            }
            else
            {
                return div{reference = nested}("Goodbye");
            }
        }));

        EXPECT_EQ(nested["textContent"].as<std::string>(), "Hello");

        *toggle = false;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(nested["textContent"].as<std::string>(), "Goodbye");
    }

    TEST_F(TestRender, CanUseLvalueLambdaForGenerate)
    {
        using Nui::Elements::body;

        auto lambda = [this]() -> std::string {
            (void)this;
            return "Hello";
        };
        Observed<bool> bla{true};

        render(body{}(observe(bla).generate(lambda)));
    }

    TEST_F(TestRender, CanUseMutableLambdaForGenerate)
    {
        using Nui::Elements::body;

        auto lambda = [this]() mutable -> std::string {
            (void)this;
            return "Hello";
        };
        Observed<bool> bla{true};

        render(body{}(observe(bla).generate(lambda)));
    }

    TEST_F(TestRender, GenerateLambdaCanTakeObservedValuesAsArgument)
    {
        using Nui::Elements::body;

        auto lambda = [](bool arg) -> std::string {
            return arg ? "Hello" : "Bye";
        };
        Observed<bool> bla{true};

        render(body{}(observe(bla).generate(lambda)));

        EXPECT_EQ(Nui::val::global("document")["body"]["textContent"].as<std::string>(), "Hello");
    }

    TEST_F(TestRender, GenerateMutableLambdaCanTakeObservedValuesAsArgument)
    {
        using Nui::Elements::body;

        auto lambda = [](bool arg) mutable -> std::string {
            return arg ? "Hello" : "Bye";
        };
        Observed<bool> bla{true};

        render(body{}(observe(bla).generate(lambda)));

        EXPECT_EQ(Nui::val::global("document")["body"]["textContent"].as<std::string>(), "Hello");
    }

    TEST_F(TestRender, SharedObservedArePossibleToUseWithGenerate)
    {
        using Nui::Elements::body;

        auto lambda = [](bool arg) mutable -> std::string {
            return arg ? "Hello" : "Bye";
        };
        std::shared_ptr<Observed<bool>> bla = std::make_shared<Observed<bool>>(true);

        render(body{}(observe(bla), lambda));

        EXPECT_EQ(Nui::val::global("document")["body"]["textContent"].as<std::string>(), "Hello");
    }

    TEST_F(TestRender, WeakObservedArePossibleToUseWithGenerate)
    {
        using Nui::Elements::body;

        auto lambda = [](bool arg) mutable -> std::string {
            return arg ? "Hello" : "Bye";
        };
        std::shared_ptr<Observed<bool>> bla = std::make_shared<Observed<bool>>(true);
        std::weak_ptr<Observed<bool>> weakBla = bla;

        render(body{}(observe(weakBla), lambda));

        EXPECT_EQ(Nui::val::global("document")["body"]["textContent"].as<std::string>(), "Hello");
    }

    TEST_F(TestRender, SharedObservedArePossibleToUseWithGenerate2)
    {
        using Nui::Elements::body;

        auto lambda = [](bool arg) mutable -> std::string {
            return arg ? "Hello" : "Bye";
        };
        std::shared_ptr<Observed<bool>> bla = std::make_shared<Observed<bool>>(true);

        render(body{}(observe(bla).generate(lambda)));

        EXPECT_EQ(Nui::val::global("document")["body"]["textContent"].as<std::string>(), "Hello");
    }

    TEST_F(TestRender, WeakObservedArePossibleToUseWithGenerate2)
    {
        using Nui::Elements::body;

        auto lambda = [](bool arg) mutable -> std::string {
            return arg ? "Hello" : "Bye";
        };
        std::shared_ptr<Observed<bool>> bla = std::make_shared<Observed<bool>>(true);
        std::weak_ptr<Observed<bool>> weakBla = bla;

        render(body{}(observe(weakBla).generate(lambda)));

        EXPECT_EQ(Nui::val::global("document")["body"]["textContent"].as<std::string>(), "Hello");
    }

    TEST_F(TestRender, RemovedReactiveElementIsReleasedWhenItsEventIsCleanedUp)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;

        Observed<std::string> text{"Hello"};
        auto token = std::make_shared<int>(0);
        auto weakToken = std::weak_ptr{token};

        render(div{}(span{}(observe(text), [&text, token = std::move(token)]() -> std::string {
            return text.value();
        })));
        ASSERT_FALSE(weakToken.expired());

        render(div{}());
        globalEventContext.cleanInvalidEvents();

        EXPECT_TRUE(weakToken.expired());
    }

    TEST_F(TestRender, OnlyTheOutermostNodeOfARemovedElementIsRemoved)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;
        using namespace Nui::Attributes;

        Observed<bool> isShown{true};
        Nui::val outer;
        Nui::val inner;
        int outerRemovals = 0;
        int innerRemovals = 0;

        render(div{}(observe(isShown), [&](bool shown) -> Nui::ElementRenderer {
            if (!shown)
                return nil();
            return div{reference = outer}(div{}(span{reference = inner}()));
        }));
        countRemovals(outer, outerRemovals);
        countRemovals(inner, innerRemovals);

        isShown = false;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(outerRemovals, 1);
        EXPECT_EQ(innerRemovals, 0);
        EXPECT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 0);
    }

    TEST_F(TestRender, ChildrenOfAReplacedElementAreNotRemovedOneByOne)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;
        using namespace Nui::Attributes;

        Observed<std::vector<std::string>> rows{std::vector<std::string>{"a", "b"}};
        Nui::val cell;
        int removals = 0;

        render(div{}(range(rows), [&cell](long long, std::string const& row) -> Nui::ElementRenderer {
            return div{id = row}(span{reference = cell}());
        }));
        countRemovals(cell, removals);

        rows[1] = "c";
        globalEventContext.executeActiveEventsImmediately();

        const auto body = Nui::val::global("document")["body"];
        EXPECT_EQ(removals, 0);
        ASSERT_EQ(body["children"]["length"].as<long long>(), 2);
        EXPECT_EQ(body["children"][1]["attributes"]["id"].as<std::string>(), "c");
        EXPECT_EQ(body["children"][1]["children"]["length"].as<long long>(), 1);
    }

    TEST_F(TestRender, ElementIsDestroyedAfterItsNodeWasRemoved)
    {
        using Nui::Elements::div;
        using Nui::Elements::input;
        using namespace Nui::Attributes;

        Observed<int> tick{0};
        StableElement stable;
        Nui::val node;
        auto component = std::make_shared<int>(0);
        const std::weak_ptr<int> weakComponent = component;
        bool wasAlive = false;

        render(
            div{}(stabilize(
                stable,
                div{reference = node}(observe(tick), [component = std::move(component)]() -> Nui::ElementRenderer {
                    return input{}();
                }))));
        ASSERT_FALSE(weakComponent.expired());
        node.set("remove", Function{[&, remove = node["remove"]]() mutable -> Nui::val {
                     wasAlive = !weakComponent.expired();
                     return remove();
                 }});

        stable.destroy();

        EXPECT_TRUE(wasAlive);
        EXPECT_TRUE(weakComponent.expired());
    }

    TEST_F(TestRender, ReplacedElementIsDestroyedAfterItsNodeWasReplaced)
    {
        using Nui::Elements::div;
        using Nui::Elements::input;
        using namespace Nui::Attributes;

        Observed<int> tick{0};
        Nui::val node;
        auto component = std::make_shared<int>(0);
        const std::weak_ptr<int> weakComponent = component;
        bool wasAlive = false;

        render(div{reference = node}(observe(tick), [component = std::move(component)]() -> Nui::ElementRenderer {
            return input{}();
        }));
        ASSERT_FALSE(weakComponent.expired());
        node.set("replaceWith", Function{[&, replaceWith = node["replaceWith"]](Nui::val other) mutable -> Nui::val {
                     wasAlive = !weakComponent.expired();
                     return replaceWith(other);
                 }});

        render(div{}());

        EXPECT_TRUE(wasAlive);
        EXPECT_TRUE(weakComponent.expired());
    }

    TEST_F(TestRender, RowThatReplacedAStableElementIsRemoved)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;
        using namespace Nui::Attributes;

        Observed<std::vector<std::string>> rows{std::vector<std::string>{"a", "stable"}};
        StableElement stable;

        render(div{}(range(rows), [&stable](long long, std::string const& row) -> Nui::ElementRenderer {
            if (row == "stable")
                return stabilize(stable, div{}());
            return div{id = row}(span{}());
        }));

        rows[1] = "b";
        globalEventContext.executeActiveEventsImmediately();
        const auto body = Nui::val::global("document")["body"];
        ASSERT_EQ(body["children"]["length"].as<long long>(), 2);
        ASSERT_EQ(body["children"][1]["attributes"]["id"].as<std::string>(), "b");

        rows.clear();
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(body["children"]["length"].as<long long>(), 0);
    }

    TEST_F(TestRender, ClearingAListDoesNotRemoveItsRowsOneByOne)
    {
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Observed<std::vector<std::string>> rows{std::vector<std::string>{"a", "b", "c", "d", "e"}};
        Nui::val lastRow;
        int removals = 0;

        render(div{}(range(rows), [&lastRow](long long, std::string const& row) -> Nui::ElementRenderer {
            return div{id = row, reference = lastRow}();
        }));
        countRemovals(lastRow, removals);

        rows.clear();
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(removals, 0);
        EXPECT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 0);

        rows = std::vector<std::string>{"f", "g"};
        globalEventContext.executeActiveEventsImmediately();

        ASSERT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 2);
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][1]["attributes"]["id"].as<std::string>(), "g");
    }

    TEST_F(TestRender, ErasingAllRowsDoesNotRemoveThemOneByOne)
    {
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Observed<std::vector<std::string>> rows;
        Nui::val lastRow;
        render(div{}(range(rows), [&lastRow](long long, std::string const& row) -> Nui::ElementRenderer {
            return div{id = row, reference = lastRow}();
        }));

        const auto removalsWhen = [&](auto const& eraseAll) {
            int removals = 0;
            rows = std::vector<std::string>{"a", "b", "c", "d", "e"};
            globalEventContext.executeActiveEventsImmediately();
            countRemovals(lastRow, removals);

            eraseAll();
            globalEventContext.executeActiveEventsImmediately();
            EXPECT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 0);
            return removals;
        };

        EXPECT_EQ(
            removalsWhen([&rows]() {
                rows.erase(rows.begin(), rows.end());
            }),
            0);
        EXPECT_EQ(
            removalsWhen([&rows]() {
                rows.resize(0);
            }),
            0);
        EXPECT_EQ(
            removalsWhen([&rows]() {
                while (!rows.empty())
                    rows.pop_back();
            }),
            0);
    }

    TEST_F(TestRender, ErasingAllRowsKeepsTheElementsAroundThem)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;
        using namespace Nui::Attributes;

        Observed<std::vector<std::string>> rows{std::vector<std::string>{"a", "b", "c", "d", "e"}};
        std::vector<Nui::val> around;
        render(
            div{}(
                range(rows)
                    .before(span{id = "before", reference = accumulateReferences(around)}())
                    .after(span{id = "after", reference = accumulateReferences(around)}()),
                [](long long, std::string const& row) -> Nui::ElementRenderer {
                    return div{id = row}();
                }));

        rows.erase(rows.begin(), rows.end());
        globalEventContext.executeActiveEventsImmediately();

        auto children = Nui::val::global("document")["body"]["children"];
        ASSERT_EQ(children["length"].as<long long>(), 2);
        EXPECT_EQ(children[0]["attributes"]["id"].as<std::string>(), "before");
        EXPECT_EQ(children[1]["attributes"]["id"].as<std::string>(), "after");
        // Not rendered again.
        EXPECT_EQ(around.size(), 2);
    }

    TEST_F(TestRender, StableElementLeavesThePageWhileSomethingElseIsRendered)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;
        using namespace Nui::Attributes;

        Observed<int> shown{0};
        StableElement stable;
        int rendered = 0;

        render(div{}(observe(shown), [&](int what) -> Nui::ElementRenderer {
            if (what == 0)
                return stabilize(stable, [&rendered](Dom::Element& parent, Renderer const& gen) {
                    ++rendered;
                    return div{id = "stable"}()(parent, gen);
                });
            if (what == 1)
                return span{id = "other"}();
            return nil();
        }));
        const auto show = [&shown](int what) {
            shown = what;
            globalEventContext.executeActiveEventsImmediately();
        };
        ASSERT_EQ(shownIds(), (std::vector<std::string>{"stable"}));
        // What a library would do with its element.
        Nui::val::global("document")["body"]["children"][0].set("usedByLibrary", true);

        for (int i = 0; i != 3; ++i)
        {
            show(1);
            EXPECT_EQ(shownIds(), (std::vector<std::string>{"other"}));
            show(2);
            EXPECT_EQ(shownIds(), (std::vector<std::string>{}));
            show(0);
            ASSERT_EQ(shownIds(), (std::vector<std::string>{"stable"}));
            EXPECT_TRUE(Nui::val::global("document")["body"]["children"][0].hasOwnProperty("usedByLibrary"));
        }
        EXPECT_EQ(rendered, 1);
    }

    TEST_F(TestRender, StableElementIsStillShownWhenItsParentIsRenderedAgain)
    {
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Observed<int> tick{0};
        StableElement stable;
        int rendered = 0;

        render(div{}(observe(tick), [&]() -> Nui::ElementRenderer {
            return div{id = "parent"}(stabilize(stable, [&rendered](Dom::Element& parent, Renderer const& gen) {
                ++rendered;
                return div{id = "stable"}()(parent, gen);
            }));
        }));

        for (int i = 0; i != 3; ++i)
        {
            ASSERT_EQ(shownIds(), (std::vector<std::string>{"parent"}));
            EXPECT_EQ(
                shownIds(Nui::val::global("document")["body"]["children"][0]), (std::vector<std::string>{"stable"}));
            tick.modify();
            globalEventContext.executeActiveEventsImmediately();
        }
        EXPECT_EQ(rendered, 1);
    }

    TEST_F(TestRender, StableElementIsNotTakenOutWhenItIsRenderedAgainInTheSamePlace)
    {
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        int removals = 0;
        Observed<int> tick{0};
        // With many children all nodes are removed at once.
        Observed<std::vector<int>> rows{std::vector<int>{1, 2, 3, 4, 5, 6, 7}};
        StableElement stable;
        StableElement stableRow;
        Nui::val node;
        Nui::val rowNode;

        render(
            div{}(
                div{}(
                    observe(tick),
                    [&]() -> Nui::ElementRenderer {
                        return stabilize(stable, div{id = "stable", reference = node}());
                    }),
                div{}(range(rows), [&](long long i, int) -> Nui::ElementRenderer {
                    if (i == 0)
                        return stabilize(stableRow, div{id = "row", reference = rowNode}());
                    return Nui::Elements::span{}();
                })));
        const auto body = Nui::val::global("document")["body"];
        countRemovals(node, removals);
        countRemovals(rowNode, removals);
        for (auto const& parent : {body["children"][0], body["children"][1]})
        {
            parent.set(
                "removeChild", Function{[&removals, removeChild = parent["removeChild"]](Nui::val child) mutable {
                    // Placeholders come and go.
                    if (child.hasOwnProperty("attributes"))
                        ++removals;
                    return removeChild(child);
                }});
            parent.set(
                "replaceChildren",
                Function{[&removals, replaceChildren = parent["replaceChildren"]]() mutable -> Nui::val {
                    ++removals;
                    return replaceChildren();
                }});
        }

        tick.modify();
        globalEventContext.executeActiveEventsImmediately();
        rows[0] = 2;
        globalEventContext.executeActiveEventsImmediately();
        rows.modify();
        globalEventContext.executeActiveEventsImmediately();

        // Would take away its focus and scroll position.
        EXPECT_EQ(removals, 0);
        EXPECT_EQ(body["children"][0]["childNodes"]["length"].as<long long>(), 1);
        EXPECT_EQ(body["children"][1]["childNodes"]["length"].as<long long>(), 7);
        EXPECT_EQ(shownIds(body["children"][0]), (std::vector<std::string>{"stable"}));
        EXPECT_EQ(shownIds(body["children"][1]), (std::vector<std::string>{"row"}));

        // The page has to go before the stable elements.
        render(div{}());
    }

    TEST_F(TestRender, StableRowsFollowTheList)
    {
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        std::map<std::string, StableElement> stables;
        std::map<std::string, int> rendered;
        Observed<std::vector<std::string>> rows{std::vector<std::string>{"a", "B", "c", "D", "e", "f", "g"}};

        render(
            div{}(
                range(rows).before(div{id = "first"}()),
                [&](long long, std::string const& row) -> Nui::ElementRenderer {
                    if (std::isupper(static_cast<unsigned char>(row[0])))
                        return stabilize(stables[row], [&rendered, row](Dom::Element& parent, Renderer const& gen) {
                            ++rendered[row];
                            return div{id = row}()(parent, gen);
                        });
                    return div{id = row}();
                }));
        const auto expectRows = [&rows]() {
            globalEventContext.executeActiveEventsImmediately();
            std::vector<std::string> expected{"first"};
            expected.insert(expected.end(), rows.value().begin(), rows.value().end());
            EXPECT_EQ(shownIds(), expected);
        };
        expectRows();

        rows.modify();
        expectRows();
        // Two stable elements trade places.
        rows[1] = "D";
        rows[3] = "B";
        expectRows();
        rows.swap(1, 3);
        expectRows();
        rows.move(3, 0);
        expectRows();
        rows.move(0, 3);
        expectRows();
        rows.swap(1, 3);
        expectRows();
        rows[1] = "x";
        expectRows();
        rows[0] = "D";
        expectRows();
        rows.erase(rows.begin() + 3);
        expectRows();
        rows.insert(rows.begin() + 2, "B");
        expectRows();
        // The element of the last row is made anew while the old one is still shown there.
        rows = std::vector<std::string>{"D", "b", "c", "B"};
        expectRows();
        stables["B"].reset();
        rows[0] = "B";
        rows[3] = "D";
        expectRows();
        rows.push_back("h");
        rows.erase(rows.begin());
        expectRows();
        rows = std::vector<std::string>{"D", "y", "B"};
        expectRows();
        rows.clear();
        expectRows();
        rows = std::vector<std::string>{"z", "B", "D"};
        expectRows();
        // Once more after the reset.
        EXPECT_EQ(rendered["B"], 2);
        EXPECT_EQ(rendered["D"], 1);
    }

    TEST_F(TestRender, StableElementIsStillShownWhenTheOneAroundItIsReset)
    {
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Observed<int> tick{0};
        StableElement outer;
        StableElement inner;
        int rendered = 0;

        render(div{}(observe(tick), [&]() -> Nui::ElementRenderer {
            return stabilize(outer, stabilize(inner, [&rendered](Dom::Element& parent, Renderer const& gen) {
                                 ++rendered;
                                 return div{id = "inner"}()(parent, gen);
                             }));
        }));

        outer.reset();
        tick.modify();
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(shownIds(), (std::vector<std::string>{"inner"}));
        EXPECT_EQ(rendered, 1);
    }

    TEST_F(TestRender, CopiesOfAStableElementShowTheSameElement)
    {
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        struct Tab
        {
            std::string name;
            StableElement stable{};
        };
        Observed<std::vector<Tab>> tabs{std::vector<Tab>{{"a"}, {"b"}}};
        int rendered = 0;

        render(div{}(range(tabs), [&rendered](long long, auto& tab) -> Nui::ElementRenderer {
            return stabilize(tab.stable, [&rendered, name = tab.name](Dom::Element& parent, Renderer const& gen) {
                ++rendered;
                return div{id = name}()(parent, gen);
            });
        }));
        ASSERT_EQ(shownIds(), (std::vector<std::string>{"a", "b"}));

        // The list is changed in a copy, while the page is rendered again.
        auto changed = tabs.value();
        tabs.modify();
        globalEventContext.executeActiveEventsImmediately();
        changed.push_back({"c"});
        tabs = std::move(changed);
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(shownIds(), (std::vector<std::string>{"a", "b", "c"}));
        EXPECT_EQ(rendered, 3);

        // Rows that are copied to add another one.
        auto second = tabs.value()[0];
        second.name = "second";
        second.stable.reset();
        auto third = tabs.value()[0];
        third.name = "third";
        third.stable.destroy();
        EXPECT_EQ(shownIds(), (std::vector<std::string>{"a", "b", "c"}));
        tabs.push_back(std::move(second));
        tabs.push_back(std::move(third));
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(shownIds(), (std::vector<std::string>{"a", "b", "c", "second", "third"}));
        EXPECT_EQ(rendered, 5);

        render(div{}());
    }

    TEST_F(TestRender, StableElementsInsideOfRowsFollowTheList)
    {
        using Nui::Elements::div;
        using Nui::Elements::fragment;
        using namespace Nui::Attributes;

        std::map<int, StableElement> stables;
        StableElement inFragment;
        Observed<std::list<int>> rows{std::list<int>{1, 2, 3, 4, 5, 6, 7}};
        int rendered = 0;
        const auto stable = [&rendered](StableElement& handle, std::string name) {
            return stabilize(handle, [&rendered, name = std::move(name)](Dom::Element& parent, Renderer const& gen) {
                ++rendered;
                return div{id = name}()(parent, gen);
            });
        };

        render(
            div{}(
                div{}(
                    range(rows),
                    [&](long long, int row) -> Nui::ElementRenderer {
                        return div{id = "row"}(
                            div{id = "before"}(), stable(stables[row], std::to_string(row)), div{id = "after"}());
                    }),
                div{}(
                    div{id = "first"}(),
                    fragment(
                        observe(rows),
                        [&]() -> Nui::ElementRenderer {
                            return stable(inFragment, "fragment");
                        }),
                    div{id = "last"}())));
        const auto body = Nui::val::global("document")["body"];
        const auto expectRows = [&]() {
            globalEventContext.executeActiveEventsImmediately();
            auto children = body["children"][0]["children"];
            ASSERT_EQ(children["length"].as<long long>(), static_cast<long long>(rows.value().size()));
            long long i = 0;
            for (int row : rows.value())
            {
                EXPECT_EQ(shownIds(children[i]), (std::vector<std::string>{"before", std::to_string(row), "after"}));
                ++i;
            }
            EXPECT_EQ(shownIds(body["children"][1]), (std::vector<std::string>{"first", "fragment", "last"}));
        };
        expectRows();
        rows.modify();
        expectRows();
        rows = std::list<int>{7, 1, 6, 2, 5};
        expectRows();
        rows.clear();
        expectRows();
        rows = std::list<int>{3, 7};
        expectRows();
        EXPECT_EQ(rendered, 8);

        render(div{}());
    }

    TEST_F(TestRender, StableElementCanBeResetAndDestroyedWhileItIsShown)
    {
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Observed<std::vector<int>> rows{std::vector<int>{1, 2, 3}};
        StableElement stable;
        int rendered = 0;

        render(div{}(range(rows), [&](long long, int row) -> Nui::ElementRenderer {
            if (row % 2 == 0)
                return stabilize(stable, [&rendered](Dom::Element& parent, Renderer const& gen) {
                    return div{id = "stable" + std::to_string(++rendered)}()(parent, gen);
                });
            return div{id = std::to_string(row)}();
        }));
        ASSERT_EQ(shownIds(), (std::vector<std::string>{"1", "stable1", "3"}));

        stable.reset();
        EXPECT_EQ(shownIds(), (std::vector<std::string>{"1", "stable1", "3"}));

        rows[1] = 4;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(shownIds(), (std::vector<std::string>{"1", "stable2", "3"}));

        stable.reset();
        rows.modify();
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(shownIds(), (std::vector<std::string>{"1", "stable3", "3"}));

        stable.destroy();
        EXPECT_EQ(shownIds(), (std::vector<std::string>{"1", "3"}));
        rows[1] = 6;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(shownIds(), (std::vector<std::string>{"1", "stable4", "3"}));
    }

    TEST_F(TestRender, StableElementStaysWhenItsSiblingsAreRenderedAgain)
    {
        using Nui::Elements::div;
        using Nui::Elements::span;
        using namespace Nui::Attributes;

        StableElement stable;
        Observed<std::vector<std::string>> rows{std::vector<std::string>{"a", "stable", "b", "c", "d", "e"}};

        render(div{}(range(rows), [&stable](long long, std::string const& row) -> Nui::ElementRenderer {
            if (row == "stable")
                return stabilize(stable, span{}());
            return div{id = row}();
        }));

        const auto countStable = []() {
            auto children = Nui::val::global("document")["body"]["children"];
            long long count = 0;
            for (long long i = 0, end = children["length"].as<long long>(); i != end; ++i)
                count += children[i]["tagName"].as<std::string>() == "span" ? 1 : 0;
            return count;
        };
        ASSERT_EQ(countStable(), 1);

        // The slot of the stable element only exists until the rows are rendered again.
        for (int i = 0; i != 3; ++i)
        {
            rows.modify();
            globalEventContext.executeActiveEventsImmediately();
            EXPECT_EQ(countStable(), 1);
            EXPECT_EQ(Nui::val::global("document")["body"]["children"]["length"].as<long long>(), 6);
        }
    }

    TEST_F(TestRender, RemovedReactiveFragmentIsReleasedWhenItsEventIsCleanedUp)
    {
        using Nui::Elements::div;
        using Nui::Elements::fragment;

        Observed<std::string> text{"Hello"};
        auto token = std::make_shared<int>(0);
        auto weakToken = std::weak_ptr{token};

        render(div{}(div{}(fragment(observe(text), [&text, token = std::move(token)]() {
            return div{}(text.value());
        }))));
        ASSERT_FALSE(weakToken.expired());

        render(div{}());
        globalEventContext.cleanInvalidEvents();

        EXPECT_TRUE(weakToken.expired());
    }
}