#pragma once

#include <gtest/gtest.h>

#include "common_test_fixture.hpp"
#include "engine/global_object.hpp"
#include "engine/document.hpp"
#include "engine/object.hpp"

#include <nui/frontend/elements.hpp>
#include <nui/frontend/attributes.hpp>

namespace Nui::Tests
{
    using namespace Engine;
    using namespace std::string_literals;

    class TestObserved : public CommonTestFixture
    {};

    TEST_F(TestObserved, ReferenceWrapperCanBeCopied)
    {
        Observed<std::vector<int>> observed{{1, 2, 3}};
        auto wrapper = observed[0];
        auto copy = wrapper;

        EXPECT_EQ(*copy, 1);
    }

    TEST_F(TestObserved, ReferenceWrapperCanBeMoved)
    {
        Observed<std::vector<int>> observed{{1, 2, 3}};
        auto wrapper = observed[0];
        auto moved = std::move(wrapper);

        EXPECT_EQ(*moved, 1);
    }

    TEST_F(TestObserved, ReferenceWrapperCanBeCopyAssigned)
    {
        Observed<std::vector<int>> observed{{1, 2, 3}};
        auto wrapper = observed[0];
        auto copy = observed[1];
        copy = wrapper;

        EXPECT_EQ(*copy, 1);
    }

    TEST_F(TestObserved, ReferenceWrapperCanBeMoveAssigned)
    {
        Observed<std::vector<int>> observed{{1, 2, 3}};
        auto wrapper = observed[0];
        auto copy = observed[1];
        copy = std::move(wrapper);

        EXPECT_EQ(*copy, 1);
    }

    TEST_F(TestObserved, RowCanBeAssignedFromAnotherRow)
    {
        Nui::val parent;
        Observed<std::vector<std::string>> container{{"A", "B", "C"}};

        rangeTextBodyRender(container, parent);

        container[0] = container[2];
        EXPECT_EQ(container.value(), (std::vector<std::string>{"C", "B", "C"}));

        globalEventContext.executeActiveEventsImmediately();
        textBodyParityTest(container, parent);
    }

    TEST_F(TestObserved, RowCanBeAssignedThroughIterators)
    {
        Nui::val parent;
        Observed<std::vector<std::string>> container{{"A", "B", "C"}};

        rangeTextBodyRender(container, parent);

        *container.begin() = *(container.begin() + 2);
        EXPECT_EQ(container.value(), (std::vector<std::string>{"C", "B", "C"}));

        globalEventContext.executeActiveEventsImmediately();
        textBodyParityTest(container, parent);
    }

    TEST_F(TestObserved, RowCanBeAssignedFromANamedReferenceWrapper)
    {
        Observed<std::vector<int>> observed{{1, 2, 3}};
        const auto wrapper = observed[2];

        observed[0] = wrapper;

        EXPECT_EQ(observed.value(), (std::vector<int>{3, 2, 3}));
    }

    TEST_F(TestObserved, CopiedReferenceWrapperMakesUpdates)
    {
        Nui::val parent;
        Observed<std::string> container{"ABCDEFGHIJKLMNOPQRSTUVWXYZ"};

        rangeTextBodyRender(container, parent);
        textBodyParityTest(container, parent);

        auto wrapper = container[12];
        auto copy = wrapper;
        *copy = 'M';

        globalEventContext.executeActiveEventsImmediately();
        textBodyParityTest(container, parent);
    }

    TEST_F(TestObserved, MovedReferenceWrapperMakesUpdates)
    {
        Nui::val parent;
        Observed<std::string> container{"ABCDEFGHIJKLMNOPQRSTUVWXYZ"};

        rangeTextBodyRender(container, parent);
        textBodyParityTest(container, parent);

        auto wrapper = container[12];
        auto moved = std::move(wrapper);
        *moved = 'M';

        globalEventContext.executeActiveEventsImmediately();
        textBodyParityTest(container, parent);
    }

    TEST_F(TestObserved, IteratorWrapperCanBeCopied)
    {
        Observed<std::vector<int>> observed{{1, 2, 3}};
        auto wrapper = observed.begin();
        auto copy = wrapper;

        EXPECT_EQ(**copy, 1);
    }

    TEST_F(TestObserved, IteratorWrapperCanBeMoved)
    {
        Observed<std::vector<int>> observed{{1, 2, 3}};
        auto wrapper = observed.begin();
        auto moved = std::move(wrapper);

        EXPECT_EQ(**moved, 1);
    }

    TEST_F(TestObserved, IteratorWrapperCanBeCopyAssigned)
    {
        Observed<std::vector<int>> observed{{1, 2, 3}};
        auto wrapper = observed.begin();
        auto copy = observed.begin();
        copy = wrapper;

        EXPECT_EQ(**copy, 1);
    }

    TEST_F(TestObserved, IteratorWrapperCanBeMoveAssigned)
    {
        Observed<std::vector<int>> observed{{1, 2, 3}};
        auto wrapper = observed.begin();
        auto copy = observed.begin();
        copy = std::move(wrapper);

        EXPECT_EQ(**copy, 1);
    }

    TEST_F(TestObserved, PlusAssignmentUpdatesText)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using Nui::Attributes::reference;

        Nui::val element;
        Observed<std::string> observed{"label"};
        render(body{}(div{reference = element}(observed)));

        observed += " !!!";
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(element["textContent"].as<std::string>(), "label !!!");

        observed += " !!!";
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(element["textContent"].as<std::string>(), "label !!! !!!");
    }

    TEST_F(TestObserved, PlusAndMinusAssignmentUpdateNumber)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using Nui::Attributes::reference;

        Nui::val element;
        Observed<int> observed{10};
        render(body{}(div{reference = element}(observed)));

        observed += 5;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(element["textContent"].as<std::string>(), "15");

        observed -= 7;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(element["textContent"].as<std::string>(), "8");
    }

    TEST_F(TestObserved, PlusAssignmentUpdatesRange)
    {
        Nui::val parent;
        Observed<std::string> container{"ABC"};
        rangeTextBodyRender(container, parent);

        container += "DEF";
        globalEventContext.executeActiveEventsImmediately();
        textBodyParityTest(container, parent);
        EXPECT_EQ(parent["children"]["length"].as<long long>(), 6);
    }

    TEST_F(TestObserved, PlusAssignmentUpdatesRangeWithPendingChanges)
    {
        Nui::val parent;
        Observed<std::string> container{"ABC"};
        rangeTextBodyRender(container, parent);

        container.push_back('D');
        container += "EF";
        container.erase(0, 1);
        globalEventContext.executeActiveEventsImmediately();
        textBodyParityTest(container, parent);
        EXPECT_EQ(parent["children"]["length"].as<long long>(), 5);
    }

    TEST_F(TestObserved, PlusAssignmentRendersOnlyAddedCharactersOfRange)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using Nui::Attributes::reference;

        Nui::val parent;
        std::string rendered;
        Observed<std::string> container{"ABC"};
        render(body{reference = parent}(range(container), [&rendered](long long, char element) {
            rendered += element;
            return div{}(std::string{element});
        }));
        rendered.clear();

        container += "DEF";
        container += 'G';
        container += "";
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(rendered, "DEFG");
        textBodyParityTest(container, parent);
    }

    TEST_F(TestObserved, PlusAssignmentUpdatesRangeWithPendingModification)
    {
        Nui::val parent;
        Observed<std::string> container{"ABC"};
        rangeTextBodyRender(container, parent);

        container[1] = 'X';
        container += "DEF";
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(container.value(), "AXCDEF");
        textBodyParityTest(container, parent);
    }

    namespace
    {
        struct OnlySubtractable
        {
            int value;

            OnlySubtractable& operator-=(int amount)
            {
                value -= amount;
                return *this;
            }
        };
    }

    TEST_F(TestObserved, MinusAssignmentNeedsMinusOperatorOnly)
    {
        static_assert(MinusAssignable<OnlySubtractable, int>);
        static_assert(!MinusAssignable<std::string, std::string>);

        using Nui::Elements::div;
        using Nui::Elements::body;
        using Nui::Attributes::reference;

        Nui::val element;
        Observed<OnlySubtractable> observed{OnlySubtractable{.value = 10}};
        render(body{}(div{reference = element}(observe(observed), [&observed]() -> std::string {
            return std::to_string(observed.value().value);
        })));

        observed -= 3;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(element["textContent"].as<std::string>(), "7");
    }
}