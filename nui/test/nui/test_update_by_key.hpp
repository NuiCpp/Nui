#pragma once

#include <gtest/gtest.h>

#include "common_test_fixture.hpp"
#include "test_range_moves.hpp"

#include <nui/event_system/update_by_key.hpp>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <deque>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace Nui::Tests
{
    /// The rows are letters. A row has the same key in upper and lower case, lower case rows are new or changed.
    class TestUpdateByKey : public TestRangeMoves
    {
      protected:
        static int keyOfLetter(std::string const& row)
        {
            return std::toupper(static_cast<unsigned char>(row.front()));
        }

        void updateTo(std::string const& letters)
        {
            updateByKey(rows_, RowChanges::toRows(letters), &keyOfLetter);
        }

        /// Upper case letters have to keep their element, and only the others are rendered.
        ::testing::AssertionResult updateWorks(std::string const& start, std::string const& letters)
        {
            show(start);
            updateTo(letters);
            sync();
            if (auto result = pageHas(letters); !result)
                return result << " after " << start;
            const auto isNew = [](unsigned char letter) {
                return std::islower(letter) != 0;
            };
            const auto expected = 2 * static_cast<std::size_t>(std::count_if(letters.begin(), letters.end(), isNew));
            if (renderedSinceShown() != expected)
            {
                return ::testing::AssertionFailure() << start << " to " << letters << " rendered "
                                                     << renderedSinceShown() << " rows, expected " << expected;
            }
            return ::testing::AssertionSuccess();
        }

        // What an API sends, and a row that shows it.
        struct Item
        {
            std::string id;
            std::string name;
        };
        struct Row
        {
            std::string id;
            Observed<std::string> name{};
        };

        static std::unique_ptr<Row> makeRow(Item const& item)
        {
            auto row = std::make_unique<Row>();
            row->id = item.id;
            row->name = item.name;
            return row;
        }

        template <typename Rows>
        static void showItems(Rows& rows, std::vector<Item> const& items)
        {
            updateByKey(
                rows,
                items,
                [](auto const& row) -> auto const& {
                    return row->id;
                },
                &Item::id,
                &makeRow,
                [](auto& row, Item const& item) {
                    row->name.assignChecked(item.name);
                });
        }

        template <typename Rows>
        void renderItems(Rows& rows, Nui::val& parent)
        {
            using Nui::Elements::body;
            using Nui::Elements::div;
            using namespace Nui::Attributes;

            render(body{reference = parent}(range(rows), [this](long long, auto const& row) {
                ++rendered_;
                return div{}(row->name);
            }));
        }
    };

    TEST_F(TestUpdateByKey, EveryListOfSixRowsFromFour)
    {
        // E and F are not shown at the start, so they have to be new.
        std::string letters = "ABCDef";
        do
        {
            for (std::size_t count = 0; count <= letters.size(); ++count)
            {
                // The order of the left out letters makes no difference.
                if (std::is_sorted(letters.begin() + static_cast<std::ptrdiff_t>(count), letters.end()))
                {
                    ASSERT_TRUE(updateWorks("ABCD", letters.substr(0, count)));
                }
            }
        } while (std::next_permutation(letters.begin(), letters.end()));
    }

    TEST_F(TestUpdateByKey, ChangedRowsAreRenderedAnewWhereTheyAre)
    {
        EXPECT_TRUE(updateWorks("ABCDE", "ABCDE"));
        EXPECT_TRUE(updateWorks("ABCDE", "aBCDE"));
        EXPECT_TRUE(updateWorks("ABCDE", "ABcDE"));
        EXPECT_TRUE(updateWorks("ABCDE", "ABCDe"));
        EXPECT_TRUE(updateWorks("ABCDE", "abcde"));
    }

    TEST_F(TestUpdateByKey, ChangedRowsCanMoveAndHaveNewNeighbours)
    {
        EXPECT_TRUE(updateWorks("ABCDE", "eABCD"));
        EXPECT_TRUE(updateWorks("ABCDE", "BCDEa"));
        EXPECT_TRUE(updateWorks("ABCDE", "EdCBA"));
        EXPECT_TRUE(updateWorks("ABCDE", "fEgcAh"));
        EXPECT_TRUE(updateWorks("ABCDE", "b"));
    }

    TEST_F(TestUpdateByKey, FirstAndLastList)
    {
        EXPECT_TRUE(updateWorks("", ""));
        EXPECT_TRUE(updateWorks("", "abc"));
        EXPECT_TRUE(updateWorks("ABC", ""));
        EXPECT_TRUE(updateWorks("ABC", "def"));
    }

    TEST_F(TestUpdateByKey, RandomListsOneAfterTheOther)
    {
        std::mt19937 generator{7};
        const auto pick = [&generator](std::size_t limit) {
            return std::uniform_int_distribution<std::size_t>{0, limit}(generator);
        };
        for (int i = 0; i != 300; ++i)
        {
            std::string letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
            std::shuffle(letters.begin(), letters.end(), generator);
            const auto start = letters.substr(0, pick(20));

            // Most rows stay in order, some change, move, leave or are new.
            auto next = start;
            for (auto& letter : next)
            {
                if (pick(9) == 0)
                    letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
            }
            for (auto moves = pick(4); moves != 0 && !next.empty(); --moves)
                std::swap(next[pick(next.size() - 1)], next[pick(next.size() - 1)]);
            for (auto leaving = pick(4); leaving != 0 && !next.empty(); --leaving)
                next.erase(pick(next.size() - 1), 1);
            for (auto added = pick(4); added != 0; --added)
            {
                const auto letter = static_cast<unsigned char>(letters[20 + added]);
                next.insert(pick(next.size()), 1, static_cast<char>(std::tolower(letter)));
            }
            ASSERT_TRUE(updateWorks(start, next));
        }
    }

    TEST_F(TestUpdateByKey, PendingChangesOfTheListAreShownToo)
    {
        show("ABCDE");
        rows_.erase(rows_.cbegin());
        updateTo("EBCDf");
        rows_.push_back("g");
        updateTo("gEBCD");
        rows_.move(0, 4);
        updateTo("gBCDE");
        rows_[1] = "b";
        updateTo("gbCD");
        sync();
        EXPECT_TRUE(pageHas("gbCD"));
    }

    TEST_F(TestUpdateByKey, KeyThatIsThereTwiceStillShowsTheList)
    {
        for (std::string const& letters : {"AA", "BAB", "ABCDA", "AABCD", "ABCDD", "DCBAD", "xABCDx", "xxx"})
        {
            show("ABCD");
            updateTo(letters);
            sync();
            EXPECT_TRUE(pageHas(letters, false));

            // Now the list on the page has it.
            updateTo("DCBA");
            sync();
            EXPECT_TRUE(pageHas("DCBA", false));
        }
    }

    TEST_F(TestUpdateByKey, RowsWithObservedMembersAreNeverRenderedAgain)
    {
        Nui::val parent;
        Observed<std::vector<std::unique_ptr<Row>>> rows;
        renderItems(rows, parent);

        showItems(rows, {{"milk", "Milk "}, {"bread", "Bread "}, {"eggs", "Eggs "}});
        sync();
        EXPECT_EQ(getChildrenBodyTextConcat(parent), "Milk Bread Eggs ");
        EXPECT_EQ(rendered_, 3u);

        showItems(rows, {{"eggs", "Eggs "}, {"rice", "Rice "}, {"milk", "Oat milk "}});
        sync();
        EXPECT_EQ(getChildrenBodyTextConcat(parent), "Eggs Rice Oat milk ");
        EXPECT_EQ(rendered_, 4u);

        // The moved row still shows its own value.
        rows.value()[2]->name = std::string{"Milk "};
        sync();
        EXPECT_EQ(getChildrenBodyTextConcat(parent), "Eggs Rice Milk ");
        EXPECT_EQ(rendered_, 4u);
    }

    TEST_F(TestUpdateByKey, RowsWithPendingChangesCanLeaveMoveAndChange)
    {
        Nui::val parent;
        Observed<std::vector<std::unique_ptr<Row>>> rows;
        renderItems(rows, parent);
        showItems(rows, {{"a", "a"}, {"b", "b"}, {"c", "c"}, {"d", "d"}});
        sync();

        for (auto const& row : rows.value())
            row->name += "'";
        showItems(rows, {{"d", "D"}, {"x", "x"}, {"b", "b'"}});
        for (auto const& row : rows.value())
            row->name += "!";
        showItems(rows, {{"y", "y"}, {"b", "b"}});
        sync();

        EXPECT_EQ(getChildrenBodyTextConcat(parent), "yb");
    }

    TEST_F(TestUpdateByKey, WorksForADequeWithItsOwnEventContext)
    {
        Nui::val parent;
        EventContext context;
        Observed<std::deque<std::shared_ptr<Row>>> rows{context};
        renderItems(rows, parent);

        showItems(rows, {{"a", "a"}, {"b", "b"}, {"c", "c"}});
        context.sync();
        showItems(rows, {{"c", "c"}, {"x", "x"}, {"a", "a"}});
        context.sync();

        EXPECT_EQ(getChildrenBodyTextConcat(parent), "cxa");
        EXPECT_EQ(rendered_, 4u);
    }

    TEST_F(TestUpdateByKey, ListThatIsNotShownIsUpdatedToo)
    {
        Observed<std::vector<std::unique_ptr<Row>>> rows;
        showItems(rows, {{"a", "a"}, {"b", "b"}, {"c", "c"}});
        showItems(rows, {{"c", "C"}, {"b", "b"}});

        ASSERT_EQ(rows.size(), 2u);
        EXPECT_EQ(rows.value()[0]->name.value(), "C");
        EXPECT_EQ(rows.value()[1]->name.value(), "b");
    }
}
