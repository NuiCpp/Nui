#pragma once

#include <gtest/gtest.h>

#include "common_test_fixture.hpp"

#include <nui/event_system/listen.hpp>
#include <nui/frontend/elements.hpp>
#include <nui/frontend/attributes.hpp>

#include <deque>
#include <list>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace Nui::Tests
{
    class TestEventContexts : public CommonTestFixture
    {};

    TEST_F(TestEventContexts, EveryKindOfObservedCanHaveItsOwnContext)
    {
        const auto check = [](auto const& value) {
            using ValueType = std::decay_t<decltype(value)>;

            EventContext context;
            Observed<ValueType> empty{context};
            Observed<ValueType> filled{context, value};
            EXPECT_EQ(&empty.eventContext(), &context);
            EXPECT_EQ(filled.value(), value);

            int calls = 0;
            listen(filled, [&calls](ValueType const&) {
                ++calls;
            });
            filled.modify();
            globalEventContext.executeActiveEventsImmediately();
            EXPECT_EQ(calls, 0);
            context.executeActiveEventsImmediately();
            EXPECT_EQ(calls, 1);
        };

        check(1);
        check(std::string{"text"});
        check(std::vector<int>{1, 2});
        check(std::deque<int>{1, 2});
        check(std::list<int>{1, 2});
        check(std::set<int>{1, 2});
        check(std::map<int, int>{{1, 2}});
        check(std::unordered_map<int, int>{{1, 2}});
    }
}
