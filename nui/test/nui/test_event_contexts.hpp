#pragma once

#include <gtest/gtest.h>

#include "common_test_fixture.hpp"

#include <nui/event_system/listen.hpp>
#include <nui/frontend/elements.hpp>
#include <nui/frontend/attributes.hpp>
#include <nui/frontend/elements/fragment.hpp>
#include <deque>
#include <list>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace Nui::Tests
{
    class TestEventContexts : public CommonTestFixture
    {
      protected:
        static std::string text(Nui::val const& element)
        {
            return element["textContent"].as<std::string>();
        }

        /// Takes up the first ids of a context. They are called when an id of another context is used in this one.
        struct ManyListeners
        {
            explicit ManyListeners(EventContext& context)
                : value{context}
            {
                for (int i = 0; i != 10; ++i)
                {
                    listen(value, [this](int) {
                        ++calls;
                    });
                }
            }

            int calls{0};
            Observed<int> value;
        };
    };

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

    TEST_F(TestEventContexts, RangeIsUpdatedByTheContextOfItsContainer)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        EventContext context;
        ManyListeners unrelated{context};
        Observed<std::vector<char>> vector{context, std::vector<char>{'a', 'b'}};
        Observed<std::list<char>> list{context, std::list<char>{'a', 'b'}};
        Observed<std::map<int, char>> map{context, std::map<int, char>{{1, 'a'}, {2, 'b'}}};
        std::vector<char> plain{'a', 'b'};
        Observed<int> own{context};
        Observed<int> global;

        const auto row = [](long long, char element) -> Nui::ElementRenderer {
            return div{}(std::string{element});
        };
        Nui::val page;
        render(
            body{reference = page}(
                div{}(range(vector), row),
                div{}(range(list), row),
                div{}(
                    range(map),
                    [](long long, auto const& entry) -> Nui::ElementRenderer {
                        return div{}(std::string{entry.second});
                    }),
                div{}(range(plain, own, global), row)));
        const auto shown = [&](int child) {
            return getChildrenBodyTextConcat(page["children"][child]);
        };

        vector.push_back('c');
        list.push_back('c');
        map.modify()->emplace(3, 'c');
        plain.push_back('c');
        own = 1;
        context.executeActiveEventsImmediately();
        for (int child = 0; child != 4; ++child)
            EXPECT_EQ(shown(child), "abc") << child;

        plain.push_back('d');
        global = 1;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(shown(3), "abcd");
        EXPECT_EQ(unrelated.calls, 0);
    }

    TEST_F(TestEventContexts, RangeLeavesNoEventInTheContextsOfItsValues)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        EventContext context;
        Observed<std::vector<int>> rows{context, std::vector<int>{1}};
        std::vector<int> plain{1};
        Observed<int> own{context};
        Observed<int> global;
        Observed<int> otherGlobal;
        const auto token = std::make_shared<int>();
        const auto row = [token](long long, int) -> Nui::ElementRenderer {
            return div{}();
        };

        render(
            body{}(
                div{id = observe(own).generate([token](int value) {
                    return value;
                })}(range(rows), row),
                div{}(range(plain, global, own, otherGlobal), row)));
        const auto countOfRow = token.use_count();
        rows.push_back(2);
        own = 1;
        context.executeActiveEventsImmediately();
        global = 1;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(token.use_count(), countOfRow);

        render(body{}());
        EXPECT_EQ(token.use_count(), 2);
    }

    TEST_F(TestEventContexts, ObservedChildrenAreUpdatedByTheContextsOfTheirValues)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using Nui::Elements::fragment;
        using namespace Nui::Attributes;

        EventContext context;
        ManyListeners unrelated{context};
        Observed<std::string> own{context, "a"};
        const auto shared = std::make_shared<Observed<std::string>>(context, "a");
        Observed<std::string> global{"x"};

        const auto both = [](std::string const& first, std::string const& second) -> Nui::ElementRenderer {
            return div{}(first + second);
        };
        Nui::val page;
        render(
            body{reference = page}(
                div{}(own),
                div{}(observe(own, global), both),
                div{}(observe(global, shared), both),
                div{}(fragment(observe(own, global), both))));
        const auto childText = [&](int child) {
            return text(page["children"][child]["children"][0]);
        };

        // More than once, because rendering the children also renews their events.
        for (std::string const value : {"b", "c", "d"})
        {
            own = value;
            *shared = value;
            context.executeActiveEventsImmediately();
            EXPECT_EQ(text(page["children"][0]), value);
            EXPECT_EQ(childText(1), value + global.value());
            EXPECT_EQ(childText(2), global.value() + value);
            EXPECT_EQ(childText(3), value + global.value());

            global = value + value;
            globalEventContext.executeActiveEventsImmediately();
            EXPECT_EQ(childText(1), value + global.value());
            EXPECT_EQ(childText(2), global.value() + value);
            EXPECT_EQ(childText(3), value + global.value());
        }
        EXPECT_EQ(unrelated.calls, 0);
    }

    TEST_F(TestEventContexts, ObservedChildrenLeaveNoEventInTheContextsOfTheirValues)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using Nui::Elements::fragment;

        EventContext context;
        Observed<int> own{context};
        Observed<int> global;
        Observed<bool> show{true};
        const auto token = std::make_shared<int>();
        render(body{}(div{}(observe(show), [&, token](bool isShown) -> Nui::ElementRenderer {
            if (!isShown)
                return div{}();
            const auto child = [token](int, int) -> Nui::ElementRenderer {
                return div{}();
            };
            return div{}(div{}(observe(own, global), child), fragment(observe(own, global), child));
        })));

        own = 1;
        context.executeActiveEventsImmediately();
        const auto countWhileShown = token.use_count();
        show = false;
        globalEventContext.executeActiveEventsImmediately();
        const auto countWhileHidden = token.use_count();
        EXPECT_LT(countWhileHidden, countWhileShown);

        show = true;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(token.use_count(), countWhileShown);
        // The element is removed while its children wait for an update.
        own = 2;
        show = false;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(token.use_count(), countWhileHidden);
        context.executeActiveEventsImmediately();
    }

    TEST_F(TestEventContexts, UpdateCanDestroyTheOwnerOfItsContext)
    {
        struct Component
        {
            EventContext context;
            Observed<int> step{context};
            ListenRemover<Observed<int>> remover;
        };
        auto component = std::make_unique<Component>();
        component->remover = smartListen(component->step, [&component](int) {
            component.reset();
        });

        component->step = 1;
        component->context.executeActiveEventsImmediately();
        EXPECT_EQ(component, nullptr);
    }
}
