#pragma once

#include <gtest/gtest.h>

#include "common_test_fixture.hpp"

#include <nui/event_system/listen.hpp>
#include <nui/frontend/elements.hpp>
#include <nui/frontend/attributes.hpp>
#include <nui/frontend/elements/fragment.hpp>
#include <nui/frontend/elements/nil.hpp>

#include <nui/frontend/utility/delocalized.hpp>
#include <nui/frontend/utility/with_event_context.hpp>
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
        static void click(Nui::val const& element)
        {
            element["onclick"](Nui::val{});
        }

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

    TEST_F(TestEventContexts, HandlerUpdatesOnlyTheContextOfItsPart)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        EventContext context;
        Observed<std::string> own{context, "old"};
        Observed<std::string> global{"old"};
        const auto change = [&]() {
            own = "new";
            global = "new";
        };

        for (bool const inside : {true, false})
        {
            own = "old";
            global = "old";
            Nui::val page;
            render(
                body{reference = page}(
                    div{onClick = change}(),
                    withEventContext(context, div{onClick = change}()),

                    div{}(own),
                    div{}(global)));

            click(page["children"][inside ? 1 : 0]);
            EXPECT_EQ(text(page["children"][2]), inside ? "new" : "old");
            EXPECT_EQ(text(page["children"][3]), inside ? "old" : "new");
            globalEventContext.executeActiveEventsImmediately();
            context.executeActiveEventsImmediately();
            EXPECT_EQ(text(page["children"][2]), "new");
            EXPECT_EQ(text(page["children"][3]), "new");
        }
    }

    TEST_F(TestEventContexts, ContentThatIsRenderedLaterStaysInItsPart)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using Nui::Elements::fragment;
        using namespace Nui::Attributes;

        EventContext context;
        Observed<int> clicks{context, 0};
        Observed<std::vector<int>> vector{std::vector<int>{1}};
        Observed<std::list<int>> list{std::list<int>{1}};
        std::vector<int> plain{1};
        Observed<int> changes;
        const auto button = [&clicks]() -> Nui::ElementRenderer {
            return div{onClick = [&clicks]() {
                ++clicks;
            }}();
        };
        const auto row = [&button](long long, int) {
            return button();
        };

        Nui::val page;
        Nui::val shown;
        render(
            body{}(
                withEventContext(
                    context,
                    div{reference = page}(
                        div{}(range(vector), row),
                        div{}(range(list), row),
                        div{}(range(plain, changes), row),
                        div{}(observe(changes), button),
                        div{}(fragment(observe(changes), button)))),
                div{reference = shown}(clicks)));

        // All of them are values of the global context, which renders the content anew outside of the part.
        vector.push_back(2);
        list.push_back(2);
        plain.push_back(2);
        changes = 1;
        globalEventContext.executeActiveEventsImmediately();
        for (int child = 0; child != 5; ++child)
        {
            const int added = child < 3 ? 1 : 0;
            click(page["children"][child]["children"][added]);
            EXPECT_EQ(text(shown), std::to_string(child + 1));
        }
    }

    TEST_F(TestEventContexts, StoredRendererTakesTheContextOfThePlaceWhereItIsShown)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        EventContext context;
        Observed<int> own{context, 0};
        Observed<int> global{0};
        Observed<std::vector<int>> rows{std::vector<int>{1}};
        Nui::val list;
        const Nui::ElementRenderer stored =
            div{reference = list}(range(rows), [&](long long, int) -> Nui::ElementRenderer {
                return div{onClick = [&]() {
                    ++own;
                    ++global;
                }}();
            });

        Nui::val page;
        const auto shownAfterClick = [&]() {
            rows.push_back(1);
            globalEventContext.executeActiveEventsImmediately();
            context.executeActiveEventsImmediately();
            const auto ownBefore = text(page["children"][1]);
            click(list["children"][static_cast<int>(rows.size()) - 1]);
            return text(page["children"][1]) == ownBefore ? "global" : "own";
        };
        render(body{reference = page}(withEventContext(context, stored), div{}(own), div{}(global)));
        EXPECT_STREQ(shownAfterClick(), "own");
        render(body{reference = page}(stored, div{}(own), div{}(global)));
        EXPECT_STREQ(shownAfterClick(), "global");
        render(body{reference = page}(withEventContext(context, stored), div{}(own), div{}(global)));
        EXPECT_STREQ(shownAfterClick(), "own");
    }

    TEST_F(TestEventContexts, InnermostPartCounts)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        EventContext outer;
        EventContext inner;
        Observed<int> ofGlobal{0};
        Observed<int> ofOuter{outer, 0};
        Observed<int> ofInner{inner, 0};
        std::vector<Nui::val> buttons;
        const auto button = [&]() {
            return div{reference = accumulateReferences(buttons), onClick = [&]() {
                           ++ofGlobal;
                           ++ofOuter;
                           ++ofInner;
                       }}();
        };
        Nui::val page;
        render(
            body{reference = page}(
                div{}(ofGlobal),
                div{}(ofOuter),
                div{}(ofInner),
                withEventContext(
                    outer,
                    div{}(
                        withEventContext(inner, div{}(button(), withEventContext(globalEventContext, button()))),
                        button())),
                button()));
        ASSERT_EQ(buttons.size(), 4);

        const auto shownAfterClick = [&](std::size_t index) {
            for (auto* value : {&ofGlobal, &ofOuter, &ofInner})
                *value = 0;
            for (auto* context : {&globalEventContext, &outer, &inner})
                context->executeActiveEventsImmediately();
            click(buttons[index]);
            return text(page["children"][0]) + text(page["children"][1]) + text(page["children"][2]);
        };
        EXPECT_EQ(shownAfterClick(0), "001");
        EXPECT_EQ(shownAfterClick(1), "100");
        EXPECT_EQ(shownAfterClick(2), "010");
        EXPECT_EQ(shownAfterClick(3), "100");
    }

    TEST_F(TestEventContexts, HandlerUpdatesAllGivenContextsInTheirOrder)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        EventContext own;
        EventContext other;
        Observed<int> ofOwn{own, 0};
        Observed<int> ofOther{other, 0};
        Observed<int> ofGlobal{0};
        std::string order;
        listen(ofOwn, [&order](int) {
            order += "own ";
        });
        listen(ofOther, [&order](int) {
            order += "other ";
        });
        listen(ofGlobal, [&order](int) {
            order += "global ";
        });
        // The rows are rendered later and by another context.
        Observed<std::vector<int>> rows;
        const auto orderOfClick = [&](std::vector<EventContext> contexts) {
            rows.clear();
            Nui::val part;
            render(
                body{}(withEventContext(
                    std::move(contexts),
                    div{reference = part}(range(rows), [&](long long, int) -> Nui::ElementRenderer {
                        return div{onClick = [&]() {
                            ++ofGlobal;
                            ++ofOther;
                            ++ofOwn;
                        }}();
                    }))));
            rows.push_back(1);
            for (auto* context : {&own, &other, &globalEventContext})
                context->executeActiveEventsImmediately();
            order.clear();
            click(part["children"][0]);
            return order;
        };

        EXPECT_EQ(orderOfClick({own, globalEventContext}), "own global ");
        EXPECT_EQ(orderOfClick({own, other, globalEventContext}), "own other global ");
        EXPECT_EQ(orderOfClick({own, other}), "own other ");
        EXPECT_EQ(orderOfClick({own}), "own ");
        EXPECT_EQ(orderOfClick({globalEventContext}), "global ");
    }

    TEST_F(TestEventContexts, InnermostPartReplacesAllContextsOfTheOuterOne)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        EventContext outer;
        EventContext inner;
        Observed<int> ofOuter{outer, 0};
        Observed<int> ofInner{inner, 0};
        Observed<int> ofGlobal{0};
        const auto change = [&]() {
            ++ofOuter;
            ++ofInner;
            ++ofGlobal;
        };
        Nui::val page;
        Nui::val innerButton;
        Nui::val outerButton;
        render(
            body{reference = page}(
                div{}(ofOuter),
                div{}(ofInner),
                div{}(ofGlobal),
                withEventContext(
                    {outer, globalEventContext},
                    div{}(
                        withEventContext(inner, div{reference = innerButton, onClick = change}()),
                        div{reference = outerButton, onClick = change}()))));
        const auto shown = [&]() {
            return text(page["children"][0]) + text(page["children"][1]) + text(page["children"][2]);
        };

        click(innerButton);
        EXPECT_EQ(shown(), "010");
        click(outerButton);
        EXPECT_EQ(shown(), "212");
    }

    TEST_F(TestEventContexts, HandlerUpdatesThePageAfterItsPartIsDestroyed)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        struct Component
        {
            EventContext context;
            Observed<bool> isOpen{context, true};
        };
        auto component = std::make_unique<Component>();
        Observed<std::string> result{"none"};
        Nui::val page;
        render(
            body{reference = page}(
                div{}(result),
                withEventContext(
                    {component->context, globalEventContext},
                    div{}(observe(component->isOpen), [&](bool isOpen) -> Nui::ElementRenderer {
                        if (!isOpen)
                            return nil();
                        return div{onClick = [&]() {
                            component->isOpen = false;
                            result = "confirmed";
                        }}();
                    }))));
        listen(component->isOpen, [&component](bool) {
            component->context.delayToAfterProcessing([&component]() {
                component.reset();
            });
        });

        click(page["children"][1]["children"][0]);
        EXPECT_EQ(component, nullptr);
        EXPECT_EQ(text(page["children"][0]), "confirmed");
        EXPECT_EQ(page["children"][1]["children"]["length"].as<long long>(), 0);
    }

    TEST_F(TestEventContexts, ContentWithItsOwnPlaceBelongsToTheGlobalContext)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        EventContext context;
        Observed<int> global{0};
        std::vector<Nui::val> buttons;
        const auto button = [&]() -> Nui::ElementRenderer {
            return div{reference = accumulateReferences(buttons), onClick = [&]() {
                           ++global;
                       }}();
        };
        Nui::val shown;
        render(body{}(div{reference = shown}(global)));

        // As if it was made while the part is rendered. This is also what an exception of the browser leaves behind,
        // because it does not run destructors.
        const Nui::Detail::RenderedContextScope scope{context};
        Delocalized<int> constructed{button()};
        Delocalized<int> assigned;
        assigned.element(button());
        const auto standalone = Dom::makeStandaloneElement(button());
        ASSERT_EQ(buttons.size(), 3);
        for (std::size_t i = 0; i != buttons.size(); ++i)
        {
            click(buttons[i]);
            EXPECT_EQ(text(shown), std::to_string(i + 1));
        }

        render(body{}(div{reference = shown}(global), button()));
        click(buttons.back());
        EXPECT_EQ(text(shown), "4");
    }

    TEST_F(TestEventContexts, PartEndsWhenItsRendererThrows)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        EventContext context;
        EXPECT_THROW(
            render(
                body{}(withEventContext(
                    context,
                    [](Dom::Element&, Renderer const&) -> std::shared_ptr<Dom::Element> {
                        throw std::runtime_error("test");
                    }))),
            std::runtime_error);
        EXPECT_EQ(Nui::Detail::renderedContext.own(), globalEventContext);
    }

    TEST_F(TestEventContexts, PartWorksAfterItsContextObjectIsGone)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        auto context = std::make_unique<EventContext>();
        Observed<std::vector<int>> rows{std::vector<int>{1}};
        int clicks = 0;
        Nui::val page;
        render(
            body{}(withEventContext(
                *context, div{reference = page}(range(rows), [&clicks](long long, int) -> Nui::ElementRenderer {
                    return div{onClick = [&clicks]() {
                        ++clicks;
                    }}();
                }))));
        context.reset();

        rows.push_back(2);
        globalEventContext.executeActiveEventsImmediately();
        click(page["children"][0]);
        click(page["children"][1]);
        EXPECT_EQ(clicks, 2);
    }

    TEST_F(TestEventContexts, PartCanBeRemovedWhileItHasChanges)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        struct Component
        {
            EventContext context;
            Observed<std::string> title{context};
            Observed<std::vector<int>> rows{context, std::vector<int>{1, 2}};
        };
        auto component = std::make_unique<Component>();
        Observed<bool> show{true};
        Nui::val page;
        int rendered = 0;
        render(body{}(div{reference = page}(observe(show), [&](bool isShown) -> Nui::ElementRenderer {
            if (!isShown)
                return nil();
            return withEventContext(
                component->context,
                div{id = component->title}(
                    div{}(component->title),
                    div{}(range(component->rows), [&rendered](long long, int) -> Nui::ElementRenderer {
                        ++rendered;
                        return div{}();
                    })));
        })));

        const auto change = [&]() {
            component->title = component->title.value() + "a";
            component->rows.push_back(3);
        };
        rendered = 0;
        change();
        show = false;
        globalEventContext.executeActiveEventsImmediately();
        component->context.executeActiveEventsImmediately();
        EXPECT_EQ(page["children"]["length"].as<long long>(), 0);
        EXPECT_EQ(rendered, 0);

        show = true;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(rendered, 3);

        // Also together with its values and its context.
        change();
        show = false;
        globalEventContext.executeActiveEventsImmediately();
        component.reset();
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(rendered, 3);
    }

    TEST_F(TestEventContexts, ListenersCanUpdateAnotherContext)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        EventContext context;
        Observed<int> own{context, 0};
        Observed<int> global{0};
        Nui::val page;
        render(body{reference = page}(div{}(own), div{}(global)));
        // Each one sets the value of the other context, as the function of a component does.
        const auto ofGlobal = smartListen(global, [&](int value) {
            if (value > own.value())
            {
                own = value;
                context.executeActiveEventsImmediately();
            }
        });
        const auto ofOwn = smartListen(own, [&](int value) {
            if (value > global.value())
            {
                global = value;
                globalEventContext.executeActiveEventsImmediately();
            }
        });

        global = 1;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(text(page["children"][0]), "1");
        own = 2;
        context.executeActiveEventsImmediately();
        EXPECT_EQ(text(page["children"][1]), "2");
    }

    TEST_F(TestEventContexts, ErasedRowCanStillShowValuesOfAnotherContext)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        struct Row
        {
            std::string name;
        };
        EventContext context;
        Observed<std::string> language;
        Observed<std::vector<std::shared_ptr<Row>>> rows{
            context,
            std::vector{std::make_shared<Row>(Row{"a"}), std::make_shared<Row>(Row{"b"})},
        };
        Nui::val page;
        render(
            body{}(withEventContext(
                context,
                div{reference =
                        page}(range(rows), [&](long long, std::shared_ptr<Row> const& row) -> Nui::ElementRenderer {
                    return div{}(observe(language), [row](std::string const& value) -> std::string {
                        return row->name + value;
                    });
                }))));

        // The element of the erased row stays until its context is updated, the other context may be updated before.
        rows.erase(rows.begin());
        language = "de";
        globalEventContext.executeActiveEventsImmediately();
        context.executeActiveEventsImmediately();
        ASSERT_EQ(page["children"]["length"].as<long long>(), 1);
        EXPECT_EQ(text(page["children"][0]), "bde");
    }

    TEST_F(TestEventContexts, ContentThatAnotherContextHidesCanUseWhatItWasRenderedWith)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        EventContext context;
        for (bool const partDecides : {false, true})
        {
            for (bool const partFirst : {false, true})
            {
                Observed<std::shared_ptr<std::string>> selected{
                    partDecides ? context : globalEventContext, std::make_shared<std::string>("item")};
                Observed<std::string> status{partDecides ? globalEventContext : context, std::string{"open"}};
                const auto order = partFirst ? std::vector<EventContext>{context, globalEventContext}
                                             : std::vector<EventContext>{globalEventContext, context};
                Nui::val page;
                render(
                    body{}(withEventContext(
                        order,
                        div{reference = page,
                            onClick =
                                [&]() {
                                    status = "done";
                                    selected = nullptr;
                                }}(
                            observe(selected), [&](std::shared_ptr<std::string> const& item) -> Nui::ElementRenderer {
                                if (!item)
                                    return nil();
                                return div{}(observe(status), [item](std::string const& value) -> std::string {
                                    return *item + value;
                                });
                            }))));
                EXPECT_EQ(text(page["children"][0]), "itemopen");

                click(page);
                EXPECT_EQ(page["children"]["length"].as<long long>(), 0);
            }
        }
    }

    TEST_F(TestEventContexts, RowsHeldByValueCanUpdateEveryContextWhenTheyAreDestroyed)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        struct Label
        {
            Observed<std::string> text;
            std::function<void()> onDestroy{};
            ~Label()
            {
                if (onDestroy)
                    onDestroy();
            }
        };
        struct Row
        {
            std::unique_ptr<Label> label;
        };

        EventContext context;
        Observed<std::string> global;
        for (bool const updateGlobalFirst : {false, true})
        {
            Observed<std::vector<Row>> rows{context};
            for (char const* name : {"a", "b", "c"})
            {
                rows.value().push_back(Row{std::make_unique<Label>(Observed<std::string>{context, std::string{name}})});
            }
            Nui::val page;
            render(
                body{}(withEventContext(
                    context, div{reference = page}(range(rows), [&](long long, Row const& row) -> Nui::ElementRenderer {
                        return div{id = global}(row.label->text);
                    }))));

            rows.value()[0].label->onDestroy = [&]() {
                for (bool const isGlobal : {updateGlobalFirst, !updateGlobalFirst})
                    (isGlobal ? globalEventContext : context).executeActiveEventsImmediately();
            };
            rows.value()[0].label->text = "changed";
            rows.value()[2].label->text = "d";
            global = global.value() + "x";
            rows.erase(rows.cbegin());
            context.executeActiveEventsImmediately();
            ASSERT_EQ(page["children"]["length"].as<long long>(), 2);
            EXPECT_EQ(text(page["children"][0]), "b");
            EXPECT_EQ(text(page["children"][1]), "d");
        }
    }

#ifndef NDEBUG
    TEST_F(TestEventContexts, PartReportsValuesOfAThirdContext)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        EventContext context;
        EventContext third;
        Observed<std::string> text{third};
        Observed<std::vector<int>> rows{third};
        const auto row = [](long long, int) -> Nui::ElementRenderer {
            return div{}();
        };

        EXPECT_THROW(render(body{}(withEventContext(context, div{id = text}()))), std::runtime_error);
        EXPECT_THROW(render(body{}(withEventContext(context, div{}(text)))), std::runtime_error);
        EXPECT_THROW(render(body{}(withEventContext(context, div{}(range(rows), row)))), std::runtime_error);

        // Event handlers update the other contexts of a part, but it does not show their values.
        EXPECT_THROW(render(body{}(withEventContext({context, third}, div{}(text)))), std::runtime_error);
        EXPECT_THROW(render(body{}(withEventContext({globalEventContext, context}, div{}(text)))), std::runtime_error);
        EXPECT_THROW(withEventContext(std::vector<EventContext>{}, div{}()), std::runtime_error);

        // The errors left events behind, which keep the context alive.
        third.reset();

        // Outside of parts every context can be used.
        render(body{}(div{id = text}(text), div{}(range(rows), row)));
    }
#endif

    TEST_F(TestEventContexts, ListOnlyUpdatesItsOwnContextByItself)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        EventContext context;
        Observed<int> ofContext{context, 0};
        Observed<int> ofGlobal{0};
        int contextCalls = 0;
        int globalCalls = 0;
        listen(ofContext, [&contextCalls](int) {
            ++contextCalls;
        });
        listen(ofGlobal, [&globalCalls](int) {
            ++globalCalls;
        });

        const auto changeInMixedWays = [&](Observed<std::vector<int>>& rows) {
            render(body{}(range(rows), [](long long, int) -> Nui::ElementRenderer {
                return div{}();
            }));
            for (int i = 0; i != 5; ++i)
            {
                ofContext = ofContext.value() + 1;
                ofGlobal = ofGlobal.value() + 1;
                rows.push_back(i);
                rows.erase(rows.begin());
                rows.insert(rows.begin() + 1, i);
            }
        };

        Observed<std::vector<int>> listOfContext{context, std::vector<int>{1, 2, 3}};
        changeInMixedWays(listOfContext);
        EXPECT_EQ(globalCalls, 0);
        context.executeActiveEventsImmediately();
        globalEventContext.executeActiveEventsImmediately();

        contextCalls = 0;
        Observed<std::vector<int>> listOfGlobal{std::vector<int>{1, 2, 3}};
        changeInMixedWays(listOfGlobal);
        EXPECT_EQ(contextCalls, 0);
    }
}
