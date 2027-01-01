#pragma once

#include <gtest/gtest.h>

#include "common_test_fixture.hpp"
#include "engine/array.hpp"
#include "engine/global_object.hpp"
#include "engine/document.hpp"

#include <nui/event_system/listen.hpp>

#include <algorithm>
#include <list>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace Nui::Tests
{
    using namespace Engine;

    // What the page shows compared with the containers, when several elements, containers or renderings are involved.
    class TestRangeViews : public CommonTestFixture
    {
      protected:
        /// The texts of the children. Also works when there never was a child, "length" does not in the mocked DOM.
        static std::string shownRows(Nui::val const& parent)
        {
            std::string texts;
            for (std::size_t i = 0, end = parent["children"].as<Engine::Array&>().size(); i != end; ++i)
                texts += parent["children"][i]["textContent"].as<std::string>() + "|";
            return texts;
        }

        static std::string
        rowsOf(Observed<std::vector<int>> const& rows, std::string const& before = "", std::string const& after = "")
        {
            std::string texts = before;
            for (auto const& row : rows.value())
                texts += std::to_string(row) + "|";
            return texts + after;
        }

        static Nui::ElementRenderer renderRow(long long, int row)
        {
            return Nui::Elements::div{}(std::to_string(row));
        }
    };

    TEST_F(TestRangeViews, SwappingDoesNotMultiplyTheEvents)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;

        Observed<std::vector<int>> first{std::vector<int>{1}};
        Observed<std::vector<int>> second{std::vector<int>{2}};
        render(body{}(div{}(range(first), renderRow), div{}(range(second), renderRow)));

        for (int i = 0; i != 10; ++i)
            std::swap(first, second);
        EXPECT_EQ(first.attachedEventCount(), 1u);
        EXPECT_EQ(second.attachedEventCount(), 1u);
    }

    TEST_F(TestRangeViews, ObservedValuesKeepTheirOwnEventsWhenTheyAreMoved)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        std::vector<Observed<int>> values;
        for (int i = 0; i != 10; ++i)
            values.emplace_back(9 - i);
        int updates = 0;
        std::vector<Nui::ElementRenderer> elements;
        for (auto& value : values)
        {
            elements.push_back(div{id = observe(value).generate([&updates, &value]() {
                ++updates;
                return std::to_string(value.value());
            })}());
        }
        render(body{}(range(std::as_const(elements)), [](long long, auto const& element) -> Nui::ElementRenderer {
            return element;
        }));

        std::sort(values.begin(), values.end(), [](auto const& left, auto const& right) {
            return left.value() < right.value();
        });
        globalEventContext.executeActiveEventsImmediately();
        for (auto const& value : values)
            EXPECT_EQ(value.attachedEventCount(), 1u);

        updates = 0;
        values[3] = 42;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(updates, 1);
    }

    TEST_F(TestRangeViews, MovedToObservedDoesNotUpdateTheElementOfTheOldOne)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        auto old = std::make_unique<Observed<int>>(1);
        render(body{}(div{id = *old}()));
        Observed<int> current{std::move(*old)};
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(current.attachedEventCount(), 0u);
        old.reset();
        current = 2;
        // Reads freed memory when the event was copied, only a sanitizer notices.
        globalEventContext.executeActiveEventsImmediately();
    }

    TEST_F(TestRangeViews, EraseIsNotForgottenWhenAListenerAssignsBeforeIt)
    {
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        Nui::val parent;
        Observed<std::vector<int>> rows{std::vector<int>{1, 2, 3}};
        render(body{reference = parent}(range(rows), renderRow));
        bool assign = true;
        const auto listener = smartListen(rows, [&](std::vector<int> const&) {
            if (std::exchange(assign, false))
                rows = std::vector<int>{4, 5, 6, 7};
        });

        // The erase applies the insert first, which calls the listener.
        rows.push_back(9);
        rows.pop_back();
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(shownRows(parent), rowsOf(rows));

        rows.erase(rows.begin());
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(shownRows(parent), rowsOf(rows));
    }

    TEST_F(TestRangeViews, InsertingNothingDoesNotDisturbLaterChanges)
    {
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        Nui::val parent;
        const std::vector<int> nothing{};
        Observed<std::vector<int>> rows{std::vector<int>{1}};
        render(body{reference = parent}(range(rows), renderRow));

        rows.insert(rows.cend(), nothing.begin(), nothing.end());
        rows.insert(rows.cbegin(), 2);
        rows.insert(rows.cbegin(), std::size_t{2}, 3);
        rows.resize(1);
        rows.pop_back();
        rows.insert(rows.cbegin(), std::size_t{2}, 4);
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(shownRows(parent), rowsOf(rows));
    }

    TEST_F(TestRangeViews, OnlyChangedRowsAreRenderedAfterAFullUpdate)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;

        int rendered = 0;
        Observed<std::vector<int>> rows{std::vector<int>{1, 2, 3}};
        render(body{}(range(rows), [&rendered](long long, int row) -> Nui::ElementRenderer {
            ++rendered;
            return div{}(std::to_string(row));
        }));
        const auto renderedBySync = [&rendered]() {
            globalEventContext.executeActiveEventsImmediately();
            return std::exchange(rendered, 0);
        };
        renderedBySync();

        rows = std::vector<int>{4, 5};
        rows.push_back(6);
        rows[0] = 7;
        EXPECT_EQ(renderedBySync(), 3);
        rows.push_back(8);
        EXPECT_EQ(renderedBySync(), 1);
        rows.push_back(9);
        rows.pop_back();
        EXPECT_EQ(renderedBySync(), 0);
    }

    TEST_F(TestRangeViews, ContainerThatIsGoneAfterAMoveIsNotRendered)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Nui::val vectorParent;
        Nui::val listParent;
        std::optional<Observed<std::vector<int>>> rows{std::in_place, std::vector<int>{1, 2}};
        std::optional<Observed<std::list<int>>> list{std::in_place, std::list<int>{1, 2}};
        render(
            body{}(
                div{reference = vectorParent}(range(*rows), renderRow),
                div{reference = listParent}(range(*list), renderRow)));

        // For example a vector of components that grows.
        Observed<std::vector<int>> movedRows{std::move(*rows)};
        Observed<std::list<int>> movedList{std::move(*list)};
        rows.reset();
        list.reset();
        globalEventContext.executeActiveEventsImmediately();
        movedRows.push_back(3);
        movedList.push_back(3);
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(shownRows(vectorParent), "1|2|");
        EXPECT_EQ(shownRows(listParent), "1|2|");
    }

    TEST_F(TestRangeViews, ElementOfAMovedContainerShowsWhatIsLeftInIt)
    {
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        Nui::val parent;
        Observed<std::vector<int>> rows{std::vector<int>{1, 2}};
        render(body{reference = parent}(range(rows), renderRow));

        Observed<std::vector<int>> other{std::move(rows)};
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(shownRows(parent), "");

        rows = std::vector<int>{3, 4};
        globalEventContext.executeActiveEventsImmediately();
        other = std::move(rows);
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(shownRows(parent), "");
    }

    TEST_F(TestRangeViews, RendererWithRangeFollowsAContainerThatWasCreatedAnew)
    {
        using Nui::Elements::body;
        using namespace Nui::Attributes;

        Nui::val parent;
        std::optional<Observed<std::vector<int>>> rows{std::in_place, std::vector<int>{1, 2}};
        const Nui::ElementRenderer view = body{reference = parent}(range(*rows), renderRow);
        render(view);
        render(Nui::ElementRenderer{body{}()});

        rows.emplace(std::vector<int>{3, 4});
        render(view);
        rows->push_back(5);
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(shownRows(parent), rowsOf(*rows));
    }

    // Three elements show two containers that are changed, swapped and moved: one with elements around its rows, one
    // that is hidden and shown again by the same renderer, and one for the other container.
    TEST_F(TestRangeViews, RandomChangesOfTwoContainersKeepEveryElementUpToDate)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        std::mt19937 generator{7};
        const auto pick = [&generator](long low, long high) {
            return low + static_cast<long>(generator() % static_cast<unsigned long>(high - low + 1));
        };
        int next = 0;
        const auto some = [&](long low, long high) {
            std::vector<int> rows(static_cast<std::size_t>(pick(low, high)));
            for (auto& row : rows)
                row = next++;
            return rows;
        };

        for (int round = 0; round != 150 && !HasFailure(); ++round)
        {
            Observed<std::vector<int>> first{some(0, 6)};
            Observed<std::vector<int>> second{some(0, 6)};
            Observed<bool> isShown{true};
            Nui::val framed;
            Nui::val again;
            Nui::val other;
            const Nui::ElementRenderer view = div{reference = again}(range(first), renderRow);
            render(
                body{}(
                    div{reference = framed}(range(first).before(div{}("b")).after(div{}("x"), div{}("y")), renderRow),
                    div{}(
                        observe(isShown),
                        [&view](bool shown) -> Nui::ElementRenderer {
                            return shown ? view : Nui::nil();
                        }),
                    div{reference = other}(range(second), renderRow)));

            std::string changes;
            for (int change = 0; change != 30 && !HasFailure(); ++change)
            {
                auto& rows = pick(0, 2) == 0 ? second : first;
                const auto size = static_cast<long>(rows.size());
                const auto at = pick(0, size);
                const auto operation = pick(0, 14);
                changes += std::to_string(operation) + "@" + std::to_string(at) + "/" + std::to_string(size) + " ";
                switch (operation)
                {
                    case 0:
                        rows.insert(rows.cbegin() + at, next++);
                        break;
                    case 1:
                    {
                        const auto incoming = some(1, 3);
                        rows.insert(rows.cbegin() + at, incoming.begin(), incoming.end());
                        break;
                    }
                    case 2:
                        rows.insert(rows.cbegin() + at, static_cast<std::size_t>(pick(1, 3)), next++);
                        break;
                    case 3:
                        rows.emplace_back(next++);
                        break;
                    case 4:
                        if (at != size)
                            rows.erase(rows.cbegin() + at, rows.cbegin() + std::min(size, at + pick(1, 3)));
                        break;
                    case 5:
                        rows.pop_back();
                        break;
                    case 6:
                        if (at != size)
                            rows[static_cast<std::size_t>(at)] = next++;
                        break;
                    case 7:
                        rows.resize(static_cast<std::size_t>(pick(0, size + 2)));
                        break;
                    case 8:
                        rows = some(0, 6);
                        break;
                    case 9:
                        rows.modify()->push_back(next++);
                        break;
                    case 10:
                        std::swap(first, second);
                        break;
                    case 11:
                    {
                        const Observed<std::vector<int>> taken{std::move(rows)};
                        break;
                    }
                    case 12:
                        isShown = !isShown.value();
                        break;
                    default:
                        globalEventContext.executeActiveEventsImmediately();
                        EXPECT_EQ(shownRows(framed), rowsOf(first, "b|", "x|y|")) << round << ": " << changes;
                        EXPECT_EQ(shownRows(other), rowsOf(second)) << round << ": " << changes;
                        if (isShown.value())
                            EXPECT_EQ(shownRows(again), rowsOf(first)) << round << ": " << changes;
                        break;
                }
            }
            // The elements use the containers.
            render(body{}());
        }
    }

    TEST_F(TestRangeViews, EventsOfEveryKindOfRangeAreRemovedWithTheirElement)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;

        const auto token = std::make_shared<int>();
        const auto cell = [token](long long, int) -> Nui::ElementRenderer {
            return div{}();
        };
        Observed<std::list<int>> list{std::list<int>{1, 2}};
        std::vector<int> unobserved{1, 2};
        Observed<int> trigger{0};
        Observed<std::vector<int>> rows{std::vector<int>{0}};
        const auto withoutElements = token.use_count();
        render(body{}(range(rows), [&](long long, int) -> Nui::ElementRenderer {
            return div{}(div{}(range(list), cell), div{}(range(unobserved, trigger), cell));
        }));

        rows.clear();
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(token.use_count(), withoutElements);
    }

    TEST_F(TestRangeViews, RangeShownAgainByAnEraseAfterAChange)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Nui::val parent;
        Observed<std::vector<int>> rows{std::vector<int>{1, 2, 3, 4, 5}};
        Observed<bool> isShown{true};
        const Nui::ElementRenderer view = div{reference = parent}(range(rows), renderRow);
        render(body{}(observe(isShown), [&view](bool shown) -> Nui::ElementRenderer {
            return shown ? view : Nui::nil();
        }));
        isShown = false;
        globalEventContext.executeActiveEventsImmediately();

        rows[0] = 7;
        isShown = true;
        rows.erase(rows.cbegin() + 3);
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(shownRows(parent), rowsOf(rows));
    }

    TEST_F(TestRangeViews, RowIsShownOnceWhenOneOfTwoElementsIsShownAgain)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Nui::val always;
        Nui::val again;
        Observed<std::vector<int>> rows{std::vector<int>{1, 2, 3}};
        Observed<bool> isShown{true};
        const Nui::ElementRenderer view = div{reference = again}(range(rows), renderRow);
        render(
            body{}(
                div{reference = always}(range(rows), renderRow),
                div{}(observe(isShown), [&view](bool shown) -> Nui::ElementRenderer {
                    return shown ? view : Nui::nil();
                })));
        isShown = false;
        globalEventContext.executeActiveEventsImmediately();

        isShown = true;
        rows.erase(rows.cbegin());
        rows.push_back(4);
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(shownRows(always), "2|3|4|");
        EXPECT_EQ(shownRows(again), "2|3|4|");
    }

    // The update in between destroys the component that the new row is copied from.
    TEST_F(TestRangeViews, ComponentOfARowCanMoveItsValueToTheEnd)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;

        struct Component
        {
            Observed<std::vector<std::string>>* rows;
            std::string value;
            Observed<bool> isOpen{false};

            void moveToEnd()
            {
                auto& list = *rows;
                list.erase(list.begin());
                list.push_back(value);
            }
        };

        const std::string longText(100, 'a');
        Observed<std::vector<std::string>> rows{std::vector<std::string>{longText, "b"}};
        Component* first = nullptr;
        render(body{}(range(rows), [&](long long, std::string const& value) -> Nui::ElementRenderer {
            const auto component = std::make_shared<Component>(&rows, value);
            if (first == nullptr)
                first = component.get();
            return div{}(observe(component->isOpen), [component](bool) -> Nui::ElementRenderer {
                return div{}(component->value);
            });
        }));

        first->moveToEnd();
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(rows.value(), (std::vector<std::string>{"b", longText}));
    }

    TEST_F(TestRangeViews, ChangedRowsWaitForTheUpdate)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;

        int rendered = 0;
        int heard = 0;
        Observed<std::vector<int>> rows{std::vector<int>{1, 2, 3, 4, 5}};
        render(body{}(range(rows), [&rendered](long long, int row) -> Nui::ElementRenderer {
            ++rendered;
            return div{}(std::to_string(row));
        }));
        listen(rows, [&heard](std::vector<int> const&) {
            ++heard;
        });
        rendered = 0;

        for (std::size_t i : {3, 0, 4, 3, 1, 0})
            rows[i] = static_cast<int>(i) + 10;
        EXPECT_EQ(rendered, 0);
        EXPECT_EQ(heard, 0);

        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(rendered, 4);
        EXPECT_EQ(heard, 1);
    }
}
