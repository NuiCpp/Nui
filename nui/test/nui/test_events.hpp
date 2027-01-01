#pragma once

#include <gtest/gtest.h>

#include "common_test_fixture.hpp"
#include "engine/global_object.hpp"
#include "engine/document.hpp"
#include "engine/object.hpp"

#include <nui/event_system/event_context.hpp>
#include <nui/event_system/observed_value.hpp>
#include <nui/event_system/listen.hpp>
#include <nui/frontend/attributes.hpp>
#include <nui/frontend/elements.hpp>

#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace Nui::Tests
{
    using namespace Engine;
    using namespace std::string_literals;

    class TestEvents : public CommonTestFixture
    {
      protected:
        struct Row
        {
            Observed<std::string> name{"initial"};
        };
        using Rows = std::vector<std::shared_ptr<Row>>;

        static Rows makeRows(std::size_t count)
        {
            Rows rows;
            std::generate_n(std::back_inserter(rows), count, std::make_shared<Row>);
            return rows;
        }
    };

    TEST_F(TestEvents, ListenedEventIsExecuted)
    {
        Observed<int> obs;

        int calledWith = 77;
        listen(obs, [&calledWith](int const& value) -> bool {
            calledWith = value;
            return true;
        });

        obs = 42;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(calledWith, 42);
    }

    TEST_F(TestEvents, ListenedEventIsNotExecutedWhenValueDoesNotChangeAndEventsAreNotProcessed)
    {
        Observed<int> obs;

        int calledWith = 77;
        listen(obs, [&calledWith](int const& value) -> bool {
            calledWith = value;
            return true;
        });

        EXPECT_EQ(calledWith, 77);
    }

    TEST_F(TestEvents, ListenedEventIsNotExecutedWhenEventsAreNotProcessed)
    {
        Observed<int> obs;

        int calledWith = 77;
        listen(obs, [&calledWith](int const& value) -> bool {
            calledWith = value;
            return true;
        });

        obs = 42;

        EXPECT_EQ(calledWith, 77);
    }

    TEST_F(TestEvents, ListenedEventIsNotExecutedWhenValueDoesNotChange)
    {
        Observed<int> obs{42};

        int calledWith = 77;
        listen(obs, [&calledWith](int const& value) -> bool {
            calledWith = value;
            return true;
        });

        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(calledWith, 77);
    }

    TEST_F(TestEvents, ListenedSharedObservedEventIsNotExecutedWhenEventsAreNotProcessed)
    {
        auto obs = std::make_shared<Observed<int>>(40);

        int calledWith = 77;
        listen(obs, [&calledWith](int const& value) -> bool {
            calledWith = value;
            return true;
        });

        *obs = 42;

        EXPECT_EQ(calledWith, 77);
    }

    TEST_F(TestEvents, ListenedSharedObservedEventIsNotExecutedWhenValueDoesNotChange)
    {
        auto obs = std::make_shared<Observed<int>>(40);

        int calledWith = 77;
        listen(obs, [&calledWith](int const& value) -> bool {
            calledWith = value;
            return true;
        });

        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(calledWith, 77);
    }

    TEST_F(TestEvents, CanUseSharedObservedWithListen)
    {
        auto obs = std::make_shared<Observed<int>>();

        int calledWith = 77;
        listen(obs, [&calledWith](int const& value) -> bool {
            calledWith = value;
            return true;
        });

        *obs = 42;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(calledWith, 42);
    }

    TEST_F(TestEvents, SharedObservedMayBeDestroyed)
    {
        auto obs = std::make_shared<Observed<int>>();

        int calledWith = 77;
        listen(obs, [&calledWith](int const& value) -> bool {
            calledWith = value;
            return true;
        });

        obs.reset();
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(calledWith, 77);
    }

    TEST_F(TestEvents, CanUseCustomEventContext)
    {
        EventContext eventContext;

        Observed<int> obs{eventContext};

        int calledWith = 77;
        listen(obs, [&calledWith](int const& value) -> bool {
            calledWith = value;
            return true;
        });

        obs = 42;
        eventContext.executeActiveEventsImmediately();

        EXPECT_EQ(calledWith, 42);
    }

    TEST_F(TestEvents, CanUseListenerReturningVoid)
    {
        EventContext eventContext;

        Observed<int> obs{eventContext};

        int calledWith = 77;
        listen(obs, [&calledWith](int const& value) -> void {
            calledWith = value;
        });

        obs = 42;
        eventContext.executeActiveEventsImmediately();

        EXPECT_EQ(calledWith, 42);
    }

    TEST_F(TestEvents, CanUseListenerReturningVoidWithSharedObserved)
    {
        EventContext eventContext;

        std::shared_ptr<Observed<int>> obs = std::make_shared<Observed<int>>(eventContext);

        int calledWith = 77;
        listen(obs, [&calledWith](int const& value) -> void {
            calledWith = value;
        });

        *obs = 42;
        eventContext.executeActiveEventsImmediately();

        EXPECT_EQ(calledWith, 42);
    }

    TEST_F(TestEvents, ListenEventIsNotRemovedWhenReturningTrue)
    {
        EventContext eventContext;

        std::shared_ptr<Observed<int>> obs = std::make_shared<Observed<int>>(eventContext);

        int calledWith = 77;
        listen(obs, [&calledWith](int const& value) -> bool {
            calledWith = value;
            return true;
        });

        *obs = 42;
        eventContext.executeActiveEventsImmediately();
        EXPECT_EQ(calledWith, 42);

        *obs = 45;
        eventContext.executeActiveEventsImmediately();
        EXPECT_EQ(calledWith, 45);
    }

    TEST_F(TestEvents, ListenEventIsRemovedWhenReturningFalse)
    {
        EventContext eventContext;

        std::shared_ptr<Observed<int>> obs = std::make_shared<Observed<int>>(eventContext);

        int calledWith = 77;
        listen(obs, [&calledWith](int const& value) -> bool {
            calledWith = value;
            return false;
        });

        *obs = 42;
        eventContext.executeActiveEventsImmediately();
        EXPECT_EQ(calledWith, 42);

        *obs = 45;
        eventContext.executeActiveEventsImmediately();
        EXPECT_EQ(calledWith, 42);
    }

    TEST_F(TestEvents, ModifyNowIncludesEventExecution)
    {
        Observed<int> obs;

        int calledWith = 77;
        listen(obs, [&calledWith](int const& value) -> bool {
            calledWith = value;
            return true;
        });

        obs.value() = 42;
        obs.modifyNow();

        EXPECT_EQ(calledWith, 42);
    }

    TEST_F(TestEvents, ModifyNowIncludesEventExecutionWithCustomContext)
    {
        EventContext eventContext;

        Observed<int> obs{eventContext};

        int calledWith = 77;
        listen(obs, [&calledWith](int const& value) -> bool {
            calledWith = value;
            return true;
        });

        obs.value() = 42;
        obs.modifyNow();

        EXPECT_EQ(calledWith, 42);
    }

    TEST_F(TestEvents, SmartListenCanUpdateOtherObservedValueWithoutCausingRecursion)
    {
        Observed<int> obs1;
        Observed<int> obs2;

        auto holder = smartListen(obs1, [&obs2](int const& value) -> void {
            obs2 = value + 1;
        });

        obs1 = 41;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(obs2.value(), 42);
    }

    TEST_F(TestEvents, SmartListenCanUpdateTheSameObservedValueWithoutCausingRecursion)
    {
        Observed<int> obs;

        auto holder = smartListen(obs, [&obs](int const& value) -> void {
            obs = value + 1;
        });

        obs = 40;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(obs.value(), 41);
    }

    TEST_F(TestEvents, SmartListenHolderStopsUpdatesWhenDestroyed)
    {
        Observed<int> obs;

        {
            auto holder = smartListen(obs, [&obs](int const& value) -> void {
                obs = value + 1;
            });

            obs = 40;
            globalEventContext.executeActiveEventsImmediately();

            EXPECT_EQ(obs.value(), 41);
        }

        obs = 50;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(obs.value(), 50);
    }

    TEST_F(TestEvents, SmartListenIsNotCalledWhenItIsRemovedAfterTheChange)
    {
        Observed<int> obs;
        int calls = 0;
        auto holder = std::make_unique<ListenRemover<Observed<int>>>(smartListen(obs, [&calls](int) {
            ++calls;
        }));
        listen(obs, [&holder](int) {
            holder.reset();
        });

        obs = 1;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(holder, nullptr);
        EXPECT_EQ(calls, 0);
    }

    TEST_F(TestEvents, SmartListenWorksWithSharedObserved)
    {
        const auto obs = std::make_shared<Observed<int>>();
        int calledWith = 0;

        {
            const auto holder = smartListen(obs, [&calledWith](int value) {
                calledWith = value;
            });

            *obs = 1;
            globalEventContext.executeActiveEventsImmediately();
            EXPECT_EQ(calledWith, 1);
        }

        *obs = 2;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(calledWith, 1);
    }

    TEST_F(TestEvents, SmartListenOfSharedObservedIsNotCalledWhenItIsRemovedAfterTheChange)
    {
        using Holder = ListenRemover<std::shared_ptr<Observed<int>>>;

        const auto obs = std::make_shared<Observed<int>>();
        int calls = 0;
        auto holder = std::make_unique<Holder>(smartListen(obs, [&calls](int) {
            ++calls;
        }));
        listen(obs, [&holder](int) {
            holder.reset();
        });

        *obs = 1;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(holder, nullptr);
        EXPECT_EQ(calls, 0);
    }

    TEST_F(TestEvents, DisarmedSmartListenDoesNotKeepSharedObservedAlive)
    {
        auto obs = std::make_shared<Observed<int>>();
        const std::weak_ptr<Observed<int>> weak{obs};

        {
            auto holder = smartListen(obs, [](int) {});
            holder.disarm();
        }

        obs.reset();
        EXPECT_TRUE(weak.expired());
    }

    TEST_F(TestEvents, SmartListenHolderCanBeDisarmed)
    {
        Observed<int> obs;

        {
            auto holder = smartListen(obs, [&obs](int const& value) -> void {
                obs = value + 1;
            });

            obs = 40;
            globalEventContext.executeActiveEventsImmediately();

            EXPECT_EQ(obs.value(), 41);

            holder.disarm();
        }

        obs = 50;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(obs.value(), 51);
    }

    TEST_F(TestEvents, SmartListenHolderCanManuallyRemoveEvent)
    {
        Observed<int> obs;

        auto holder = smartListen(obs, [&obs](int const& value) -> void {
            obs = value + 1;
        });

        obs = 40;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(obs.value(), 41);

        holder.removeEvent();

        obs = 50;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(obs.value(), 50);
    }

    TEST_F(TestEvents, RowCanBeReplacedWhenItOwnsTheObservedOfAnAttribute)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        Nui::val parent;
        Observed<Rows> rows{makeRows(2)};
        render(body{reference = parent}(range(rows), [](long long, auto const& row) -> Nui::ElementRenderer {
            return div{class_ = row->name}();
        }));

        rows[1] = std::make_shared<Row>();
        globalEventContext.executeActiveEventsImmediately();

        rows.value()[1]->name = "changed";
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(parent["children"][1]["attributes"]["class"].as<std::string>(), "changed");
    }

    TEST_F(TestEvents, RowCanBeRemovedAfterChangingTheObservedOfAnAttribute)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        Nui::val parent;
        Observed<Rows> rows{makeRows(2)};
        render(body{reference = parent}(range(rows), [](long long, auto const& row) -> Nui::ElementRenderer {
            return div{class_ = row->name}();
        }));

        rows.value()[0]->name = "changed";
        rows.erase(rows.begin());
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(parent["children"]["length"].as<long long>(), 1);
    }

    TEST_F(TestEvents, AttributeFollowsObservedWithItsOwnEventContext)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        EventContext context;
        Observed<int> direct{context};
        auto shared = std::make_shared<Observed<int>>(context);
        Observed<int> combined{context};
        Nui::val parent;
        render(
            body{reference = parent}(
                div{tabIndex = direct}(),
                div{tabIndex = shared}(),
                div{tabIndex = observe(combined).generate([](int value) {
                    return value;
                })}()));

        direct = 1;
        *shared = 2;
        combined = 3;
        context.executeActiveEventsImmediately();
        EXPECT_EQ(parent["children"][0]["attributes"]["tabIndex"].as<long long>(), 1);
        EXPECT_EQ(parent["children"][1]["attributes"]["tabIndex"].as<long long>(), 2);
        EXPECT_EQ(parent["children"][2]["attributes"]["tabIndex"].as<long long>(), 3);
    }

    TEST_F(TestEvents, ReplacedElementLeavesNoEventInTheContextOfItsObserved)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        EventContext context;
        Observed<int> shown{context};
        Observed<int> other{context};
        int calls = 0;
        for (int i = 0; i != 10; ++i)
        {
            listen(other, [&calls](int) {
                ++calls;
            });
        }

        bool show = true;
        const auto token = std::make_shared<int>();
        Observed<std::vector<int>> rows{std::vector<int>{1}};
        render(body{}(range(rows), [&](long long, int) -> Nui::ElementRenderer {
            if (!show)
                return div{}();
            return div{tabIndex = observe(shown).generate([token](int value) {
                return value;
            })}();
        }));
        EXPECT_GT(token.use_count(), 1);

        show = false;
        rows[0] = 2;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(token.use_count(), 1);
        shown = 1;
        context.executeActiveEventsImmediately();
        EXPECT_EQ(calls, 0);
    }

    TEST_F(TestEvents, AttributeFollowsObservedValuesFromDifferentEventContexts)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        EventContext context;
        Observed<int> own{context};
        Observed<int> global{0};
        Observed<int> other{context};
        int calls = 0;
        for (int i = 0; i != 10; ++i)
        {
            listen(other, [&calls](int) {
                ++calls;
            });
        }

        bool show = true;
        int generated = 0;
        Nui::val parent;
        Observed<std::vector<int>> rows{std::vector<int>{1}};
        render(body{reference = parent}(range(rows), [&](long long, int) -> Nui::ElementRenderer {
            if (!show)
                return div{}();
            return div{tabIndex = observe(own, global).generate([&generated](int ownValue, int globalValue) {
                ++generated;
                return ownValue * 10 + globalValue;
            })}();
        }));
        const auto shown = [&parent]() {
            return parent["children"][0]["attributes"]["tabIndex"].as<long long>();
        };

        own = 1;
        context.executeActiveEventsImmediately();
        EXPECT_EQ(shown(), 10);
        global = 2;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(shown(), 12);

        show = false;
        rows[0] = 2;
        globalEventContext.executeActiveEventsImmediately();
        generated = 0;
        own = 3;
        global = 4;
        context.executeActiveEventsImmediately();
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(generated, 0);
        EXPECT_EQ(calls, 0);
    }

    TEST_F(TestEvents, AttributeEventsAreRemovedWithTheirElement)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        const auto token = std::make_shared<int>();
        Observed<std::string> neverChanges{"value"};
        Observed<Rows> rows{makeRows(3)};
        render(body{}(range(rows), [&](long long, auto const&) -> Nui::ElementRenderer {
            return div{class_ = observe(neverChanges).generate([token](std::string const& value) {
                return value;
            })}();
        }));
        const auto usesWithRows = token.use_count();

        rows.clear();
        globalEventContext.executeActiveEventsImmediately();
        const auto usesWithoutRows = token.use_count();
        EXPECT_LT(usesWithoutRows, usesWithRows);

        rows = makeRows(3);
        globalEventContext.executeActiveEventsImmediately();
        rows.clear();
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(token.use_count(), usesWithoutRows);
    }

    TEST_F(TestEvents, ComponentCanUpdateThePageWhenItIsDestroyedWithItsElement)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        struct Component
        {
            Observed<std::string> name{"component"};
            ~Component()
            {
                globalEventContext.executeActiveEventsImmediately();
            }
        };

        Nui::val parent;
        Observed<bool> show{true};
        render(
            body{reference = parent}(
                div{}(
                    observe(show),
                    [](bool visible) -> Nui::ElementRenderer {
                        if (!visible)
                            return div{}();
                        auto component = std::make_shared<Component>();
                        return div{class_ = observe(component->name).generate([component](std::string const& name) {
                            return name;
                        })}();
                    }),
                div{}(observe(show), [](bool visible) -> std::string {
                    return visible ? "visible" : "hidden";
                })));

        show = false;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(parent["children"][1]["textContent"].as<std::string>(), "hidden");
    }

    TEST_F(TestEvents, ChildrenEventsAreRemovedWithTheirElement)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;

        const auto token = std::make_shared<int>();
        Observed<std::string> neverChanges{"value"};
        Observed<Rows> rows{makeRows(3)};
        render(body{}(range(rows), [&](long long, auto const&) -> Nui::ElementRenderer {
            return div{}(observe(neverChanges), [token](std::string const& value) {
                return value;
            });
        }));

        rows.clear();
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(token.use_count(), 1);
    }

    TEST_F(TestEvents, ChildrenAreStillRenderedAfterSeveralChanges)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        Nui::val parent;
        Observed<Rows> rows{makeRows(2)};
        render(body{reference = parent}(range(rows), [](long long, auto const& row) -> Nui::ElementRenderer {
            return div{}(row->name);
        }));

        for (auto const* name : {"first", "second", "third"})
        {
            rows.value()[1]->name = name;
            globalEventContext.executeActiveEventsImmediately();
            EXPECT_EQ(parent["children"][1]["textContent"].as<std::string>(), name);
        }
    }

    TEST_F(TestEvents, ReplacedElementDoesNotRenderItsOldChildren)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        bool showOld = true;
        Nui::val parent;
        Observed<std::string> oldText{"old"};
        Observed<std::vector<int>> rows{std::vector<int>{1}};
        render(body{reference = parent}(range(rows), [&](long long, int) -> Nui::ElementRenderer {
            if (!showOld)
                return div{}("new");
            return div{}(oldText);
        }));

        showOld = false;
        rows[0] = 2;
        globalEventContext.executeActiveEventsImmediately();
        oldText = "changed";
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(parent["children"][0]["textContent"].as<std::string>(), "new");
    }

    TEST_F(TestEvents, ChildrenEventsAreRemovedAfterTheChildrenWereRenderedAgain)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;

        const auto token = std::make_shared<int>();
        Observed<int> value{0};
        Observed<Rows> rows{makeRows(3)};
        render(body{}(range(rows), [&](long long, auto const&) -> Nui::ElementRenderer {
            return div{}(observe(value), [token](int number) {
                return std::to_string(number);
            });
        }));

        value = 1;
        globalEventContext.executeActiveEventsImmediately();
        rows.clear();
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(token.use_count(), 1);
    }

    TEST_F(TestEvents, RangeEventsAreRemovedWithTheirElement)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;

        const auto token = std::make_shared<int>();
        Observed<std::vector<int>> neverChanges{{1, 2}};
        Observed<Rows> rows{makeRows(3)};
        render(body{}(range(rows), [&](long long, auto const&) -> Nui::ElementRenderer {
            return div{}(range(neverChanges), [token](long long, int) -> Nui::ElementRenderer {
                return div{}();
            });
        }));

        rows.clear();
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(token.use_count(), 1);
    }

    TEST_F(TestEvents, ObservedForgetsEventsOfRemovedElements)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        constexpr std::size_t rowCount = 20;

        Observed<std::string> attribute{"value"};
        Observed<std::string> text{"value"};
        Observed<Rows> rows{};
        render(body{}(range(rows), [&](long long, auto const&) -> Nui::ElementRenderer {
            return div{class_ = attribute}(text);
        }));

        for (int i = 0; i != 50; ++i)
        {
            rows = makeRows(rowCount);
            globalEventContext.executeActiveEventsImmediately();
            rows.clear();
            globalEventContext.executeActiveEventsImmediately();
        }
        EXPECT_LE(attribute.attachedEventCount(), rowCount * 8);
        EXPECT_LE(text.attachedOneshotEventCount(), rowCount * 8);

        // The ones that are still there must not be dropped:
        rows = makeRows(rowCount);
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_GE(attribute.attachedEventCount(), rowCount);
        EXPECT_GE(text.attachedOneshotEventCount(), rowCount);
    }

    TEST_F(TestEvents, ObservedKeepsLivingEventsWhenItForgetsRemovedOnes)
    {
        EventContext context;
        Observed<int> observed{context, 0};
        int calls = 0;
        const auto count = [&calls](int) {
            ++calls;
        };
        listen(observed, count);
        listen(observed, count);

        // Active events have to be kept too.
        observed = 1;
        for (int i = 0; i != 100; ++i)
            context.removeEvent(listen(observed, count));
        context.executeActiveEventsImmediately();
        EXPECT_EQ(calls, 2);

        observed = 2;
        context.executeActiveEventsImmediately();
        EXPECT_EQ(calls, 4);
    }

    TEST_F(TestEvents, ListenerCanExecuteTheOtherEvents)
    {
        Nui::Observed<int> number{0};
        Nui::Observed<int> other{0};
        std::vector<std::string> calls;
        Nui::listen(number, [&calls](int) {
            calls.push_back("before");
            globalEventContext.executeActiveEventsImmediately();
            calls.push_back("after");
        });
        Nui::listen(other, [&calls](int) {
            calls.push_back("other");
        });

        number = 1;
        other = 1;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(calls, (std::vector<std::string>{"before", "other", "after"}));
        EXPECT_FALSE(globalEventContext.isExecutingEvents());
    }

    TEST_F(TestEvents, EventsStillRunAfterAListenerThrew)
    {
        Nui::Observed<int> number{0};
        Nui::Observed<int> other{0};
        bool throws = true;
        std::vector<int> numbers;
        std::vector<int> others;
        Nui::listen(number, [&](int value) {
            if (std::exchange(throws, false))
                throw std::runtime_error{"listener failed"};
            numbers.push_back(value);
        });
        Nui::listen(other, [&others](int value) {
            others.push_back(value);
        });

        number = 1;
        other = 1;
        EXPECT_THROW(globalEventContext.executeActiveEventsImmediately(), std::runtime_error);
        EXPECT_FALSE(globalEventContext.isExecutingEvents());

        number = 2;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(numbers, std::vector<int>{2});
        EXPECT_EQ(others, std::vector<int>{1});
    }

    TEST_F(TestEvents, EventExecutedOnItsOwnIsNotExecutedAgain)
    {
        Nui::Observed<int> number{0};
        std::vector<int> numbers;
        const auto id = Nui::listen(number, [&numbers](int value) {
            numbers.push_back(value);
        });

        number = 1;
        globalEventContext.executeEvent(id);
        globalEventContext.executeActiveEventsImmediately();
        number = 2;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(numbers, (std::vector<int>{1, 2}));
    }

    // Not guaranteed: listen must not change observed values. Can be removed when it gets in the way.
    TEST_F(TestEvents, HiddenListCanBeChangedWhileEventsRun)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using Nui::Elements::span;
        using namespace Nui::Attributes;

        Nui::val parent;
        Nui::Observed<std::vector<std::string>> rows{std::vector<std::string>{"1", "2", "3"}};
        Nui::Observed<bool> show{true};
        Nui::ElementRenderer list = div{}(range(rows), [](long long, std::string const& row) -> Nui::ElementRenderer {
            return div{}(row);
        });
        render(body{reference = parent}(observe(show), [&]() -> Nui::ElementRenderer {
            if (show.value())
                return list;
            return span{}();
        }));
        listen(show, [&](bool visible) {
            if (visible)
                return;
            rows.push_back("4");
            rows[0] = "5";
            rows.erase(rows.begin() + 1);
        });

        show = false;
        globalEventContext.executeActiveEventsImmediately();
        show = true;
        globalEventContext.executeActiveEventsImmediately();

        ASSERT_EQ(parent["children"][0]["children"]["length"].as<long long>(), 3);
        for (int i = 0; i != 3; ++i)
        {
            EXPECT_EQ(
                parent["children"][0]["children"][i]["textContent"].as<std::string>(),
                rows.value()[static_cast<std::size_t>(i)]);
        }
    }

    TEST_F(TestEvents, ListIsRenderedAnewAfterARowThrew)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        Nui::val parent;
        bool throws = false;
        Nui::Observed<std::vector<std::string>> rows{std::vector<std::string>{"1", "2"}};
        render(body{reference = parent}(range(rows), [&](long long, std::string const& row) -> Nui::ElementRenderer {
            if (std::exchange(throws, false))
                throw std::runtime_error{"row failed"};
            return div{}(row);
        }));

        throws = true;
        rows.push_back("3");
        EXPECT_THROW(globalEventContext.executeActiveEventsImmediately(), std::runtime_error);
        rows.erase(rows.begin());
        globalEventContext.executeActiveEventsImmediately();

        ASSERT_EQ(parent["children"]["length"].as<long long>(), 2);
        EXPECT_EQ(parent["children"][0]["textContent"].as<std::string>(), "2");
        EXPECT_EQ(parent["children"][1]["textContent"].as<std::string>(), "3");
    }

    TEST_F(TestEvents, ComponentCanUpdateThePageWhenItIsDestroyedWithItsRow)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        struct Component
        {
            ~Component()
            {
                globalEventContext.executeActiveEventsImmediately();
            }
        };

        Nui::val parent;
        Nui::Observed<std::vector<std::string>> rows{std::vector<std::string>{"1", "2", "3", "4"}};
        render(body{reference = parent}(range(rows), [](long long, std::string const& row) -> Nui::ElementRenderer {
            auto component = std::make_shared<Component>();
            return div{reference = [component](std::weak_ptr<Nui::Dom::BasicElement>) {}}(row);
        }));
        const auto expectRows = [&]() {
            globalEventContext.executeActiveEventsImmediately();
            ASSERT_EQ(parent["children"]["length"].as<long long>(), static_cast<long long>(rows.size()));
            for (std::size_t i = 0; i != rows.size(); ++i)
                EXPECT_EQ(parent["children"][i]["textContent"].as<std::string>(), rows.value()[i]);
        };

        rows[0] = "5";
        rows[2] = "6";
        expectRows();

        rows.erase(rows.begin());
        rows.erase(rows.begin() + 1);
        expectRows();
    }

    // Not guaranteed: listen must not change observed values. Can be removed when it gets in the way.
    TEST_F(TestEvents, ListenerCanChangeWhatAnEarlierElementShows)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        Nui::val parent;
        Nui::Observed<std::string> theme{"dark"};
        Nui::Observed<int> number{0};
        render(body{reference = parent}(div{class_ = theme}()));
        Nui::listen(number, [&theme](int value) {
            theme = "theme" + std::to_string(value);
        });
        const auto shownTheme = [&parent]() {
            return parent["children"][0]["attributes"]["class"].as<std::string>();
        };

        number = 1;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(shownTheme(), "theme1");

        // The attribute has already been updated when the listener changes it again.
        theme = "light";
        number = 2;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(shownTheme(), "theme2");

        theme = "blue";
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(shownTheme(), "blue");
    }

    // Not guaranteed: listen must not change observed values. Can be removed when it gets in the way.
    TEST_F(TestEvents, ListenerCanChangeAnEarlierList)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        Nui::val parent;
        Nui::Observed<std::vector<std::string>> rows{std::vector<std::string>{"1", "2", "3"}};
        Nui::Observed<int> number{0};
        render(body{reference = parent}(range(rows), [](long long, std::string const& row) -> Nui::ElementRenderer {
            return div{}(row);
        }));
        Nui::listen(number, [&rows](int value) {
            rows.push_back(std::to_string(value));
            // Updates the page before it erases.
            rows.erase(rows.begin());
        });

        for (int value : {4, 5})
        {
            number = value;
            globalEventContext.executeActiveEventsImmediately();

            ASSERT_EQ(parent["children"]["length"].as<long long>(), 3);
            for (int i = 0; i != 3; ++i)
                EXPECT_EQ(parent["children"][i]["textContent"].as<std::string>(), std::to_string(value - 2 + i));
        }
    }

    // Not guaranteed: listen must not change observed values. Can be removed when it gets in the way.
    TEST_F(TestEvents, ListenersThatChangeEachOthersValueDoNotBlock)
    {
        Nui::Observed<int> first{0};
        Nui::Observed<int> second{0};
        Nui::listen(first, [&second](int value) {
            second = value;
        });
        Nui::listen(second, [&first](int value) {
            first = value;
        });

        for (int value : {1, 2})
        {
            first = value;
            globalEventContext.executeActiveEventsImmediately();
            EXPECT_EQ(second.value(), value);
        }
        second = 3;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(first.value(), 3);
    }

    class TestValuesDestroyedInListen : public TestEvents
    {
      protected:
        struct Component
        {
            Observed<std::string> text{"text"};
            Observed<int> count{0};
        };
        using Components = Observed<std::vector<std::unique_ptr<Component>>>;
        using Show = std::function<Nui::ElementRenderer(Component&)>;

        static Nui::ElementRenderer number(long long, int value)
        {
            return Nui::Elements::span{}(std::to_string(value));
        }

        /// Everything that reads a value of the component when it changes.
        std::vector<std::pair<std::string, Show>> waysToUseAComponent()
        {
            using Nui::Elements::div;
            using namespace Nui::Attributes;

            return {
                {"text",
                 [](Component& component) -> Nui::ElementRenderer {
                     return div{}(component.text);
                 }},
                {"attribute",
                 [](Component& component) -> Nui::ElementRenderer {
                     return div{class_ = component.text}();
                 }},
                {"generated attribute",
                 [](Component& component) -> Nui::ElementRenderer {
                     return div{class_ = observe(component.count).generate([](int count) {
                         return std::to_string(count);
                     })}();
                 }},
                {"text of a captured component",
                 [this](Component& component) -> Nui::ElementRenderer {
                     return div{}(observe(other_), [&component]() {
                         return component.text.value();
                     });
                 }},
                {"count of a captured component",
                 [this](Component& component) -> Nui::ElementRenderer {
                     return div{}(observe(other_), [&component]() {
                         return std::to_string(component.count.value());
                     });
                 }},
                {"listener",
                 [](Component& component) -> Nui::ElementRenderer {
                     listen(component.text, [](std::string const&) {});
                     return div{}();
                 }},
            };
        }

        static std::vector<std::pair<std::string, std::function<void(Components&)>>> waysToDestroyTheLastRow()
        {
            return {
                {"erase",
                 [](Components& rows) {
                     rows.erase(rows.cend() - 1);
                 }},
                {"replace",
                 [](Components& rows) {
                     rows[rows.size() - 1] = std::make_unique<Component>();
                 }},
                {"clear",
                 [](Components& rows) {
                     rows.clear();
                 }},
                {"modify",
                 [](Components& rows) {
                     rows.modify()->clear();
                 }},
            };
        }

        /// A listener added with listenTo destroys a row in an update, in which values of the row have changed.
        void destroyARowThatIsUsed(auto const& listenTo, auto const& update)
        {
            for (auto const& [use, show] : waysToUseAComponent())
            {
                for (auto const& [way, destroy] : waysToDestroyTheLastRow())
                {
                    SCOPED_TRACE(use + ", " + way);
                    Components rows;
                    const auto trigger = std::make_shared<Observed<int>>(0);
                    Nui::val parent;
                    rows.push_back(std::make_unique<Component>());
                    render(
                        Nui::Elements::body{Nui::Attributes::reference = parent}(
                            range(rows), [&show](long long, auto const& row) -> Nui::ElementRenderer {
                                return show(*row);
                            }));
                    [[maybe_unused]] const auto listener = listenTo(trigger, [&rows, &destroy](int) {
                        destroy(rows);
                    });
                    // Its events run after the listener, and the one of the list before it.
                    rows.push_back(std::make_unique<Component>());
                    globalEventContext.executeActiveEventsImmediately();

                    for (int i = 0; i != 2; ++i)
                    {
                        rows.value()[1]->text = "changed " + std::to_string(i);
                        rows.value()[1]->count = i + 1;
                        other_ = other_.value() + 1;
                    }
                    *trigger = 1;
                    update(parent, rows);
                    globalEventContext.executeActiveEventsImmediately();
                }
            }
        }

      private:
        Observed<int> other_{0};
    };

#ifndef NDEBUG
    TEST_F(TestValuesDestroyedInListen, UseOfADestroyedValueIsReported)
    {
        const auto isReported = [](auto const&...) {
            EXPECT_THROW(globalEventContext.executeActiveEventsImmediately(), std::runtime_error);
            EXPECT_FALSE(Nui::Detail::isListenCallbackRunning);
        };
        destroyARowThatIsUsed(
            [](auto const& observed, auto onEvent) {
                return listen(*observed, std::move(onEvent));
            },
            isReported);
        destroyARowThatIsUsed(
            [](auto const& observed, auto onEvent) {
                return listen(observed, std::move(onEvent));
            },
            isReported);
    }
#endif

    TEST_F(TestValuesDestroyedInListen, SmartListenCanDestroyValuesThatAreUsed)
    {
        destroyARowThatIsUsed(
            [](auto const& observed, auto onEvent) {
                return smartListen(observed, std::move(onEvent));
            },
            [](Nui::val const& parent, Components const& rows) {
                EXPECT_NO_THROW(globalEventContext.executeActiveEventsImmediately());
                EXPECT_NO_THROW(globalEventContext.executeActiveEventsImmediately());
                EXPECT_EQ(parent["children"]["length"].as<long long>(), static_cast<long long>(rows.size()));
            });
    }

    TEST_F(TestValuesDestroyedInListen, DestroyedSharedValuesAreNotReported)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        auto text = std::make_shared<Observed<std::string>>("text");
        auto numbers = std::make_shared<Observed<std::vector<int>>>(std::vector<int>{1, 2});
        Observed<int> trigger{0};
        listen(trigger, [&text, &numbers](int) {
            text.reset();
            numbers.reset();
        });
        listen(text, [](std::string const&) {});
        const auto copy = [](std::string const& value) {
            return value;
        };
        render(
            body{}(
                div{class_ = text}(observe(text), copy),
                div{class_ = observe(text).generate(copy)}(
                    observe(text),
                    [](std::string const& value) -> Nui::ElementRenderer {
                        return div{}(value);
                    }),
                div{}(range(numbers), number)));

        *text = "changed";
        numbers->push_back(3);
        trigger = 1;
        EXPECT_NO_THROW(globalEventContext.executeActiveEventsImmediately());
        EXPECT_EQ(text, nullptr);
    }

    TEST_F(TestValuesDestroyedInListen, NewValueInThePlaceOfADestroyedOneCanBeUsed)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Nui::val parent;
        std::optional<Observed<int>> value{std::in_place, 1};
        Observed<int> trigger{0};
        listen(trigger, [&value](int) {
            value.reset();
        });
        trigger = 1;
        globalEventContext.executeActiveEventsImmediately();
        ASSERT_FALSE(value.has_value());

        value.emplace(2);
        EXPECT_NO_THROW(render(body{reference = parent}(div{}(*value))));
        *value = 3;
        EXPECT_NO_THROW(globalEventContext.executeActiveEventsImmediately());
        EXPECT_EQ(parent["children"][0]["textContent"].as<std::string>(), "3");
    }
}