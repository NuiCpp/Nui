#pragma once

#include <gtest/gtest.h>

#include "common_test_fixture.hpp"
#include "engine/array.hpp"
#include "engine/global_object.hpp"
#include "engine/document.hpp"

#include <nui/event_system/listen.hpp>
#include <nui/event_system/range_event_context.hpp>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <deque>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace Nui::Tests
{
    using namespace Engine;

    /// One change of a list whose rows are single letters. Letters of new and changed rows are lower case.
    struct RowChange
    {
        using Rows = Observed<std::vector<std::string>>;

        std::string name;
        std::function<void(Rows&)> apply;
        /// The same for a string with one letter per row, without anything from Nui.
        std::function<void(std::string&)> expect;
    };

    namespace RowChanges
    {
        using Rows = RowChange::Rows;

        inline std::vector<std::string> toRows(std::string const& letters)
        {
            std::vector<std::string> rows;
            for (char letter : letters)
                rows.emplace_back(1, letter);
            return rows;
        }

        inline RowChange swap(std::size_t lhs, std::size_t rhs)
        {
            return {
                "swap(" + std::to_string(lhs) + ", " + std::to_string(rhs) + ")",
                [=](Rows& rows) {
                    rows.swap(lhs, rhs);
                },
                [=](std::string& letters) {
                    std::swap(letters[lhs], letters[rhs]);
                },
            };
        }
        inline RowChange move(std::size_t from, std::size_t to)
        {
            return {
                "move(" + std::to_string(from) + ", " + std::to_string(to) + ")",
                [=](Rows& rows) {
                    rows.move(from, to);
                },
                [=](std::string& letters) {
                    const char letter = letters[from];
                    letters.erase(from, 1);
                    letters.insert(to, 1, letter);
                },
            };
        }
        inline RowChange insert(std::size_t where, std::string const& added)
        {
            return {
                "insert(" + std::to_string(where) + ", " + added + ")",
                [=](Rows& rows) {
                    const auto incoming = toRows(added);
                    rows.insert(rows.cbegin() + static_cast<std::ptrdiff_t>(where), incoming.begin(), incoming.end());
                },
                [=](std::string& letters) {
                    letters.insert(where, added);
                },
            };
        }
        inline RowChange pushBack(char added)
        {
            return {
                std::string{"pushBack("} + added + ")",
                [=](Rows& rows) {
                    rows.push_back(std::string(1, added));
                },
                [=](std::string& letters) {
                    letters.push_back(added);
                },
            };
        }
        inline RowChange popBack()
        {
            return {
                "popBack()",
                [](Rows& rows) {
                    rows.pop_back();
                },
                [](std::string& letters) {
                    letters.pop_back();
                },
            };
        }
        inline RowChange erase(std::size_t where, std::size_t count = 1)
        {
            return {
                "erase(" + std::to_string(where) + ", " + std::to_string(count) + ")",
                [=](Rows& rows) {
                    const auto first = rows.cbegin() + static_cast<std::ptrdiff_t>(where);
                    rows.erase(first, first + static_cast<std::ptrdiff_t>(count));
                },
                [=](std::string& letters) {
                    letters.erase(where, count);
                },
            };
        }
        /// A new value for the row.
        inline RowChange change(std::size_t where, char letter)
        {
            return {
                "change(" + std::to_string(where) + ", " + letter + ")",
                [=](Rows& rows) {
                    rows[where] = std::string(1, letter);
                },
                [=](std::string& letters) {
                    letters[where] = letter;
                },
            };
        }
        /// The row is changed through a reference, so Nui hears of it before it happens.
        inline RowChange edit(std::size_t where, char letter)
        {
            return {
                "edit(" + std::to_string(where) + ", " + letter + ")",
                [=](Rows& rows) {
                    rows[where]->front() = letter;
                },
                [=](std::string& letters) {
                    letters[where] = letter;
                },
            };
        }
        inline RowChange resize(std::size_t count, char fill = 'z')
        {
            return {
                "resize(" + std::to_string(count) + ", " + fill + ")",
                [=](Rows& rows) {
                    rows.resize(count, std::string(1, fill));
                },
                [=](std::string& letters) {
                    letters.resize(count, fill);
                },
            };
        }
        inline RowChange assign(std::string const& all)
        {
            return {
                "assign(" + all + ")",
                [=](Rows& rows) {
                    rows = toRows(all);
                },
                [=](std::string& letters) {
                    letters = all;
                },
            };
        }
        inline RowChange clear()
        {
            return {
                "clear()",
                [](Rows& rows) {
                    rows.clear();
                },
                [](std::string& letters) {
                    letters.clear();
                },
            };
        }
    }

    /// The same list is shown twice, the second time with elements before and after the rows. Every rendered row gets a
    /// number, so the page tells whether a row still has its element.
    class TestRangeMoves : public CommonTestFixture
    {
      protected:
        using Rows = RowChange::Rows;

        /// The number of the element of each row.
        using ElementNumbers = std::map<std::string, std::string>;

        auto rowRenderer()
        {
            return [this](long long, std::string const& row) {
                using namespace Nui::Attributes;
                return Nui::Elements::div{id = std::to_string(++rendered_)}(row);
            };
        }

        void show(std::string const& letters)
        {
            using Nui::Elements::body;
            using Nui::Elements::div;
            using namespace Nui::Attributes;

            rows_ = RowChanges::toRows(letters);
            if (!isShown_)
            {
                isShown_ = true;
                render(
                    body{}(
                        div{reference = plain_}(range(rows_), rowRenderer()),
                        div{reference = framed_}(
                            range(rows_).before(div{id = "first"}("<")).after(div{id = "last"}(">")), rowRenderer()),
                        div{reference = host_}()));
            }
            sync();
            plainBefore_ = elementNumbers(plain_);
            framedBefore_ = elementNumbers(framed_);
            renderedBefore_ = rendered_;
        }

        static void sync()
        {
            globalEventContext.executeActiveEventsImmediately();
        }

        static std::size_t childCount(Nui::val const& parent)
        {
            // "length" does not exist in the mocked DOM when there never was a child.
            return parent["children"].as<Engine::Array&>().size();
        }

        static std::string shownLetters(Nui::val const& parent)
        {
            std::string letters;
            for (std::size_t i = 0, end = childCount(parent); i != end; ++i)
                letters += parent["children"][i]["textContent"].as<std::string>();
            return letters;
        }

        static ElementNumbers elementNumbers(Nui::val const& parent)
        {
            ElementNumbers numbers;
            for (std::size_t i = 0, end = childCount(parent); i != end; ++i)
            {
                auto const child = parent["children"][i];
                numbers[child["textContent"].as<std::string>()] = child["attributes"]["id"].as<std::string>();
            }
            return numbers;
        }

        std::size_t renderedSinceShown() const
        {
            return rendered_ - renderedBefore_;
        }

        /// The list and both places on the page have these rows, and the upper case ones still have their element.
        ::testing::AssertionResult pageHas(std::string const& expected, bool keepsElements = true) const
        {
            std::string list;
            for (auto const& row : rows_.value())
                list += row;
            const auto plain = shownLetters(plain_);
            const auto framed = shownLetters(framed_);
            if (list != expected || plain != expected || framed != "<" + expected + ">")
            {
                return ::testing::AssertionFailure()
                    << "expected " << expected << ", list " << list << ", page " << plain << " and " << framed;
            }
            if (!keepsElements)
                return ::testing::AssertionSuccess();

            const auto plainNumbers = elementNumbers(plain_);
            const auto framedNumbers = elementNumbers(framed_);
            for (char letter : expected)
            {
                const std::string row(1, letter);
                if (std::isupper(static_cast<unsigned char>(letter)) &&
                    (plainNumbers.at(row) != plainBefore_.at(row) || framedNumbers.at(row) != framedBefore_.at(row)))
                    return ::testing::AssertionFailure() << expected << ": row " << letter << " has a new element";
            }
            return ::testing::AssertionSuccess();
        }

        /// Makes the changes once for every choice of where the page is updated in between.
        ::testing::AssertionResult
        orderWorks(std::string const& start, std::vector<RowChange> const& changes, bool keepsElements = true)
        {
            std::string expected = start;
            for (auto const& change : changes)
                change.expect(expected);

            const unsigned choices = changes.size() < 2 ? 1u : 1u << (changes.size() - 1);
            for (unsigned syncs = 0; syncs != choices; ++syncs)
            {
                show(start);
                std::string description = start;
                for (std::size_t i = 0; i != changes.size(); ++i)
                {
                    changes[i].apply(rows_);
                    description += ", " + changes[i].name;
                    if ((syncs >> i & 1u) != 0)
                    {
                        sync();
                        description += ", sync";
                    }
                }
                sync();
                if (auto result = pageHas(expected, keepsElements); !result)
                    return result << " after " << description;
            }
            return ::testing::AssertionSuccess();
        }

        Rows rows_;
        Nui::val plain_;
        Nui::val framed_;
        /// For ranges that are attached later.
        std::weak_ptr<Dom::BasicElement> host_;
        ElementNumbers plainBefore_;
        ElementNumbers framedBefore_;
        std::size_t rendered_{0};
        std::size_t renderedBefore_{0};
        bool isShown_{false};
    };

    // ---------------------------------------------------------------------------------------------------------------
    // Orders of changes, each with the result written by hand.

    struct RowOrder
    {
        std::string name;
        std::vector<RowChange> changes;
        std::string expected;
        /// Assigning the list renders every row anew.
        bool keepsElements = true;

        friend void PrintTo(RowOrder const& order, std::ostream* stream)
        {
            for (auto const& change : order.changes)
                *stream << change.name << " ";
            *stream << "-> " << order.expected;
        }
    };

    class TestRangeMoveOrders
        : public TestRangeMoves
        , public ::testing::WithParamInterface<RowOrder>
    {
      public:
        static std::vector<RowOrder> onlyMoves()
        {
            using namespace RowChanges;
            return {
                {"SwapThereAndBack", {swap(1, 3), swap(1, 3)}, "ABCDE"},
                {"SwapWithTheLargerIndexFirst", {swap(4, 1)}, "AECDB"},
                {"SwapsThatShareARow", {swap(0, 1), swap(1, 2), swap(2, 3)}, "BCDAE"},
                {"SwapsThatDoNotTouch", {swap(0, 1), swap(3, 4)}, "BACED"},
                {"SwapsInsideOfEachOther", {swap(0, 4), swap(1, 3)}, "EDCBA"},
                {"SwapsAcrossEachOther", {swap(0, 3), swap(1, 4)}, "DECAB"},
                {"MoveThereAndBack", {move(0, 4), move(4, 0)}, "ABCDE"},
                {"MoveTheFirstToTheEndTwice", {move(0, 4), move(0, 4)}, "CDEAB"},
                {"ReverseWithMoves", {move(4, 0), move(4, 1), move(4, 2), move(4, 3)}, "EDCBA"},
                {"MoveOneRowInSteps", {move(0, 1), move(1, 2), move(2, 3), move(3, 4)}, "BCDEA"},
                {"SwapThenMoveOneOfThem", {swap(0, 4), move(4, 2)}, "EBACD"},
                {"MoveThenSwapTheRowBehindIt", {move(1, 3), swap(2, 3)}, "ACBDE"},
                {"MoveOverASwappedPair", {swap(1, 2), move(0, 3)}, "CBDAE"},
                {"OntoItselfBetweenOthers", {swap(0, 1), move(2, 2), swap(3, 3), move(0, 1)}, "ABCDE"},
            };
        }
        static std::vector<RowOrder> withInserts()
        {
            using namespace RowChanges;
            return {
                {"PushBackThenSwapIt", {pushBack('x'), swap(0, 5)}, "xBCDEA"},
                {"SwapThenPushBack", {swap(0, 4), pushBack('x')}, "EBCDAx"},
                {"PushBackThenMoveItToTheFront", {pushBack('x'), move(5, 0)}, "xABCDE"},
                {"PushBackThenSwapOthers", {pushBack('x'), swap(0, 4)}, "EBCDAx"},
                {"InsertInFrontThenMoveItBack", {insert(0, "x"), move(0, 5)}, "ABCDEx"},
                {"MoveThenInsertBehindIt", {move(4, 0), insert(2, "xy")}, "EAxyBCD"},
                {"InsertThenMoveOverIt", {insert(2, "xy"), move(0, 4)}, "BxyCADE"},
                {"InsertThenSwapItsRows", {insert(1, "xyz"), swap(1, 3)}, "AzyxBCDE"},
                {"InsertThenMoveWithinIt", {insert(1, "xyz"), move(1, 3)}, "AyzxBCDE"},
                {"SwapBetweenTwoInserts", {pushBack('x'), swap(1, 5), insert(0, "y")}, "yAxCDEB"},
                {"MoveBetweenTwoInserts", {insert(0, "x"), move(5, 1), pushBack('y')}, "xEABCDy"},
                {"InsertBetweenTwoMoves", {move(0, 4), insert(2, "x"), move(5, 0)}, "ABCxDE"},
                {"InsertBetweenThereAndBack", {swap(0, 4), insert(5, "x"), swap(0, 4)}, "ABCDEx"},
                {"GrowThenSwapTheNewRow", {resize(6, 'x'), swap(5, 2)}, "ABxDEC"},
                {"MoveThenGrow", {move(3, 1), resize(7, 'x')}, "ADBCExx"},
            };
        }
        static std::vector<RowOrder> withErasures()
        {
            using namespace RowChanges;
            return {
                {"EraseThenSwap", {erase(1), swap(0, 3)}, "ECDA"},
                {"SwapThenEraseOneOfThem", {swap(1, 3), erase(1)}, "ACBE"},
                {"SwapThenEraseBoth", {swap(1, 3), erase(3), erase(1)}, "ACE"},
                {"MoveThenEraseIt", {move(0, 3), erase(3)}, "BCDE"},
                {"MoveThenEraseItsOldPlace", {move(0, 3), erase(0)}, "CDAE"},
                {"MoveThenEraseARangeWithIt", {move(4, 1), erase(1, 2)}, "ACD"},
                {"MoveThenEraseAllOthers", {move(2, 0), erase(1, 4)}, "C"},
                {"EraseARangeThenMoveTheLast", {erase(1, 2), move(2, 0)}, "EAD"},
                {"MoveToTheEndThenPopBack", {move(1, 4), popBack()}, "ACDE"},
                {"PopBackThenMoveTheNewLast", {popBack(), move(3, 0)}, "DABC"},
                {"SwapBetweenTwoErasures", {erase(0), swap(0, 2), erase(1)}, "DBE"},
                {"EraseBetweenTwoSwaps", {swap(0, 4), erase(2), swap(0, 3)}, "ABDE"},
                {"MoveToTheEndThenShrink", {move(0, 4), resize(3)}, "BCD"},
                {"ShrinkThenMove", {resize(3), move(2, 0)}, "CAB"},
                {"EraseDownToTwoThenSwap", {erase(0, 3), swap(0, 1)}, "ED"},
                {"SwapThenEraseEverything", {swap(1, 2), erase(0, 5)}, ""},
            };
        }
        static std::vector<RowOrder> withNewValues()
        {
            using namespace RowChanges;
            return {
                {"ChangeThenSwapIt", {change(1, 'x'), swap(1, 4)}, "AECDx"},
                {"SwapThenChangeOneOfThem", {swap(1, 4), change(1, 'x')}, "AxCDB"},
                {"SwapThenChangeBoth", {swap(1, 4), change(1, 'x'), change(4, 'y')}, "AxCDy"},
                {"ChangeBothThenSwap", {change(0, 'x'), change(4, 'y'), swap(0, 4)}, "yBCDx"},
                {"ChangeThenMoveOverIt", {change(2, 'x'), move(0, 4)}, "BxDEA"},
                {"MoveThenChangeIt", {move(0, 4), change(4, 'x')}, "BCDEx"},
                {"MoveThenChangeItsOldPlace", {move(0, 4), change(0, 'x')}, "xCDEA"},
                {"ChangeBetweenTwoMoves", {move(0, 2), change(2, 'x'), move(2, 0)}, "xBCDE"},
                {"MoveBetweenTwoChanges", {change(0, 'x'), move(0, 2), change(0, 'y'), move(0, 4)}, "CxDEy"},
                {"EditThenSwapIt", {edit(1, 'x'), swap(1, 4)}, "AECDx"},
                {"SwapThenEditOneOfThem", {swap(1, 4), edit(4, 'x')}, "AECDx"},
                {"EditThenMoveOverIt", {edit(3, 'x'), move(4, 0)}, "EABCx"},
                {"MoveThenEditAnother", {move(4, 0), edit(1, 'x')}, "ExBCD"},
            };
        }
        static std::vector<RowOrder> withEverything()
        {
            using namespace RowChanges;
            return {
                {"PushEraseMoveChange", {pushBack('x'), erase(0), move(4, 0), change(1, 'y')}, "xyCDE"},
                {"MoveInsertSwapErase", {move(4, 0), insert(1, "x"), swap(0, 5), erase(2)}, "DxBCE"},
                {"SwapEraseSwapInsertMove", {swap(0, 2), erase(1), swap(1, 3), insert(0, "x"), move(4, 0)}, "AxCED"},
                {"PopPushSwap", {popBack(), pushBack('x'), swap(4, 0)}, "xBCDA"},
                {"EraseInsertMoveErase", {erase(4), insert(2, "xy"), move(2, 5), erase(0)}, "ByCDx"},
                {"InsertChangeSwapEraseMovePop",
                 {insert(0, "x"), change(3, 'y'), swap(1, 5), erase(2), move(4, 0), popBack()},
                 "AxEy"},
                {"EditMoveShrinkSwapGrow", {edit(0, 'x'), move(0, 3), resize(4), swap(0, 3), resize(5, 'y')}, "xCDBy"},
                {"MoveEraseMoveEraseMove", {move(0, 4), erase(0), move(3, 0), erase(1), move(2, 0)}, "EAD"},
                {"SwapPushSwapPushSwap", {swap(0, 1), pushBack('x'), swap(0, 5), pushBack('y'), swap(0, 6)}, "yACDEBx"},
            };
        }
        static std::vector<RowOrder> withAssignments()
        {
            using namespace RowChanges;
            return {
                {"AssignThenSwap", {assign("ABC"), swap(0, 2)}, "CBA", false},
                {"SwapThenAssign", {swap(0, 4), assign("ABC")}, "ABC", false},
                {"MoveThenAssignALongerList", {move(0, 4), assign("ABCDEFG")}, "ABCDEFG", false},
                {"MoveAssignMove", {move(4, 0), assign("ABC"), move(0, 2)}, "BCA", false},
                {"AssignPushSwapErase", {assign("AB"), pushBack('x'), swap(0, 2), erase(1)}, "xA", false},
                {"MoveThenClear", {move(4, 0), clear()}, "", false},
                {"ClearPushPushSwap", {clear(), pushBack('x'), pushBack('y'), swap(0, 1)}, "yx", false},
                {"SwapClearPushMove", {swap(1, 2), clear(), insert(0, "xyz"), move(0, 2)}, "yzx", false},
            };
        }
    };

    TEST_P(TestRangeMoveOrders, PageHasTheRowsWhereverItIsUpdated)
    {
        auto const& order = GetParam();
        EXPECT_TRUE(orderWorks("ABCDE", order.changes, order.keepsElements));
        // Written by hand, so that a mistake in the changes above does not go unnoticed.
        EXPECT_TRUE(pageHas(order.expected, order.keepsElements));
    }

    constexpr auto rowOrderName = [](auto const& info) {
        return info.param.name;
    };
    INSTANTIATE_TEST_SUITE_P(
        OnlyMoves,
        TestRangeMoveOrders,
        ::testing::ValuesIn(TestRangeMoveOrders::onlyMoves()),
        rowOrderName);
    INSTANTIATE_TEST_SUITE_P(
        WithInserts,
        TestRangeMoveOrders,
        ::testing::ValuesIn(TestRangeMoveOrders::withInserts()),
        rowOrderName);
    INSTANTIATE_TEST_SUITE_P(
        WithErasures,
        TestRangeMoveOrders,
        ::testing::ValuesIn(TestRangeMoveOrders::withErasures()),
        rowOrderName);
    INSTANTIATE_TEST_SUITE_P(
        WithNewValues,
        TestRangeMoveOrders,
        ::testing::ValuesIn(TestRangeMoveOrders::withNewValues()),
        rowOrderName);
    INSTANTIATE_TEST_SUITE_P(
        WithEverything,
        TestRangeMoveOrders,
        ::testing::ValuesIn(TestRangeMoveOrders::withEverything()),
        rowOrderName);
    INSTANTIATE_TEST_SUITE_P(
        WithAssignments,
        TestRangeMoveOrders,
        ::testing::ValuesIn(TestRangeMoveOrders::withAssignments()),
        rowOrderName);

    // ---------------------------------------------------------------------------------------------------------------
    // All orders of a kind.

    TEST_F(TestRangeMoves, EverySwapAndEveryMoveInListsOfUpToSixRows)
    {
        const std::string letters = "ABCDEF";
        for (std::size_t size = 1; size <= letters.size(); ++size)
        {
            for (std::size_t from = 0; from != size; ++from)
            {
                for (std::size_t to = 0; to != size; ++to)
                {
                    ASSERT_TRUE(orderWorks(letters.substr(0, size), {RowChanges::swap(from, to)}));
                    EXPECT_EQ(renderedSinceShown(), 0u);
                    ASSERT_TRUE(orderWorks(letters.substr(0, size), {RowChanges::move(from, to)}));
                    EXPECT_EQ(renderedSinceShown(), 0u);
                }
            }
        }
    }

    TEST_F(TestRangeMoves, EveryTwoSwapsAndMovesInAListOfFourRows)
    {
        std::vector<RowChange> all;
        for (std::size_t from = 0; from != 4; ++from)
        {
            for (std::size_t to = 0; to != 4; ++to)
            {
                if (from < to)
                    all.push_back(RowChanges::swap(from, to));
                if (from != to)
                    all.push_back(RowChanges::move(from, to));
            }
        }
        for (auto const& first : all)
        {
            for (auto const& second : all)
            {
                ASSERT_TRUE(orderWorks("ABCD", {first, second}));
                EXPECT_EQ(renderedSinceShown(), 0u);
            }
        }
    }

    TEST_F(TestRangeMoves, EveryOrderOfAMoveAndTwoOtherChanges)
    {
        using namespace RowChanges;

        const std::vector<RowChange> moves{swap(0, 2), move(2, 0)};
        // No order of two of them leaves less than three rows.
        const auto others = [](char letter) {
            return std::vector<RowChange>{
                pushBack(letter),
                insert(0, std::string(1, letter)),
                insert(2, std::string(2, letter)),
                popBack(),
                erase(0),
                change(0, letter),
                edit(1, letter),
                resize(7, letter),
            };
        };
        for (auto const& moved : moves)
        {
            for (auto const& first : others('x'))
            {
                for (auto const& second : others('y'))
                {
                    ASSERT_TRUE(orderWorks("ABCDE", {moved, first, second}));
                    ASSERT_TRUE(orderWorks("ABCDE", {first, moved, second}));
                    ASSERT_TRUE(orderWorks("ABCDE", {first, second, moved}));
                }
            }
        }
    }

    TEST_F(TestRangeMoves, EveryOrderOfTwoMovesAroundAnotherChange)
    {
        using namespace RowChanges;

        const std::vector<RowChange> moves{swap(0, 3), swap(1, 2), move(0, 3), move(3, 0)};
        const std::vector<RowChange> others{
            pushBack('x'),
            insert(2, "xy"),
            popBack(),
            erase(0),
            erase(2),
            change(3, 'x'),
            edit(1, 'x'),
            resize(4),
        };
        for (auto const& first : moves)
        {
            for (auto const& other : others)
            {
                for (auto const& second : moves)
                    ASSERT_TRUE(orderWorks("ABCDE", {first, other, second}));
            }
        }
    }

    TEST_F(TestRangeMoves, RandomOrdersOfManyChanges)
    {
        std::mt19937 generator{7};
        const auto pick = [&generator](std::size_t low, std::size_t high) {
            return std::uniform_int_distribution<std::size_t>{low, high}(generator);
        };

        for (int round = 0; round != 100; ++round)
        {
            std::string expected = std::string{"ABCDEFGH"}.substr(0, pick(0, 8));
            show(expected);
            std::string description = expected;
            for (int i = 0; i != 40; ++i)
            {
                const auto size = expected.size();
                const char letter = static_cast<char>('a' + i % 26);
                const auto change = [&]() -> RowChange {
                    const auto kind = pick(0, 11);
                    if (size == 0 || kind == 0)
                        return RowChanges::pushBack(letter);
                    switch (kind)
                    {
                        case 1:
                            return RowChanges::insert(pick(0, size), std::string(pick(1, 3), letter));
                        case 2:
                        {
                            const auto low = pick(0, size - 1);
                            return RowChanges::erase(low, pick(1, std::min<std::size_t>(3, size - low)));
                        }
                        case 3:
                            return RowChanges::popBack();
                        case 4:
                            return RowChanges::change(pick(0, size - 1), letter);
                        case 5:
                            return RowChanges::edit(pick(0, size - 1), letter);
                        case 6:
                            return RowChanges::resize(pick(size - std::min<std::size_t>(2, size), size + 2), letter);
                        case 7:
                        case 8:
                            return RowChanges::swap(pick(0, size - 1), pick(0, size - 1));
                        default:
                            return RowChanges::move(pick(0, size - 1), pick(0, size - 1));
                    }
                }();
                change.apply(rows_);
                change.expect(expected);
                description += ", " + change.name;
                if (pick(0, 4) == 0)
                {
                    sync();
                    description += ", sync";
                    ASSERT_TRUE(pageHas(expected)) << description;
                }
            }
            sync();
            ASSERT_TRUE(pageHas(expected)) << description;
        }
    }

    // ---------------------------------------------------------------------------------------------------------------
    // What is rendered, and when.

    TEST_F(TestRangeMoves, NothingMovesOnThePageBeforeTheUpdate)
    {
        show("ABCDE");
        rows_.swap(0, 4);
        rows_.move(1, 3);
        EXPECT_EQ(shownLetters(plain_), "ABCDE");
        sync();
        EXPECT_TRUE(pageHas("ECDBA"));
    }

    TEST_F(TestRangeMoves, OnlyNewAndChangedRowsAreRendered)
    {
        show("ABCDE");
        rows_.push_back("x");
        rows_.swap(5, 0);
        rows_.move(3, 1);
        sync();
        EXPECT_TRUE(pageHas("xDBCEA"));
        EXPECT_EQ(renderedSinceShown(), 2u); // once in each of the two places

        rows_.erase(rows_.cbegin());
        rows_.swap(0, 4);
        sync();
        EXPECT_TRUE(pageHas("ABCED"));
        EXPECT_EQ(renderedSinceShown(), 2u);
    }

    TEST_F(TestRangeMoves, AssignedListIsRenderedOnceWhenItsRowsMove)
    {
        show("ABCDE");
        rows_ = RowChanges::toRows("xyz");
        rows_.swap(0, 2);
        rows_.move(0, 1);
        sync();
        EXPECT_TRUE(pageHas("yzx"));
        EXPECT_EQ(renderedSinceShown(), 6u); // three rows in each of the two places
    }

    TEST_F(TestRangeMoves, SortingWithMovesRendersNothing)
    {
        show("DBFAEC");
        auto const& list = rows_.value();
        for (std::size_t i = 0; i != list.size(); ++i)
        {
            const auto smallest = std::min_element(list.begin() + static_cast<std::ptrdiff_t>(i), list.end());
            rows_.move(static_cast<std::size_t>(smallest - list.begin()), i);
        }
        sync();
        EXPECT_TRUE(pageHas("ABCDEF"));
        EXPECT_EQ(renderedSinceShown(), 0u);
    }

    TEST_F(TestRangeMoves, MoveOntoItselfDoesNotUpdate)
    {
        show("ABC");
        int updates = 0;
        listen(rows_, [&updates](std::vector<std::string> const&) {
            ++updates;
        });
        rows_.swap(1, 1);
        rows_.move(2, 2);
        sync();
        EXPECT_EQ(updates, 0);
        rows_.swap(0, 2);
        rows_.move(0, 1);
        sync();
        EXPECT_EQ(updates, 1);
        EXPECT_TRUE(pageHas("BCA"));
    }

    TEST_F(TestRangeMoves, ListenerOfAnotherValueCanMoveRowsDuringAnUpdate)
    {
        show("ABCDE");
        Observed<int> trigger{0};
        listen(trigger, [this](int) {
            rows_.swap(0, 4);
            rows_.move(1, 2);
        });

        trigger = 1;
        sync();
        EXPECT_TRUE(pageHas("ECBDA"));
        EXPECT_EQ(renderedSinceShown(), 0u);

        // The list has a change of its own in the same update.
        rows_.push_back("x");
        trigger = 2;
        sync();
        EXPECT_TRUE(pageHas("ABCDEx"));
        EXPECT_EQ(renderedSinceShown(), 2u);
    }

    TEST_F(TestRangeMoves, IndexOfAMovedRowIsTheOneItWasRenderedWith)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Nui::val parent;
        Rows rows{RowChanges::toRows("ABC")};
        render(body{reference = parent}(range(rows), [](long long index, auto const& row) {
            return div{}(row + std::to_string(index));
        }));
        rows.swap(0, 2);
        sync();
        EXPECT_EQ(shownLetters(parent), "C2B1A0");
    }

    // ---------------------------------------------------------------------------------------------------------------
    // Other lists, other places.

    TEST_F(TestRangeMoves, RangeThatIsAttachedBetweenChangesShowsTheSameRows)
    {
        using Nui::Elements::div;
        using namespace Nui::Attributes;
        using namespace RowChanges;

        const std::vector<RowChange> changes{
            swap(0, 2),
            move(2, 0),
            pushBack('x'),
            insert(1, "y"),
            erase(1),
            change(1, 'z'),
            edit(0, 'w'),
        };
        for (auto const& before : changes)
        {
            for (auto const& after : changes)
            {
                show("ABCD");
                std::string expected = "ABCD";
                before.apply(rows_);
                before.expect(expected);

                // Has the changed rows already, the other two places do not.
                Nui::val late;
                auto host = std::static_pointer_cast<Dom::Element>(host_.lock());
                host->appendElement(div{reference = late}(range(rows_), rowRenderer()));
                after.apply(rows_);
                after.expect(expected);
                sync();
                ASSERT_TRUE(pageHas(expected)) << before.name << ", attached, " << after.name;
                ASSERT_EQ(shownLetters(late), expected) << before.name << ", attached, " << after.name;
                host->clearChildren();
            }
        }
    }

    TEST_F(TestRangeMoves, DequeAndStringCanMoveRows)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Nui::val dequeParent;
        Nui::val stringParent;
        int rendered = 0;
        Observed<std::deque<std::string>> deque{std::deque<std::string>{"A", "B", "C", "D"}};
        Observed<std::string> string{std::string{"ABCD"}};
        const auto renderer = [&rendered](long long, auto const& row) {
            ++rendered;
            return div{}(std::string{} + row);
        };
        render(
            body{}(
                div{reference = dequeParent}(range(deque), renderer),
                div{reference = stringParent}(range(string), renderer)));
        rendered = 0;

        const auto change = [](auto& rows) {
            rows.swap(0, 3);
            rows.move(1, 2);
            rows.pop_back();
            rows.swap(0, 1);
        };
        change(deque);
        change(string);
        sync();
        EXPECT_EQ(shownLetters(dequeParent), "CDB");
        EXPECT_EQ(shownLetters(stringParent), "CDB");
        EXPECT_EQ(rendered, 0);
    }

    template <typename T>
    concept CanMoveRows = requires(T& list) {
        list.swap(0, 1);
        list.move(0, 1);
    };

    TEST_F(TestRangeMoves, OnlyListsWithAnIndexCanMoveRows)
    {
        static_assert(CanMoveRows<Observed<std::vector<int>>>);
        static_assert(CanMoveRows<Observed<std::deque<int>>>);
        static_assert(CanMoveRows<Observed<std::string>>);
        static_assert(!CanMoveRows<Observed<std::list<int>>>);
        static_assert(!CanMoveRows<Observed<std::set<int>>>);
    }

    TEST_F(TestRangeMoves, SwapWithAnotherContainerStillSwapsTheContent)
    {
        show("ABC");
        auto other = RowChanges::toRows("DE");
        rows_.swap(0, 2);
        rows_.swap(other);
        sync();
        EXPECT_TRUE(pageHas("DE", false));
        EXPECT_EQ(other, RowChanges::toRows("CBA"));
    }

    TEST_F(TestRangeMoves, SharedAndWeakListsCanMoveRows)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Nui::val sharedParent;
        Nui::val weakParent;
        auto rows = std::make_shared<Rows>(RowChanges::toRows("ABCD"));
        render(
            body{}(
                div{reference = sharedParent}(range(rows), rowRenderer()),
                div{reference = weakParent}(range(std::weak_ptr<Rows>{rows}), rowRenderer())));
        rendered_ = 0;

        rows->swap(0, 3);
        rows->move(0, 1);
        sync();
        EXPECT_EQ(shownLetters(sharedParent), "BDCA");
        EXPECT_EQ(shownLetters(weakParent), "BDCA");
        EXPECT_EQ(rendered_, 0u);

        rows->swap(0, 1);
        rows.reset();
        sync();
        EXPECT_EQ(shownLetters(weakParent), "BDCA");
    }

    TEST_F(TestRangeMoves, ListThatIsNotShownCanMoveRows)
    {
        Rows rows{RowChanges::toRows("ABCD")};
        rows.swap(0, 3);
        rows.move(1, 2);
        EXPECT_EQ(rows.value(), RowChanges::toRows("DCBA"));
    }

    TEST_F(TestRangeMoves, RowsBehindPointersKeepTheirObservedValuesAndRanges)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        struct Row
        {
            Observed<std::string> label;
            Rows inner;
        };
        const auto makeRow = [](std::string const& letter) {
            auto row = std::make_unique<Row>();
            row->label = letter;
            row->inner = RowChanges::toRows("12");
            return row;
        };
        Observed<std::vector<std::unique_ptr<Row>>> rows;
        for (auto const* letter : {"A", "B", "C", "D"})
            rows.value().push_back(makeRow(letter));

        Nui::val parent;
        int rendered = 0;
        render(body{reference = parent}(range(rows), [&](long long, auto const& row) {
            ++rendered;
            return div{}(div{}(row->label), div{}(range(row->inner), [](long long, auto const& inner) {
                             return div{}(inner);
                         }));
        }));
        rendered = 0;
        const auto shown = [&parent]() {
            std::string texts;
            for (std::size_t i = 0, end = parent["children"].as<Engine::Array&>().size(); i != end; ++i)
            {
                auto const row = parent["children"][i]["children"];
                texts += row[0]["textContent"].as<std::string>() + shownLetters(row[1]) + " ";
            }
            return texts;
        };

        rows.swap(0, 3);
        rows.move(1, 2);
        sync();
        EXPECT_EQ(shown(), "D12 C12 B12 A12 ");

        // Each one still belongs to its own row.
        rows.value()[0]->label = "d";
        rows.value()[3]->inner.swap(0, 1);
        rows.value()[2]->inner.push_back("3");
        rows.move(0, 3);
        sync();
        EXPECT_EQ(shown(), "C12 B123 A21 d12 ");
        EXPECT_EQ(rendered, 0);

        rows.erase(rows.cbegin() + 1);
        rows.value()[1]->label = "a";
        rows.swap(0, 2);
        sync();
        EXPECT_EQ(shown(), "d12 a21 C12 ");
        EXPECT_EQ(rendered, 0);
    }

    TEST_F(TestRangeMoves, MovedRowsWithPendingChangesOfTheirOwnCanBeRemoved)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        struct Row
        {
            Observed<std::string> label;
        };
        using PointerRows = Observed<std::vector<std::unique_ptr<Row>>>;
        struct Case
        {
            std::function<void(PointerRows&)> apply;
            std::function<void(std::string&)> expect;
        };

        // Each one brings the first row to the end.
        const std::vector<Case> moves{
            {[](auto& rows) {
                 rows.swap(0, 3);
             },
             [](auto& letters) {
                 std::swap(letters[0], letters[3]);
             }},
            {[](auto& rows) {
                 rows.move(0, 3);
             },
             [](auto& letters) {
                 letters = letters.substr(1) + letters[0];
             }},
        };
        const std::vector<Case> removals{
            {[](auto& rows) {
                 rows.pop_back();
             },
             [](auto& letters) {
                 letters.pop_back();
             }},
            {[](auto& rows) {
                 rows.erase(rows.cbegin() + 3);
             },
             [](auto& letters) {
                 letters.erase(3);
             }},
            {[](auto& rows) {
                 rows.erase(rows.cbegin() + 1, rows.cend());
             },
             [](auto& letters) {
                 letters.erase(1);
             }},
            {[](auto& rows) {
                 rows.resize(2);
             },
             [](auto& letters) {
                 letters.resize(2);
             }},
            {[](auto& rows) {
                 rows.clear();
             },
             [](auto& letters) {
                 letters.clear();
             }},
            {[](auto& rows) {
                 rows = std::vector<std::unique_ptr<Row>>{};
             },
             [](auto& letters) {
                 letters.clear();
             }},
        };
        for (auto const& move : moves)
        {
            for (auto const& removal : removals)
            {
                PointerRows rows;
                for (auto const* letter : {"A", "B", "C", "D"})
                {
                    rows.value().push_back(std::make_unique<Row>());
                    rows.value().back()->label = letter;
                }
                Nui::val parent;
                render(body{reference = parent}(range(rows), [](long long, auto const& row) {
                    return div{}(row->label);
                }));
                sync();

                for (auto const& row : rows.value())
                    row->label = row->label.value() + "'";
                std::string expected = "ABCD";
                move.apply(rows);
                move.expect(expected);
                removal.apply(rows);
                removal.expect(expected);
                sync();

                std::string changed;
                for (char letter : expected)
                    changed += std::string(1, letter) + "'";
                EXPECT_EQ(shownLetters(parent), changed);
            }
        }
    }

    TEST_F(TestRangeMoves, RangeOverAnotherListIsRenderedAnew)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Nui::val parent;
        auto other = RowChanges::toRows("XY");
        Rows rows{RowChanges::toRows("ABC")};
        render(body{reference = parent}(range(other, rows), rowRenderer()));
        std::swap(other[0], other[1]);
        rows.swap(0, 2);
        sync();
        EXPECT_EQ(shownLetters(parent), "YX");
    }

    TEST_F(TestRangeMoves, MoveOfARowThatIsNotRenderedRendersTheRangeAnew)
    {
        show("ABC");
        // Behind Nui's back, so the page has one row less than the list.
        rows_.value().push_back("D");
        rows_.swap(0, 3);
        sync();
        EXPECT_TRUE(pageHas("DBCA", false));
    }

    TEST_F(TestRangeMoves, ContextKeepsMovesInOrderAndForgetsThemOnReset)
    {
        using Result = RangeEventContext::InsertResult;
        using Moves = std::vector<std::pair<long, long>>;

        RangeEventContext context;
        EXPECT_FALSE(context.moveNotify());
        EXPECT_EQ(context.insertModificationRange(1l, 4l, RangeOperationType::Move), Result::Accepted);
        EXPECT_EQ(context.insertModificationRange(3l, 1l, RangeOperationType::Move), Result::Accepted);
        EXPECT_EQ(context.operationType(), RangeOperationType::Move);
        EXPECT_FALSE(context.moveNotify());
        EXPECT_FALSE(context.insertNotify());
        EXPECT_TRUE(context.eraseNotify(0l, 1l));
        EXPECT_FALSE(context.isInDefaultState());
        EXPECT_EQ(context.insertModificationRange(0l, 0l, RangeOperationType::Insert), Result::PerformAndRetry);
        EXPECT_EQ(context.takeMoves(), (Moves{{1, 4}, {3, 1}}));

        context.insertModificationRange(1l, 4l, RangeOperationType::Move);
        context.reset();
        EXPECT_TRUE(context.takeMoves().empty());
        EXPECT_TRUE(context.isInDefaultState());

        for (auto type : {RangeOperationType::Insert, RangeOperationType::Modify, RangeOperationType::Erase})
        {
            context.insertModificationRange(0l, 0l, type);
            EXPECT_TRUE(context.moveNotify());
            EXPECT_EQ(context.insertModificationRange(1l, 2l, RangeOperationType::Move), Result::PerformAndRetry);
            context.reset();
        }

        context.performFullRangeUpdate();
        EXPECT_FALSE(context.moveNotify());
        EXPECT_EQ(context.insertModificationRange(1l, 2l, RangeOperationType::Move), Result::Accepted);
        EXPECT_TRUE(context.takeMoves().empty());
    }
}
