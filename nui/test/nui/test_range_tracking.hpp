#pragma once

#include <gtest/gtest.h>

#include "common_test_fixture.hpp"
#include "engine/global_object.hpp"
#include "engine/document.hpp"

#include <nui/event_system/listen.hpp>
#include <nui/event_system/range_event_context.hpp>

#include <algorithm>
#include <deque>
#include <functional>
#include <limits>
#include <list>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace Nui::Tests
{
    using namespace Engine;

    // Several changes to one observed container between two syncs, checked row by row against the rendered children.
    class TestRangeTracking : public CommonTestFixture
    {
      protected:
        template <template <typename...> typename ContainerT>
        static Observed<ContainerT<std::string>> makeRows(int count)
        {
            Observed<ContainerT<std::string>> rows;
            for (int row = 1; row <= count; ++row)
                rows.value().push_back(std::to_string(row));
            return rows;
        }

        /// The newest row goes to the front of a page of at most pageSize rows, the oldest drops off its back.
        static void addNewestRow(Observed<std::vector<std::string>>& rows, std::size_t pageSize, int row)
        {
            const std::vector<std::string> incoming{std::to_string(row)};
            if (rows.size() == pageSize)
            {
                rows.erase(
                    rows.cbegin() + static_cast<std::ptrdiff_t>(pageSize - 1),
                    rows.cbegin() + static_cast<std::ptrdiff_t>(pageSize));
            }
            rows.insert(rows.cbegin(), incoming.begin(), incoming.end());
        }

        template <template <typename...> typename ContainerT>
        static void rowParityTest(Observed<ContainerT<std::string>> const& rows, Nui::val const& parent)
        {
            ASSERT_EQ(parent["children"]["length"].as<long long>(), static_cast<long long>(rows.size()));
            for (std::size_t index = 0; index < rows.size(); ++index)
                EXPECT_EQ(parent["children"][index]["textContent"].as<std::string>(), rows.value()[index]) << index;
        }

        template <typename NodeT>
        static long subtreeHigh(NodeT const* node)
        {
            if (node == nullptr)
                return std::numeric_limits<long>::min();
            return std::max({node->interval()->high(), subtreeHigh(node->left()), subtreeHigh(node->right())});
        }
    };

    // Rows behind pointers with a value of their own that their element shows. The values outlive the rows here, so
    // that an element that is updated after its row is gone can be counted instead of reading freed memory.
    class TestRangeOwnedRows : public TestRangeTracking
    {
      protected:
        struct Label
        {
            Observed<std::string> text;
            bool rowExists = true;
            std::function<void()> onDestroy{};
        };
        struct Row
        {
            explicit Row(Label& label)
                : label{&label}
            {}
            Row(Row const&) = delete;
            Row(Row&&) = delete;
            Row& operator=(Row const&) = delete;
            Row& operator=(Row&&) = delete;
            ~Row()
            {
                if (label->onDestroy)
                    label->onDestroy();
                label->rowExists = false;
            }
            Label* label;
        };
        using Rows = Observed<std::vector<std::unique_ptr<Row>>>;

        std::unique_ptr<Row> makeRow()
        {
            auto& label = labels_.emplace_back();
            label.text = std::to_string(labels_.size());
            return std::make_unique<Row>(label);
        }

        void fillAndRender(Rows& rows, int count)
        {
            using Nui::Elements::body;
            using Nui::Elements::div;
            using namespace Nui::Attributes;

            for (int i = 0; i != count; ++i)
                rows.value().push_back(makeRow());
            const auto show = [&](Nui::val& parent, int& rendered) {
                return div{reference = parent}(
                    range(rows).before(div{}("<")).after(div{}(">")), [this, &rendered](long long, auto const& row) {
                        ++rendered;
                        return div{}(observe(row->label->text), [this, label = row->label]() {
                            if (!label->rowExists)
                                ++updatedWithoutRow_;
                            return label->text.value();
                        });
                    });
            };
            render(body{}(show(parent_, rendered_), show(otherParent_, otherRendered_)));
            globalEventContext.executeActiveEventsImmediately();
            rendered_ = 0;
            otherRendered_ = 0;
        }

        static void changeEveryLabel(Rows& rows)
        {
            for (auto const& row : rows.value())
                row->label->text += "'";
        }

        /// Both places show the rows of the list, and no element was updated after its row was gone.
        void expectShown(Rows const& rows)
        {
            std::string expected = "<";
            for (auto const& row : rows.value())
                expected += row->label->text.value();
            expected += ">";
            EXPECT_EQ(getChildrenBodyTextConcat(parent_), expected);
            EXPECT_EQ(getChildrenBodyTextConcat(otherParent_), expected);
            EXPECT_EQ(updatedWithoutRow_, 0);
            EXPECT_EQ(rendered_, otherRendered_);
        }

      protected:
        std::deque<Label> labels_{};
        Nui::val parent_{};
        Nui::val otherParent_{};
        int rendered_{0};
        int otherRendered_{0};
        int updatedWithoutRow_{0};
    };

    TEST_F(TestRangeTracking, FillingAnEmptyPageWithoutSyncThenEraseAtBackAndInsertAtFrontWorks)
    {
        Nui::val parent;
        Observed<std::vector<std::string>> rows;
        rangeTextBodyRender(rows, parent);

        for (int row = 1; row <= 6; ++row)
            addNewestRow(rows, 4, row);

        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent);
    }

    TEST_F(TestRangeTracking, BurstOfTwoThousandRowsOnPageOfHundredWithoutSyncWorks)
    {
        Nui::val parent;
        Observed<std::vector<std::string>> rows;
        rangeTextBodyRender(rows, parent);

        for (int row = 1; row <= 2000; ++row)
            addNewestRow(rows, 100, row);

        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent);
    }

    TEST_F(TestRangeTracking, BurstOfTwoThousandRowsWithSyncAfterEveryRowWorks)
    {
        Nui::val parent;
        Observed<std::vector<std::string>> rows;
        rangeTextBodyRender(rows, parent);

        for (int row = 1; row <= 2000; ++row)
        {
            addNewestRow(rows, 100, row);
            globalEventContext.executeActiveEventsImmediately();
        }
        rowParityTest(rows, parent);
    }

    TEST_F(TestRangeTracking, EraseOverTheEndOfAPendingInsertThatStartsLeftOfItWorks)
    {
        Nui::val parent;
        auto rows = makeRows<std::vector>(26);
        rangeTextBodyRender(rows, parent);
        rowParityTest(rows, parent);

        const std::vector<std::string> incoming{"a", "b", "c", "d"};
        rows.insert(rows.cbegin() + 3, incoming.begin(), incoming.end());
        rows.erase(rows.cbegin() + 5, rows.cbegin() + 10);

        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent);
    }

    TEST_F(TestRangeTracking, EraseOfOnlyPendingRowsThenInsertWorks)
    {
        Nui::val parent;
        auto rows = makeRows<std::vector>(4);
        rangeTextBodyRender(rows, parent);

        rows.push_back("a");
        rows.push_back("b");
        rows.erase(rows.cbegin() + 4, rows.cend());
        rows.insert(rows.cbegin(), "c");

        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent);
    }

    TEST_F(TestRangeTracking, DifferentChangesAfterAPendingAssignmentAreRenderedOnce)
    {
        Nui::val parent;
        auto rows = makeRows<std::vector>(1);
        rangeTextBodyRender(rows, parent);

        rows = std::vector<std::string>{"a", "b"};
        rows[0] = "modified";
        rows.push_back("c");
        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent);

        rows = std::vector<std::string>{"a", "b"};
        rows.push_back("c");
        rows.erase(rows.cbegin());
        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent);

        rows = std::vector<std::string>{"a", "b"};
        rows.erase(rows.cbegin());
        rows.push_back("c");
        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent);
    }

    TEST_F(TestRangeTracking, InsertAfterPendingModificationRendersTheModifiedRow)
    {
        Nui::val parent;
        auto rows = makeRows<std::vector>(10);
        rangeTextBodyRender(rows, parent);

        rows[5] = "modified";
        rows.insert(rows.cbegin(), "new");

        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent);
    }

    TEST_F(TestRangeTracking, PushFrontAfterPendingModificationRendersTheModifiedRow)
    {
        Nui::val parent;
        auto rows = makeRows<std::deque>(10);
        rangeTextBodyRender(rows, parent);

        rows[2] = "modified";
        rows[7] = "modified";
        rows.push_front("new");

        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent);
    }

    TEST_F(TestRangeTracking, ShiftedPendingInsertsKeepTheMaxOfEverySubtree)
    {
        RangeEventContext context;
        for (long position : {10L, 20L, 30L, 40L, 50L, 60L, 70L})
            context.insertModificationRange(position, position, RangeOperationType::Insert);
        context.insertModificationRange(35L, 35L, RangeOperationType::Insert);

        for (auto it = context.begin(); it != context.end(); ++it)
            EXPECT_GE(it.node()->max(), subtreeHigh(it.node())) << *it;
    }

    TEST_F(TestRangeTracking, RandomPendingInsertsKeepTheMaxOfEverySubtree)
    {
        std::mt19937 generator{7};
        for (int round = 0; round != 100; ++round)
        {
            RangeEventContext context;
            long size = 20;
            for (int insert = 0; insert != 30; ++insert)
            {
                const auto low = std::uniform_int_distribution<long>{0, size}(generator);
                const auto count = std::uniform_int_distribution<long>{1, 3}(generator);
                context.insertModificationRange(low, low + count - 1, RangeOperationType::Insert);
                size += count;
                for (auto it = context.begin(); it != context.end(); ++it)
                    ASSERT_GE(it.node()->max(), subtreeHigh(it.node())) << *it << " in round " << round;
            }
        }
    }

    TEST_F(TestRangeTracking, InsertInsideAPendingInsertRendersEachRowOnce)
    {
        Nui::val parent;
        auto rows = makeRows<std::vector>(4);
        rangeTextBodyRender(rows, parent);

        const std::vector<std::string> first{"a", "b", "c"};
        rows.insert(rows.cbegin() + 1, first.begin(), first.end());
        rows.insert(rows.cbegin() + 2, "d");

        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent);
    }

    TEST_F(TestRangeTracking, InsertRightAfterAPendingInsertRendersEachRowOnce)
    {
        Nui::val parent;
        auto rows = makeRows<std::vector>(4);
        rangeTextBodyRender(rows, parent);

        const std::vector<std::string> first{"a", "b"};
        rows.insert(rows.cbegin() + 1, first.begin(), first.end());
        rows.insert(rows.cbegin() + 3, "c");
        rows.insert(rows.cbegin() + 6, "d");

        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent);
    }

    TEST_F(TestRangeTracking, LongerInsertAtThePositionOfAPendingInsertRendersEachRowOnce)
    {
        Nui::val parent;
        auto rows = makeRows<std::vector>(10);
        rangeTextBodyRender(rows, parent);

        rows.insert(rows.cbegin() + 5, "x");
        rows.insert(rows.cbegin(), "a");
        const std::vector<std::string> second{"b", "c"};
        rows.insert(rows.cbegin(), second.begin(), second.end());

        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent);
    }

    TEST_F(TestRangeTracking, RandomPendingInsertsTrackEveryNewRowOnce)
    {
        std::mt19937 generator{11};
        for (int round = 0; round != 100; ++round)
        {
            RangeEventContext context;
            // true for the rows that are pending inserts.
            std::vector<bool> pending(20, false);
            for (int insert = 0; insert != 30; ++insert)
            {
                const auto low = std::uniform_int_distribution<long>{0, static_cast<long>(pending.size())}(generator);
                const auto count = std::uniform_int_distribution<long>{1, 3}(generator);
                context.insertModificationRange(low, low + count - 1, RangeOperationType::Insert);
                pending.insert(pending.begin() + low, static_cast<std::size_t>(count), true);

                std::vector<int> tracked(pending.size(), 0);
                for (auto const& range : context)
                {
                    ASSERT_LE(0, range.low()) << range << " in round " << round;
                    ASSERT_LT(range.high(), static_cast<long>(pending.size())) << range << " in round " << round;
                    for (auto row = range.low(); row <= range.high(); ++row)
                        ++tracked[static_cast<std::size_t>(row)];
                }
                for (std::size_t row = 0; row != pending.size(); ++row)
                    ASSERT_EQ(tracked[row], pending[row] ? 1 : 0) << "row " << row << " in round " << round;
            }
        }
    }

    TEST_F(TestRangeTracking, ShrinkingResizeAfterPendingPushBacksStaysInBounds)
    {
        Nui::val parent;
        auto rows = makeRows<std::vector>(2);
        rangeTextBodyRender(rows, parent);

        for (auto const* text : {"a", "b", "c"})
            rows.push_back(text);
        rows.resize(2);

        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent);
    }

    TEST_F(TestRangeTracking, ShrinkingResizeWithFillValueAfterPendingPushBacksStaysInBounds)
    {
        Nui::val parent;
        auto rows = makeRows<std::vector>(2);
        rangeTextBodyRender(rows, parent);

        for (auto const* text : {"a", "b", "c"})
            rows.push_back(text);
        rows.resize(3, "fill");

        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent);
    }

#ifndef NDEBUG
    TEST_F(TestRangeTracking, ChangeThatTheTrackingCannotTakeIsReported)
    {
        auto rows = makeRows<std::vector>(4);
        auto context = std::make_shared<RangeEventContext>();
        rows.attachReaderContext(context);

        // Without the registered after effect, a flush no longer resets the tracked ranges.
        globalEventContext.reset();
        rows.push_back("a");

        EXPECT_THROW(rows[0] = "b", std::runtime_error);
    }
#endif

    // Changes through value() are not observed: the tracked change that follows does not fit the rendered rows.
    TEST_F(TestRangeTracking, ModificationOfARowThatIsNotRenderedRendersTheRangeAnew)
    {
        Nui::val parent;
        auto rows = makeRows<std::vector>(4);
        rangeTextBodyRender(rows, parent);

        rows.value().push_back("untracked");
        rows[4] = "modified";

        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent);
    }

    TEST_F(TestRangeTracking, EraseOfARowThatIsNotRenderedRendersTheRangeAnew)
    {
        Nui::val parent;
        auto rows = makeRows<std::vector>(4);
        rangeTextBodyRender(rows, parent);

        rows.value().push_back("untracked");
        rows.erase(rows.cbegin() + 4);

        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent);
    }

    TEST_F(TestRangeTracking, InsertOfARowThatIsGoneRendersTheRangeAnew)
    {
        Nui::val parent;
        auto rows = makeRows<std::vector>(4);
        rangeTextBodyRender(rows, parent);

        rows.push_back("a");
        rows.value().pop_back();

        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent);
    }

    TEST_F(TestRangeTracking, InsertAtTheEndOfARangeWithPrefixAndPostfixKeepsTheRenderedRows)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Nui::val parent;
        auto rows = makeRows<std::vector>(4);
        render(body{reference = parent}(
            range(rows).before(div{}("prefix")).after(div{}("postfix1"), div{}("postfix2")),
            [](long long, auto const& row) {
                return div{}(row);
            }));
        // Rendering the range anew would replace the marked children.
        for (int child = 1; child <= 4; ++child)
            parent["children"][child].set("marker", Nui::val{true});

        rows.push_back("a");
        globalEventContext.executeActiveEventsImmediately();

        ASSERT_EQ(parent["children"]["length"].as<long long>(), 8);
        EXPECT_EQ(parent["children"][0]["textContent"].as<std::string>(), "prefix");
        for (int row = 0; row != 5; ++row)
            EXPECT_EQ(parent["children"][row + 1]["textContent"].as<std::string>(), rows.value()[row]) << row;
        EXPECT_EQ(parent["children"][6]["textContent"].as<std::string>(), "postfix1");
        EXPECT_EQ(parent["children"][7]["textContent"].as<std::string>(), "postfix2");
        for (int child = 1; child <= 4; ++child)
            EXPECT_TRUE(parent["children"][child].hasOwnProperty("marker")) << child;
    }

    TEST_F(TestRangeTracking, StringEraseOfACountInTheMiddleUpdatesView)
    {
        Nui::val parent;
        Observed<std::string> text{"ABCDEFGH"};
        rangeTextBodyRender(text, parent);

        text.erase(2, 3);

        globalEventContext.executeActiveEventsImmediately();
        textBodyParityTest(text, parent);
    }

    TEST_F(TestRangeTracking, StringEraseOfACountPastTheEndUpdatesView)
    {
        Nui::val parent;
        Observed<std::string> text{"ABCDEFGH"};
        rangeTextBodyRender(text, parent);

        text.erase(5, 10);
        text.erase(5, 2);

        globalEventContext.executeActiveEventsImmediately();
        textBodyParityTest(text, parent);
    }

    TEST_F(TestRangeTracking, InsertAfterPendingEraseWorksInARangeAttachedInBetween)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Nui::val parent1;
        Nui::val parent2;
        std::weak_ptr<Dom::BasicElement> host;
        auto rows = makeRows<std::vector>(4);
        auto renderer = [](long long, auto const& row) {
            return div{}(row);
        };
        render(body{}(div{reference = parent1}(range(rows), renderer), div{reference = host}()));

        rows.erase(rows.cbegin());
        std::static_pointer_cast<Dom::Element>(host.lock())->appendElement(
            div{reference = parent2}(range(rows), renderer));
        rows.push_back("new");

        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent1);
        rowParityTest(rows, parent2);
    }

    TEST_F(TestRangeTracking, EraseAfterPendingModificationWorksInARangeAttachedInBetween)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Nui::val parent1;
        Nui::val parent2;
        std::weak_ptr<Dom::BasicElement> host;
        auto rows = makeRows<std::vector>(6);
        auto renderer = [](long long, auto const& row) {
            return div{}(row);
        };
        render(body{}(div{reference = parent1}(range(rows), renderer), div{reference = host}()));

        rows[1] = "modified";
        std::static_pointer_cast<Dom::Element>(host.lock())->appendElement(
            div{reference = parent2}(range(rows), renderer));
        rows.erase(rows.cbegin() + 3);

        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent1);
        rowParityTest(rows, parent2);
    }

    TEST_F(TestRangeTracking, ModificationThroughAReferenceAfterPendingInsertWorksInARangeAttachedInBetween)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Nui::val parent1;
        Nui::val parent2;
        std::weak_ptr<Dom::BasicElement> host;
        auto rows = makeRows<std::vector>(4);
        auto renderer = [](long long, auto const& row) {
            return div{}(row);
        };
        render(body{}(div{reference = parent1}(range(rows), renderer), div{reference = host}()));

        rows.push_back("new");
        std::static_pointer_cast<Dom::Element>(host.lock())->appendElement(
            div{reference = parent2}(range(rows), renderer));
        // get() tracks the modification before the row changes.
        rows[1].get() = "modified";

        globalEventContext.executeActiveEventsImmediately();
        rowParityTest(rows, parent1);
        rowParityTest(rows, parent2);
    }

    TEST_F(TestRangeTracking, RandomChangesBetweenSyncsRenderEveryRow)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Nui::val parent;
        std::weak_ptr<Dom::BasicElement> weakHost;
        // Ranges attached during a round, a deque keeps the references stable.
        std::deque<Nui::val> attachedParents;
        // The mocked DOM knows the length of the children only after the first child was added.
        auto rows = makeRows<std::vector>(1);
        auto renderer = [](long long, auto const& row) {
            return div{}(row);
        };
        render(body{}(div{reference = parent}(range(rows), renderer), div{reference = weakHost}()));
        auto host = std::static_pointer_cast<Dom::Element>(weakHost.lock());

        std::mt19937 generator{3};
        const auto pick = [&generator](long low, long high) {
            return std::uniform_int_distribution<long>{low, high}(generator);
        };
        const auto rendered = [](Nui::val const& rangeParent) {
            std::string texts;
            for (long long i = 0, end = rangeParent["children"]["length"].as<long long>(); i != end; ++i)
                texts += rangeParent["children"][i]["textContent"].as<std::string>() + "|";
            return texts;
        };
        const auto syncAndCompare = [&](int round, int change) {
            globalEventContext.executeActiveEventsImmediately();
            std::string expected;
            for (auto const& row : rows.value())
                expected += row + "|";
            EXPECT_EQ(rendered(parent), expected) << "round " << round << ", change " << change;
            for (auto const& attached : attachedParents)
                EXPECT_EQ(rendered(attached), expected) << "attached range, round " << round << ", change " << change;
        };

        int next = 0;
        for (int round = 0; round != 300 && !HasFailure(); ++round)
        {
            std::vector<std::string> initial;
            for (auto count = pick(0, 8); count != 0; --count)
                initial.push_back(std::to_string(next++));
            rows = std::move(initial);
            host->clearChildren();
            attachedParents.clear();
            syncAndCompare(round, -1);

            for (int change = 0; change != 40 && !HasFailure(); ++change)
            {
                const auto size = static_cast<long>(rows.size());
                switch (pick(0, 9))
                {
                    case 0:
                    {
                        std::vector<std::string> incoming;
                        for (auto count = pick(1, 3); count != 0; --count)
                            incoming.push_back(std::to_string(next++));
                        rows.insert(rows.cbegin() + pick(0, size), incoming.begin(), incoming.end());
                        break;
                    }
                    case 1:
                        rows.insert(rows.cbegin(), std::to_string(next++));
                        break;
                    case 2:
                        rows.push_back(std::to_string(next++));
                        break;
                    case 3:
                        if (size != 0)
                        {
                            const auto low = pick(0, size - 1);
                            rows.erase(rows.cbegin() + low, rows.cbegin() + std::min(size, low + pick(1, 3)));
                        }
                        break;
                    case 4:
                        rows.pop_back();
                        break;
                    case 5:
                        if (size != 0)
                            rows[static_cast<std::size_t>(pick(0, size - 1))] = std::to_string(next++);
                        break;
                    case 6:
                        if (size != 0)
                            rows[static_cast<std::size_t>(pick(0, size - 1))].get() = std::to_string(next++);
                        break;
                    case 7:
                        rows.resize(static_cast<std::size_t>(std::max(0L, size + pick(-3, 3))));
                        break;
                    case 8:
                        if (size != 0 && attachedParents.size() < 2)
                        {
                            attachedParents.emplace_back();
                            host->appendElement(div{reference = attachedParents.back()}(range(rows), renderer));
                        }
                        break;
                    default:
                        syncAndCompare(round, change);
                        break;
                }
            }
            syncAndCompare(round, 40);
        }
    }

    TEST_F(TestRangeTracking, TakenRangesRequireAFullUpdateUntilTheyAreRendered)
    {
        RangeEventContext context;
        context.insertModificationRange(1l, 2l, RangeOperationType::Insert);

        const auto ranges = context.takeTrackedRanges();

        ASSERT_NE(ranges.begin(), ranges.end());
        EXPECT_EQ(ranges.begin()->low(), 1);
        EXPECT_EQ(ranges.begin()->high(), 2);
        EXPECT_TRUE(context.isInDefaultState());
        EXPECT_TRUE(context.isFullRangeUpdate());

        context.reset();
        EXPECT_FALSE(context.isFullRangeUpdate());
    }

    TEST_F(TestRangeTracking, ModificationsMoveUpWithTheirRowsWhenOthersAreErased)
    {
        RangeEventContext context;
        for (auto const& [low, high] : {std::pair{1l, 5l}, {8l, 8l}, {10l, 11l}, {14l, 15l}})
            context.insertModificationRange(low, high, RangeOperationType::Modify);

        // Inside of one, over the end of one and the start of the next, a whole one, and behind all of them.
        for (auto const& [low, high] : {std::pair{3l, 4l}, {6l, 8l}, {7l, 7l}, {12l, 12l}})
        {
            EXPECT_FALSE(context.eraseNotify(low, high));
            EXPECT_EQ(
                context.insertModificationRange(low, high, RangeOperationType::Erase),
                RangeEventContext::InsertResult::Accepted);
        }
        EXPECT_TRUE(context.insertNotify());

        const auto modifications = context.takeModificationsAfterErase();
        ASSERT_EQ(modifications.size(), 3u);
        EXPECT_EQ(modifications[0], (Nui::Detail::RangeStateInterval<long>{1, 3}));
        EXPECT_EQ(modifications[1], (Nui::Detail::RangeStateInterval<long>{6, 6}));
        EXPECT_EQ(modifications[2], (Nui::Detail::RangeStateInterval<long>{8, 9}));
    }

    TEST_F(TestRangeTracking, ResetForgetsModificationsNextToAnErase)
    {
        RangeEventContext context;
        context.insertModificationRange(0l, 0l, RangeOperationType::Modify);
        context.insertModificationRange(2l, 2l, RangeOperationType::Erase);
        EXPECT_TRUE(context.hasModifications());

        context.reset();

        EXPECT_FALSE(context.hasModifications());
        EXPECT_TRUE(context.isInDefaultState());
    }

    TEST_F(TestRangeTracking, DelayedListenerCanChangeARowWhileAPendingRowIsErased)
    {
        Nui::val parent;
        Observed<int> trigger{0};
        auto rows = makeRows<std::vector>(3);
        rangeTextBodyRender(rows, parent);
        const auto remover = smartListen(trigger, [&rows](int) {
            rows[0] = "changed";
        });

        rows.push_back("4");
        trigger = 1;
        // Applies the pending row first, and the listener is called at the end of that.
        rows.pop_back();

        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(rows.value(), (std::vector<std::string>{"changed", "2", "3"}));
        rowParityTest(rows, parent);
    }

    TEST_F(TestRangeTracking, RowCanBeAssignedToItself)
    {
        Nui::val parent;
        auto rows = makeRows<std::vector>(3);
        rangeTextBodyRender(rows, parent);

        rows.push_back("4");
        rows[1] = rows.value()[1];

        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(rows.value(), (std::vector<std::string>{"1", "2", "3", "4"}));
        rowParityTest(rows, parent);
    }

    TEST_F(TestRangeOwnedRows, EveryOrderOfThreeChangesWhileEveryRowHasAPendingChange)
    {
        struct Change
        {
            std::string name;
            std::function<void(Rows&)> apply;
        };
        const auto last = [](Rows const& rows) {
            return rows.size() - 1;
        };
        const std::vector<Change> changes{
            {"replace first",
             [&](Rows& rows) {
                 rows[0] = makeRow();
             }},
            {"replace last",
             [&](Rows& rows) {
                 rows[last(rows)] = makeRow();
             }},
            {"replace last through reference",
             [&](Rows& rows) {
                 *rows[last(rows)] = makeRow();
             }},
            {"replace all",
             [&](Rows& rows) {
                 for (std::size_t i = 0; i != rows.size(); ++i)
                     rows[i] = makeRow();
             }},
            {"erase first",
             [&](Rows& rows) {
                 rows.erase(rows.cbegin());
             }},
            {"erase second to last",
             [&](Rows& rows) {
                 rows.erase(rows.cend() - 2);
             }},
            {"erase last",
             [&](Rows& rows) {
                 rows.pop_back();
             }},
            {"erase last two",
             [&](Rows& rows) {
                 rows.resize(rows.size() - 2);
             }},
            {"insert first",
             [&](Rows& rows) {
                 rows.insert(rows.cbegin(), makeRow());
             }},
            {"insert last",
             [&](Rows& rows) {
                 rows.push_back(makeRow());
             }},
            {"swap first and last",
             [&](Rows& rows) {
                 rows.swap(0, last(rows));
             }},
            {"move last to first",
             [&](Rows& rows) {
                 rows.move(last(rows), 0);
             }},
        };

        for (auto const& first : changes)
        {
            for (auto const& second : changes)
            {
                for (auto const& third : changes)
                {
                    Rows rows;
                    fillAndRender(rows, 7);
                    for (auto const* change : {&first, &second, &third})
                    {
                        changeEveryLabel(rows);
                        change->apply(rows);
                    }
                    globalEventContext.executeActiveEventsImmediately();

                    expectShown(rows);
                    ASSERT_FALSE(HasFailure()) << first.name << ", " << second.name << ", " << third.name;
                }
            }
        }
    }

    // Not guaranteed: mixed changes can be applied right away, which renders more rows. Can be removed when it gets in
    // the way.
    TEST_F(TestRangeOwnedRows, OnlyNewRowsThatStayAreRendered)
    {
        struct Case
        {
            std::string name;
            std::function<void(Rows&)> apply;
            int rendered;
        };
        const std::vector<Case> cases{
            {"replace and erase the same row",
             [&](Rows& rows) {
                 rows[3] = makeRow();
                 rows.pop_back();
             },
             0},
            {"replace every row and erase all but the first",
             [&](Rows& rows) {
                 for (std::size_t i = 0; i != rows.size(); ++i)
                     rows[i] = makeRow();
                 rows.erase(rows.cbegin() + 1, rows.cend());
             },
             1},
            {"replace a row and erase one before it",
             [&](Rows& rows) {
                 rows[2] = makeRow();
                 rows.erase(rows.cbegin());
             },
             1},
            {"replace a row and erase one after it",
             [&](Rows& rows) {
                 rows[0] = makeRow();
                 rows.erase(rows.cbegin() + 2);
             },
             1},
            {"insert a row and replace another",
             [&](Rows& rows) {
                 rows.push_back(makeRow());
                 rows[0] = makeRow();
             },
             2},
        };
        for (auto const& [name, apply, rendered] : cases)
        {
            Rows rows;
            fillAndRender(rows, 4);
            apply(rows);
            globalEventContext.executeActiveEventsImmediately();
            EXPECT_EQ(rendered_, rendered) << name;
            expectShown(rows);
        }
    }

    // Not guaranteed: listen must not change observed values. Can be removed when it gets in the way.
    TEST_F(TestRangeOwnedRows, ListenerCanChangeTheListWhenAReplacedRowAppliesPendingChanges)
    {
        Rows rows;
        Observed<int> trigger{0};
        fillAndRender(rows, 3);
        // Enough rows for the list to get new memory.
        listen(trigger, [&](int) {
            for (int i = 0; i != 50; ++i)
                rows.push_back(makeRow());
        });

        rows.push_back(makeRow());
        trigger = 1;
        rows[0] = makeRow();
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(rows.size(), 54u);
        expectShown(rows);
    }

    // Not guaranteed: listen must not change observed values. Can be removed when it gets in the way.
    TEST_F(TestRangeOwnedRows, ListenerCanChangeTheListAfterARowWasReplacedAndAnotherErased)
    {
        const std::vector<std::function<void(Rows&, std::size_t)>> changes{
            [this](Rows& rows, std::size_t where) {
                rows[where] = makeRow();
            },
            [](Rows& rows, std::size_t where) {
                rows.erase(rows.cbegin() + static_cast<std::ptrdiff_t>(where));
            },
            [this](Rows& rows, std::size_t where) {
                rows.insert(rows.cbegin() + static_cast<std::ptrdiff_t>(where), makeRow());
            },
        };
        constexpr std::size_t rowCount = 4;
        for (std::size_t i = 0; i != rowCount * rowCount * (rowCount - 1) * changes.size(); ++i)
        {
            const auto replaced = i % rowCount;
            const auto erased = i / rowCount % rowCount;
            const auto changedByListener = i / rowCount / rowCount % (rowCount - 1);
            auto const& change = changes[i / rowCount / rowCount / (rowCount - 1)];

            Rows rows;
            Observed<int> trigger{0};
            fillAndRender(rows, static_cast<int>(rowCount));
            listen(trigger, [&](int) {
                change(rows, changedByListener);
            });

            trigger = 1;
            rows[replaced] = makeRow();
            rows.erase(rows.cbegin() + static_cast<std::ptrdiff_t>(erased));
            globalEventContext.executeActiveEventsImmediately();
            expectShown(rows);
            ASSERT_FALSE(HasFailure()) << "replaced " << replaced << ", erased " << erased << ", change " << i;
        }
    }

    TEST_F(TestRangeOwnedRows, RowsCanUpdateThePageWhenTheyAreDestroyed)
    {
        constexpr std::size_t rowCount = 5;
        for (std::size_t replaced = 0; replaced != rowCount; ++replaced)
        {
            for (std::size_t erased = 0; erased != rowCount; ++erased)
            {
                for (std::size_t count = 1; erased + count <= rowCount; ++count)
                {
                    Rows rows;
                    fillAndRender(rows, static_cast<int>(rowCount));
                    changeEveryLabel(rows);
                    rows[replaced] = makeRow();
                    int destroyed = 0;
                    for (std::size_t i = erased; i != erased + count; ++i)
                    {
                        rows.value()[i]->label->onDestroy = [&destroyed]() {
                            ++destroyed;
                            globalEventContext.executeActiveEventsImmediately();
                        };
                    }
                    const auto first = rows.cbegin() + static_cast<std::ptrdiff_t>(erased);
                    rows.erase(first, first + static_cast<std::ptrdiff_t>(count));

                    globalEventContext.executeActiveEventsImmediately();
                    EXPECT_EQ(destroyed, static_cast<int>(count));
                    expectShown(rows);
                    ASSERT_FALSE(HasFailure())
                        << "replaced " << replaced << ", erased " << count << " rows from " << erased;
                }
            }
        }
    }

    TEST_F(TestRangeOwnedRows, EveryWayToReplaceTheListShowsTheNewRows)
    {
        using List = std::vector<std::unique_ptr<Row>>;
        using Base = ModifiableObserved<List>;
        const auto newRows = [this]() {
            List list;
            list.push_back(makeRow());
            list.push_back(makeRow());
            return list;
        };
        const std::vector<std::pair<std::string, std::function<void(Rows&)>>> ways{
            {"assignment",
             [&](Rows& rows) {
                 rows = newRows();
             }},
            {"assignChecked",
             [&](Rows& rows) {
                 rows.assignChecked(newRows());
             }},
            {"assignWithoutUpdate, then an update",
             [&](Rows& rows) {
                 rows.assignWithoutUpdate(newRows());
                 rows.updateNow();
             }},
            {"assignWithoutUpdate, then an insert",
             [&](Rows& rows) {
                 auto list = newRows();
                 auto last = std::move(list.back());
                 list.pop_back();
                 rows.assignWithoutUpdate(std::move(list));
                 rows.push_back(std::move(last));
             }},
            {"assignment of another observed list",
             [&](Rows& rows) {
                 Rows other;
                 other.value() = newRows();
                 rows = std::move(other);
             }},
            {"assignment to the base class",
             [&](Rows& rows) {
                 static_cast<Base&>(rows) = newRows();
             }},
            {"assignChecked of the base class",
             [&](Rows& rows) {
                 static_cast<Base&>(rows).assignChecked(newRows());
             }},
            {"assignment of another observed list to the base class",
             [&](Rows& rows) {
                 Rows other;
                 other.value() = newRows();
                 static_cast<Base&>(rows) = static_cast<Base&&>(other);
             }},
        };
        for (auto const& [name, replace] : ways)
        {
            Rows rows;
            fillAndRender(rows, 4);
            changeEveryLabel(rows);
            replace(rows);
            globalEventContext.executeActiveEventsImmediately();

            EXPECT_EQ(rendered_, 2) << name;
            expectShown(rows);
            ASSERT_FALSE(HasFailure()) << name;
        }
    }

    TEST_F(TestRangeOwnedRows, ListThatIsMovedAwayThroughTheBaseClassIsShownEmpty)
    {
        Rows rows;
        fillAndRender(rows, 3);
        ModifiableObserved<std::vector<std::unique_ptr<Row>>> taken{
            static_cast<ModifiableObserved<std::vector<std::unique_ptr<Row>>>&&>(rows)};
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(taken.value().size(), 3u);
        EXPECT_TRUE(rows.empty());
        expectShown(rows);
    }

    TEST_F(TestRangeTracking, CompoundAssignmentThroughTheBaseClassIsShown)
    {
        using Nui::Elements::body;
        using Nui::Elements::span;
        using namespace Nui::Attributes;

        Nui::val parent;
        Observed<std::string> text{"ab"};
        render(body{reference = parent}(range(text), [](long long, char character) {
            return span{}(std::string{character});
        }));

        static_cast<ModifiableObserved<std::string>&>(text) += "cd";
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(getChildrenBodyTextConcat(parent), "abcd");
    }

    TEST_F(TestRangeTracking, ShownListCanBeAssignedToItself)
    {
        Nui::val parent;
        auto rows = makeRows<std::vector>(3);
        rangeTextBodyRender(rows, parent);

        rows = rows.value();

        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(rows.value(), (std::vector<std::string>{"1", "2", "3"}));
        rowParityTest(rows, parent);
    }

    TEST_F(TestRangeTracking, ClearingAShownListKeepsItsCapacity)
    {
        Nui::val parent;
        auto rows = makeRows<std::vector>(3);
        rows.reserve(100);
        rangeTextBodyRender(rows, parent);

        rows.clear();

        EXPECT_GE(rows.capacity(), 100u);
    }

    TEST_F(TestRangeOwnedRows, EveryRemovedRowCanUpdateThePageWhenItIsDestroyed)
    {
        const std::vector<std::pair<std::string, std::function<void(Rows&)>>> removals{
            {"clear",
             [](Rows& rows) {
                 rows.clear();
             }},
            {"assign rows",
             [this](Rows& rows) {
                 std::vector<std::unique_ptr<Row>> list;
                 list.push_back(makeRow());
                 rows = std::move(list);
             }},
            {"assign from iterators",
             [this](Rows& rows) {
                 std::vector<std::unique_ptr<Row>> list;
                 list.push_back(makeRow());
                 rows.assign(std::make_move_iterator(list.begin()), std::make_move_iterator(list.end()));
             }},
            {"assignChecked",
             [this](Rows& rows) {
                 std::vector<std::unique_ptr<Row>> list;
                 list.push_back(makeRow());
                 rows.assignChecked(std::move(list));
             }},
            {"resize to nothing",
             [](Rows& rows) {
                 rows.resize(0);
             }},
            {"resize",
             [](Rows& rows) {
                 rows.resize(2);
             }},
            {"erase two",
             [](Rows& rows) {
                 rows.erase(rows.cbegin() + 1, rows.cbegin() + 3);
             }},
            {"erase one",
             [](Rows& rows) {
                 rows.erase(rows.cbegin() + 1);
             }},
            {"pop_back",
             [](Rows& rows) {
                 rows.pop_back();
             }},
        };
        for (auto const& [name, remove] : removals)
        {
            for (bool const pendingInsert : {false, true})
            {
                // Which one is destroyed last is up to the container, so each of them updates the page once.
                for (std::size_t updating = 0; updating != 5; ++updating)
                {
                    Rows rows;
                    fillAndRender(rows, pendingInsert ? 4 : 5);
                    if (pendingInsert)
                        rows.push_back(makeRow());
                    changeEveryLabel(rows);
                    auto& label = *rows.value()[updating]->label;
                    label.onDestroy = [&label]() {
                        // Members of a row can be gone already when one of them updates the page.
                        label.rowExists = false;
                        globalEventContext.executeActiveEventsImmediately();
                    };
                    remove(rows);
                    globalEventContext.executeActiveEventsImmediately();

                    expectShown(rows);
                    ASSERT_FALSE(HasFailure()) << name << ", row " << updating << ", insert " << pendingInsert;
                    label.onDestroy = {};
                }
            }
        }
    }

    // Rows held by value that own a component, which can update the page when it is destroyed.
    class TestRangeTabs : public TestRangeOwnedRows
    {
      protected:
        struct Tab
        {
            std::unique_ptr<Row> component;
        };
        using Tabs = Observed<std::vector<Tab>>;

        Tab makeTab()
        {
            return Tab{makeRow()};
        }

        auto tabRenderer(int& rendered)
        {
            return [this, &rendered](long long, Tab const& tab) -> Nui::ElementRenderer {
                using Nui::Elements::div;
                ++rendered;
                if (!tab.component)
                {
                    ++readWithoutComponent_;
                    return div{}();
                }
                return div{}(observe(tab.component->label->text), [this, label = tab.component->label]() {
                    if (!label->rowExists)
                        ++updatedWithoutRow_;
                    return label->text.value();
                });
            };
        }

        void fillAndRender(Tabs& tabs, int count)
        {
            using Nui::Elements::body;
            using Nui::Elements::div;
            using namespace Nui::Attributes;

            for (int i = 0; i != count; ++i)
                tabs.value().push_back(makeTab());
            render(
                body{}(
                    div{reference = parent_}(range(tabs).before(div{}("<")).after(div{}(">")), tabRenderer(rendered_)),
                    div{reference = otherParent_}(
                        range(tabs).before(div{}("<")).after(div{}(">")), tabRenderer(otherRendered_))));
            globalEventContext.executeActiveEventsImmediately();
            rendered_ = 0;
            otherRendered_ = 0;
        }

        static void changeEveryLabel(Tabs& tabs)
        {
            for (auto const& tab : tabs.value())
                tab.component->label->text += "'";
        }

        static void updatePageOnDestruction(Tab& tab)
        {
            tab.component->label->onDestroy = []() {
                globalEventContext.executeActiveEventsImmediately();
            };
        }

        static std::string listText(Tabs const& tabs)
        {
            std::string text;
            for (auto const& tab : tabs.value())
                text += tab.component->label->text.value();
            return text;
        }

        void expectShown(Tabs const& tabs)
        {
            EXPECT_EQ(getChildrenBodyTextConcat(parent_), "<" + listText(tabs) + ">");
            EXPECT_EQ(getChildrenBodyTextConcat(otherParent_), "<" + listText(tabs) + ">");
            EXPECT_EQ(updatedWithoutRow_, 0);
            EXPECT_EQ(readWithoutComponent_, 0);
            EXPECT_EQ(rendered_, otherRendered_);
        }

      protected:
        int readWithoutComponent_{0};
    };

    TEST_F(TestRangeTabs, EveryRemovedRowCanUpdateThePageWhenItIsDestroyed)
    {
        struct Removal
        {
            std::string name;
            std::function<void(Tabs&)> apply;
            // Nothing else than the new rows, if no other row waits to be rendered.
            int rendered;
        };
        const std::vector<Removal> removals{
            {"clear",
             [](Tabs& tabs) {
                 tabs.clear();
             },
             0},
            {"assign",
             [this](Tabs& tabs) {
                 std::vector<Tab> list;
                 list.push_back(makeTab());
                 tabs = std::move(list);
             },
             1},
            {"resize to nothing",
             [](Tabs& tabs) {
                 tabs.resize(0);
             },
             0},
            {"erase first two",
             [](Tabs& tabs) {
                 tabs.erase(tabs.cbegin(), tabs.cbegin() + 2);
             },
             0},
            {"erase second",
             [](Tabs& tabs) {
                 tabs.erase(tabs.cbegin() + 1);
             },
             0},
            {"pop_back",
             [](Tabs& tabs) {
                 tabs.pop_back();
             },
             0},
            {"erase last two one by one",
             [](Tabs& tabs) {
                 tabs.pop_back();
                 tabs.pop_back();
             },
             0},
        };
        enum class Pending
        {
            Nothing,
            ReplacedRow,
            NewList,
        };
        for (auto const& [name, remove, rendered] : removals)
        {
            for (auto const pending : {Pending::Nothing, Pending::ReplacedRow, Pending::NewList})
            {
                for (std::size_t updating = 0; updating != 5; ++updating)
                {
                    Tabs tabs;
                    fillAndRender(tabs, 5);
                    changeEveryLabel(tabs);
                    if (pending == Pending::ReplacedRow)
                        tabs[2] = makeTab();
                    else if (pending == Pending::NewList)
                    {
                        std::vector<Tab> list;
                        for (int i = 0; i != 5; ++i)
                            list.push_back(makeTab());
                        tabs = std::move(list);
                    }
                    auto& label = *tabs.value()[updating].component->label;
                    updatePageOnDestruction(tabs.value()[updating]);
                    remove(tabs);
                    globalEventContext.executeActiveEventsImmediately();

                    expectShown(tabs);
                    if (pending == Pending::Nothing)
                        EXPECT_EQ(rendered_, rendered);
                    ASSERT_FALSE(HasFailure())
                        << name << ", row " << updating << ", pending " << static_cast<int>(pending);
                    label.onDestroy = {};
                }
            }
        }
    }

    TEST_F(TestRangeTabs, ListenerOfTheListNeverSeesAnUnfinishedErase)
    {
        Tabs tabs;
        fillAndRender(tabs, 4);
        std::string seen;
        listen(tabs, [&](std::vector<Tab> const& value) {
            seen.clear();
            for (auto const& tab : value)
            {
                if (!tab.component)
                    ++readWithoutComponent_;
                else
                    seen += tab.component->label->text.value();
            }
        });

        tabs[3] = makeTab();
        updatePageOnDestruction(tabs.value()[0]);
        tabs.erase(tabs.cbegin());
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(seen, listText(tabs));
        expectShown(tabs);
    }

    TEST_F(TestRangeTabs, ListCanBeShownInANewPlaceWhileARowIsErased)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Tabs tabs;
        Observed<bool> shown{false};
        Nui::val place;
        int rendered = 0;
        for (int i = 0; i != 3; ++i)
            tabs.value().push_back(makeTab());
        render(
            body{}(
                div{}(range(tabs), tabRenderer(rendered)),
                div{reference = place}(observe(shown), [&]() -> Nui::ElementRenderer {
                    if (shown.value())
                        return div{}(range(tabs), tabRenderer(rendered));
                    return div{}();
                })));
        globalEventContext.executeActiveEventsImmediately();

        tabs.value()[0].component->label->onDestroy = [&shown]() {
            shown = true;
            globalEventContext.executeActiveEventsImmediately();
        };
        tabs.erase(tabs.cbegin());
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(readWithoutComponent_, 0);
        Nui::val newRange = place["children"][0];
        EXPECT_EQ(getChildrenBodyTextConcat(newRange), listText(tabs));
    }

    TEST_F(TestRangeTracking, RowsHeldByValueAreNotMovedToEraseThem)
    {
        // Moving would break the listener, which refers to the value next to it.
        struct Row
        {
            std::string title{"row"};
            Observed<std::string> text{"text"};
            ListenRemover<Observed<std::string>> listener{};
            Row const* self{this};
            int* destroyedElsewhere{nullptr};

            Row() = default;
            Row(Row const&) = delete;
            Row(Row&&) = default;
            Row& operator=(Row const&) = delete;
            Row& operator=(Row&&) = default;
            ~Row()
            {
                if (self != this && destroyedElsewhere != nullptr)
                    ++*destroyedElsewhere;
            }
        };
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Nui::val parent;
        Observed<std::deque<Row>> rows;
        int destroyedElsewhere = 0;
        for (int i = 0; i != 4; ++i)
        {
            auto& row = rows.value().emplace_back();
            row.destroyedElsewhere = &destroyedElsewhere;
            row.listener = smartListen(row.text, [](std::string const&) {});
        }
        render(body{reference = parent}(range(rows), [](long long, Row const& row) {
            return div{}(row.title);
        }));
        globalEventContext.executeActiveEventsImmediately();

        rows[1]->title = "changed";
        rows.pop_back();
        rows.pop_front();
        rows.resize(1);
        EXPECT_EQ(destroyedElsewhere, 0);

        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(getChildrenBodyTextConcat(parent), "changed");
    }

    TEST_F(TestRangeTracking, NewListIsShownAfterAnEraseThatThrew)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        struct Row
        {
            std::string text{};
            bool throws = false;

            explicit Row(std::string text)
                : text{std::move(text)}
            {}
            Row(Row const&) = default;
            Row(Row&&) = default;
            Row& operator=(Row const&) = default;
            Row& operator=(Row&& other)
            {
                if (other.throws)
                    throw std::runtime_error{"move"};
                text = std::move(other.text);
                return *this;
            }
            ~Row() = default;
        };
        Nui::val parent;
        Observed<std::vector<Row>> rows;
        for (auto const* text : {"1", "2", "3", "4"})
            rows.value().emplace_back(text);
        rows.value().back().throws = true;
        render(body{reference = parent}(range(rows), [](long long, Row const& row) {
            return div{}(row.text);
        }));
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_THROW(rows.erase(rows.cbegin()), std::runtime_error);
        rows = std::vector<Row>{Row{"5"}, Row{"6"}};
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(getChildrenBodyTextConcat(parent), "56");
    }

    TEST_F(TestRangeOwnedRows, RemovedRowsCanUpdateThePageWhenTheListIsShownByObserve)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        const std::vector<std::pair<std::string, std::function<void(Rows&)>>> removals{
            {"clear",
             [](Rows& rows) {
                 rows.clear();
             }},
            {"erase",
             [](Rows& rows) {
                 rows.erase(rows.cbegin(), rows.cbegin() + 2);
             }},
        };
        for (auto const& [name, remove] : removals)
        {
            for (bool const pendingChange : {false, true})
            {
                for (std::size_t updating = 0; updating != 2; ++updating)
                {
                    Nui::val parent;
                    Rows rows;
                    for (int i = 0; i != 3; ++i)
                        rows.value().push_back(makeRow());
                    render(body{reference = parent}(observe(rows), [&]() -> Nui::ElementRenderer {
                        std::vector<Nui::ElementRenderer> elements{div{}("<")};
                        for (auto const& row : rows.value())
                        {
                            elements.push_back(div{}(observe(row->label->text), [this, label = row->label]() {
                                if (!label->rowExists)
                                    ++updatedWithoutRow_;
                                return label->text.value();
                            }));
                        }
                        return div{}(elements);
                    }));
                    globalEventContext.executeActiveEventsImmediately();

                    if (pendingChange)
                        rows.push_back(makeRow());
                    changeEveryLabel(rows);
                    auto& label = *rows.value()[updating]->label;
                    label.onDestroy = []() {
                        globalEventContext.executeActiveEventsImmediately();
                    };
                    remove(rows);
                    globalEventContext.executeActiveEventsImmediately();

                    std::string expected = "<";
                    for (auto const& row : rows.value())
                        expected += row->label->text.value();
                    Nui::val list = parent["children"][0];
                    EXPECT_EQ(getChildrenBodyTextConcat(list), expected);
                    EXPECT_EQ(updatedWithoutRow_, 0);
                    ASSERT_FALSE(HasFailure()) << name << ", row " << updating << ", pending " << pendingChange;
                    label.onDestroy = {};
                }
            }
        }
    }

    TEST_F(TestRangeOwnedRows, RowsStayWhenAListenerAddsSomeWhileTheLastOneIsRemoved)
    {
        Rows rows;
        Observed<int> trigger{0};
        fillAndRender(rows, 3);
        listen(trigger, [&](int) {
            rows.push_back(makeRow());
            rows.push_back(makeRow());
        });

        rows.push_back(makeRow());
        trigger = 1;
        // Applies the pending row first, which calls the listener.
        rows.pop_back();
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(rows.size(), 5u);
        EXPECT_EQ(std::count(rows.value().begin(), rows.value().end(), nullptr), 0);
    }

    TEST_F(TestRangeTracking, ListenerThatBelongsToARemovedRowIsNotCalled)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        struct Row
        {
            Observed<std::string> text{"text"};
            ListenRemover<Observed<std::string>> listener{};
        };
        Nui::val parent;
        Observed<std::list<Row>> rows;
        int calls = 0;
        for (int i = 0; i != 3; ++i)
        {
            auto& row = rows.value().emplace_back();
            row.listener = smartListen(row.text, [&calls](std::string const&) {
                ++calls;
            });
        }
        render(body{reference = parent}(range(rows), [](long long, Row const& row) {
            return div{}(row.text);
        }));
        globalEventContext.executeActiveEventsImmediately();

        rows.pop_back();
        rows.pop_front();
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(calls, 0);
        EXPECT_EQ(getChildrenBodyTextConcat(parent), "text");
    }

    // Not guaranteed: mixed changes can be applied right away, which destroys the component. Can be removed when it
    // gets in the way.
    TEST_F(TestRangeTracking, ComponentCanChangeAnotherRowAndEraseItsOwn)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        // Shown by the element of its row, which is the only owner.
        struct Component
        {
            Observed<bool> open{false};
        };
        for (std::size_t changed = 0; changed != 3; ++changed)
        {
            for (std::size_t own = 0; own != 3; ++own)
            {
                Nui::val parent;
                auto rows = makeRows<std::vector>(3);
                std::vector<std::weak_ptr<Component>> components;
                render(body{reference = parent}(range(rows), [&components](long long, auto const& row) {
                    auto component = std::make_shared<Component>();
                    components.push_back(component);
                    return div{}(observe(component->open), [component, row]() {
                        return row;
                    });
                }));

                rows[changed] = "changed";
                rows.erase(rows.cbegin() + static_cast<std::ptrdiff_t>(own));
                // Code of the component that made these changes can still be running.
                EXPECT_FALSE(components[own].expired()) << changed << ", " << own;

                globalEventContext.executeActiveEventsImmediately();
                EXPECT_TRUE(components[own].expired()) << changed << ", " << own;
                rowParityTest(rows, parent);
            }
        }
    }
}
