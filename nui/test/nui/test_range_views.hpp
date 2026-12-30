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
}
