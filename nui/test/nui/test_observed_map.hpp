#pragma once

#include <gtest/gtest.h>

#include "common_test_fixture.hpp"
#include "engine/array.hpp"

#include <nui/event_system/observed_map.hpp>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Nui::Tests
{
    /// Every entry is shown as its key, its rank and its text, for example "a1x ".
    class TestObservedMap : public CommonTestFixture
    {
      protected:
        struct Value
        {
            explicit Value(int rank, std::string text = {})
                : rank{rank}
                , text{std::move(text)}
            {}
            Value(Value const&) = delete;
            Value(Value&&) = delete;
            Value& operator=(Value const&) = delete;
            Value& operator=(Value&&) = delete;
            ~Value()
            {
                if (onDestroy)
                    onDestroy();
            }

            int rank;
            Observed<std::string> text;
            std::function<void()> onDestroy{};
        };
        struct ByRank
        {
            bool operator()(auto const& lhs, auto const& rhs) const
            {
                return lhs.second.rank < rhs.second.rank;
            }
        };

        /// A plain value that owns something.
        struct Owner
        {
            std::shared_ptr<Value> owned;
            std::string name;

            bool operator==(Owner const&) const = default;
        };

        static std::shared_ptr<Value> makeValueThatUpdatesThePage()
        {
            auto value = std::make_shared<Value>(0);
            value->onDestroy = &sync;
            return value;
        }

        using Unordered = ObservedMap<std::unordered_map<std::string, Value>>;
        using Ranked = ObservedMap<std::unordered_map<std::string, Value>, ByRank>;

        template <typename Map>
        void show(Map const& map)
        {
            using Nui::Elements::body;
            using Nui::Elements::div;
            using Nui::Elements::span;
            using namespace Nui::Attributes;

            render(body{reference = parent_}(range(map.rows()), [this](long long, auto* entry) {
                ++rendered_;
                if constexpr (requires { entry->second.name; })
                    return div{}(span{}(entry->second.name), span{}(entry->second.owned->text));
                else
                    return div{}(span{}(entry->first + std::to_string(entry->second.rank)), span{}(entry->second.text));
            }));
        }

        static void sync()
        {
            globalEventContext.executeActiveEventsImmediately();
        }

        std::string page() const
        {
            std::string text;
            // "length" does not exist in the mocked DOM when there never was a child.
            for (std::size_t i = 0, end = parent_["children"].as<Engine::Array&>().size(); i != end; ++i)
            {
                auto const row = parent_["children"][i]["children"];
                text += row[0]["textContent"].as<std::string>() + row[1]["textContent"].as<std::string>() + " ";
            }
            return text;
        }

        /// How many rows were rendered since the last call.
        int rendered()
        {
            return std::exchange(rendered_, 0);
        }

        template <typename Map>
        void randomChanges(unsigned seed);

        Nui::val parent_;
        int rendered_{0};
    };

    TEST_F(TestObservedMap, NewEntriesAreShownLast)
    {
        Unordered map;
        map.tryEmplace("d", 1);
        show(map);
        map.tryEmplace("b", 2);
        map.tryEmplace("a", 3);
        sync();
        map.tryEmplace("c", 4);
        sync();
        EXPECT_EQ(page(), "d1 b2 a3 c4 ");
        EXPECT_EQ(rendered(), 4);

        EXPECT_TRUE(map.erase("b"));
        sync();
        map.tryEmplace("b", 5);
        sync();
        EXPECT_EQ(page(), "d1 a3 c4 b5 ");
        EXPECT_EQ(rendered(), 1);
    }

    TEST_F(TestObservedMap, GrowingMapKeepsTheOrderAndTheRows)
    {
        Unordered map;
        show(map);
        std::string expected;
        for (int i = 0; i != 500; ++i)
        {
            map.tryEmplace(std::to_string(i) + ":", i, "x");
            sync();
            expected += std::to_string(i) + ":" + std::to_string(i) + "x ";
        }
        EXPECT_EQ(page(), expected);
        EXPECT_EQ(rendered(), 500);

        // The first row still shows the value it was made for.
        map.update("0:", [](Value& value) {
            value.text = std::string{"y"};
        });
        sync();
        EXPECT_EQ(page().substr(0, 5), "0:0y ");
        EXPECT_EQ(rendered(), 0);
    }

    TEST_F(TestObservedMap, SortedMapIsShownInTheOrderOfItsKeys)
    {
        ObservedMap<std::map<std::string, Value>> map;
        show(map);
        for (auto const* key : {"c", "a", "d", "b"})
            map.tryEmplace(key, 0);
        sync();
        EXPECT_EQ(page(), "a0 b0 c0 d0 ");
        EXPECT_EQ(rendered(), 4);
    }

    TEST_F(TestObservedMap, SortedMapIsShownInTheOrderOfItsComparison)
    {
        ObservedMap<std::map<std::string, Value, std::greater<>>> map;
        show(map);
        for (auto const* key : {"c", "a", "d", "b"})
            map.tryEmplace(key, 0);
        sync();
        EXPECT_EQ(page(), "d0 c0 b0 a0 ");
    }

    TEST_F(TestObservedMap, SortedMapCanBeShownInTheOrderOfArrival)
    {
        ObservedMap<std::map<std::string, Value>, ArrivalOrder> map;
        show(map);
        for (auto const* key : {"c", "a", "d", "b"})
            map.tryEmplace(key, 0);
        sync();
        EXPECT_EQ(page(), "c0 a0 d0 b0 ");
    }

    TEST_F(TestObservedMap, EntriesAreShownInTheGivenOrder)
    {
        Ranked map;
        show(map);
        map.tryEmplace("a", 3);
        map.tryEmplace("b", 1);
        map.tryEmplace("c", 2);
        map.tryEmplace("d", 0);
        sync();
        EXPECT_EQ(page(), "d0 b1 c2 a3 ");
        EXPECT_EQ(rendered(), 4);
    }

    TEST_F(TestObservedMap, UpdatedEntryMovesWithoutBeingRendered)
    {
        Ranked map;
        for (int i = 0; i != 5; ++i)
            map.tryEmplace(std::string(1, static_cast<char>('a' + i)), i * 10);
        show(map);
        rendered();

        const auto moveTo = [&map](std::string const& key, int rank) {
            map.update(key, [rank](Value& value) {
                value.rank = rank;
                value.text = std::to_string(rank);
            });
            sync();
        };
        // The text that is not observed still is the old one.
        moveTo("a", 25);
        EXPECT_EQ(page(), "b10 c20 a025 d30 e40 ");
        moveTo("e", 0);
        EXPECT_EQ(page(), "e400 b10 c20 a025 d30 ");
        moveTo("c", 21);
        EXPECT_EQ(page(), "e400 b10 c2021 a025 d30 ");
        moveTo("d", 30);
        EXPECT_EQ(page(), "e400 b10 c2021 a025 d3030 ");
        moveTo("e", 99);
        EXPECT_EQ(page(), "b10 c2021 a025 d3030 e4099 ");
        EXPECT_EQ(rendered(), 0);
    }

    TEST_F(TestObservedMap, ModifiedEntryIsRenderedOnceAndMoves)
    {
        Ranked map;
        map.tryEmplace("a", 1);
        map.tryEmplace("b", 2);
        map.tryEmplace("c", 3);
        show(map);
        rendered();

        const auto setRank = [&map](std::string const& key, int rank) {
            map.modify(key, [rank](Value& value) {
                value.rank = rank;
            });
            sync();
        };
        setRank("b", 2);
        EXPECT_EQ(page(), "a1 b2 c3 ");
        EXPECT_EQ(rendered(), 1);
        setRank("a", 4);
        EXPECT_EQ(page(), "b2 c3 a4 ");
        EXPECT_EQ(rendered(), 1);
        setRank("a", 0);
        EXPECT_EQ(page(), "a0 b2 c3 ");
        EXPECT_EQ(rendered(), 1);
    }

    TEST_F(TestObservedMap, KeysThatAreThereAlreadyOrMissingChangeNothing)
    {
        Unordered map;
        map.tryEmplace("a", 1);
        show(map);
        rendered();

        EXPECT_FALSE(map.tryEmplace("a", 2));
        EXPECT_FALSE(map.erase("b"));
        const auto fail = [](Value&) {
            FAIL() << "There is no value.";
        };
        EXPECT_FALSE(map.modify("b", fail));
        EXPECT_FALSE(map.update("b", fail));
        sync();

        EXPECT_EQ(page(), "a1 ");
        EXPECT_EQ(rendered(), 0);
        EXPECT_EQ(map.value().size(), 1u);
    }

    TEST_F(TestObservedMap, KeyOfTheEntryItselfCanBeUsed)
    {
        Ranked map;
        map.tryEmplace("a", 1);
        map.tryEmplace("b", 2);
        show(map);

        map.modify(map.rows().value()[0]->first, [](Value& value) {
            value.rank = 3;
        });
        map.erase(map.rows().value()[0]->first);
        sync();
        EXPECT_EQ(page(), "a3 ");
    }

    TEST_F(TestObservedMap, EntriesWithPendingChangesCanBeErasedModifiedAndCleared)
    {
        Ranked map;
        const auto fill = [&map]() {
            for (int i = 0; i != 5; ++i)
                map.tryEmplace(std::string(1, static_cast<char>('a' + i)), i);
        };
        const auto changeAll = [&map]() {
            for (auto* entry : map.rows().value())
                entry->second.text += "'";
        };
        const std::vector<std::function<void()>> changes{
            [&]() {
                map.erase("b");
            },
            [&]() {
                map.erase("d");
            },
            [&]() {
                map.modify("c", [](Value& value) {
                    value.rank = 9;
                });
            },
            [&]() {
                map.update("a", [](Value& value) {
                    value.rank = 5;
                });
            },
            [&]() {
                map.tryEmplace("x", 2);
            },
            [&]() {
                map.clear();
            },
        };
        fill();
        show(map);

        for (auto const& first : changes)
        {
            for (auto const& second : changes)
            {
                for (auto const& third : changes)
                {
                    map.clear();
                    fill();
                    sync();
                    for (auto const* change : {&first, &second, &third})
                    {
                        changeAll();
                        (*change)();
                    }
                    sync();

                    std::string expected;
                    for (auto const* entry : map.rows().value())
                        expected += entry->first + entry->second.text.value() + " ";
                    // A row that only moved still shows its old rank.
                    auto shown = page();
                    std::erase_if(shown, [](unsigned char letter) {
                        return std::isdigit(letter) != 0;
                    });
                    ASSERT_EQ(shown, expected);
                }
            }
        }
    }

    TEST_F(TestObservedMap, DestructorOfAValueCanReadTheMapAndUpdateThePage)
    {
        Unordered map;
        for (auto const* key : {"a", "b", "c", "d"})
            map.tryEmplace(key, 1);
        show(map);

        std::vector<std::size_t> sizes;
        const auto updatePage = [&](Value& value) {
            value.onDestroy = [&]() {
                sizes.push_back(map.value().size());
                sync();
            };
        };
        map.update("b", updatePage);
        map.erase("b");
        sync();
        EXPECT_EQ(page(), "a1 c1 d1 ");

        map.update("a", updatePage);
        map.update("d", updatePage);
        map.clear();
        sync();
        EXPECT_EQ(page(), "");
        EXPECT_EQ(sizes, (std::vector<std::size_t>{3, 0, 0}));
    }

    TEST_F(TestObservedMap, ModifiedValueIsShownWhenTheOldOneUpdatesThePage)
    {
        ObservedMap<std::unordered_map<std::string, Owner>> map;
        show(map);
        map.tryEmplace("a", Owner{makeValueThatUpdatesThePage(), "old"});
        sync();
        EXPECT_EQ(page(), "old ");

        map.modify("a", [this](Owner& owner) {
            owner = Owner{makeValueThatUpdatesThePage(), "new"};
        });
        sync();
        EXPECT_EQ(page(), "new ");
    }

    TEST_F(TestObservedMap, ValueWithPendingChangesCanBeReplacedNextToANewEntry)
    {
        ObservedMap<std::unordered_map<std::string, Owner>> map;
        show(map);
        map.tryEmplace("a", Owner{std::make_shared<Value>(0, "x"), "a"});
        sync();

        map.update("a", [](Owner& owner) {
            owner.owned->text += "'";
        });
        map.tryEmplace("b", Owner{std::make_shared<Value>(0, "y"), "b"});
        map.modify("a", [](Owner& owner) {
            owner.owned = std::make_shared<Value>(0, "z");
        });
        sync();
        EXPECT_EQ(page(), "az by ");
    }

    TEST_F(TestObservedMap, ChangeCanAddEntries)
    {
        Ranked map;
        map.tryEmplace("a", 1);
        show(map);
        const auto addMany = [&map](Value& value) {
            value.rank += 50;
            for (int i = 0; i != 100; ++i)
                map.tryEmplace("b" + std::to_string(map.value().size()), i);
        };
        map.modify("a", addMany);
        sync();
        EXPECT_NE(page().find("a51 "), std::string::npos);
        map.update("a", addMany);
        sync();
        EXPECT_EQ(map.value().size(), 201u);
        EXPECT_TRUE(std::is_sorted(map.rows().cbegin(), map.rows().cend(), [](auto const* lhs, auto const* rhs) {
            return ByRank{}(*lhs, *rhs);
        }));
    }

    TEST_F(TestObservedMap, CanBeAMemberOfAStructThatIsMadeWithBraces)
    {
        struct State
        {
            int number;
            Unordered map;
        };
        State state{};
        EXPECT_TRUE(state.map.value().empty());
    }

    TEST_F(TestObservedMap, CanBeShownTwiceAndListenedTo)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Unordered map;
        Nui::val parent;
        const auto list = [&map]() {
            return div{}(range(map.rows()), [](long long, auto const* entry) {
                return div{}(entry->first);
            });
        };
        render(body{reference = parent}(list(), list(), div{}(observe(map.rows()), [&map]() {
                                            return std::to_string(map.value().size());
                                        })));

        map.tryEmplace("a", 1);
        map.tryEmplace("b", 1);
        sync();
        map.erase("a");
        sync();

        EXPECT_EQ(getChildrenBodyTextConcat(parent["children"][0]), "b");
        EXPECT_EQ(getChildrenBodyTextConcat(parent["children"][1]), "b");
        EXPECT_EQ(parent["children"][2]["textContent"].as<std::string>(), "1");
    }

    TEST_F(TestObservedMap, IsUpdatedByItsOwnEventContext)
    {
        EventContext context;
        Unordered map{context};
        show(map);
        map.tryEmplace("a", 1);
        sync();
        EXPECT_EQ(page(), "");
        context.sync();
        EXPECT_EQ(page(), "a1 ");
    }

    TEST_F(TestObservedMap, AssignedMapKeepsTheEntriesThatAreInBoth)
    {
        Unordered map;
        for (auto const* key : {"a", "b", "c", "d"})
            map.tryEmplace(key, 1, "x");
        show(map);
        rendered();
        auto const* b = &map.value().at("b");

        std::unordered_map<std::string, Value> next;
        next.try_emplace("d", 2, "y");
        next.try_emplace("e", 2, "y");
        next.try_emplace("b", 2, "y");
        map.assign(std::move(next), [](Value& value, Value const& newValue) {
            value.text = newValue.text.value();
        });
        sync();

        // Only the text is taken over here.
        EXPECT_EQ(page(), "b1y d1y e2y ");
        EXPECT_EQ(rendered(), 1);
        EXPECT_EQ(map.value().size(), 3u);
        EXPECT_EQ(&map.value().at("b"), b);

        map.assign({}, [](Value&, Value&) {
            FAIL() << "No entry stays.";
        });
        sync();
        EXPECT_EQ(page(), "");
        EXPECT_TRUE(map.value().empty());
    }

    TEST_F(TestObservedMap, AssignedEntriesAreShownInTheGivenOrder)
    {
        Ranked map;
        map.tryEmplace("a", 1);
        map.tryEmplace("b", 2);
        map.tryEmplace("c", 3);
        show(map);
        rendered();

        std::unordered_map<std::string, Value> next;
        next.try_emplace("a", 9, "9");
        next.try_emplace("b", 2, "2");
        next.try_emplace("x", 4, "4");
        next.try_emplace("c", 0, "0");
        map.assign(std::move(next), [](Value& value, Value const& newValue) {
            value.rank = newValue.rank;
            value.text = newValue.text.value();
        });
        sync();
        EXPECT_EQ(page(), "c30 b22 x44 a19 ");
        EXPECT_EQ(rendered(), 1);
    }

    TEST_F(TestObservedMap, AssignedPlainValuesAreOnlyRenderedIfTheyDiffer)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        using Plain = std::map<std::string, std::string>;
        ObservedMap<Plain> map;
        render(body{reference = parent_}(range(map.rows()), [this](long long, auto const* entry) {
            ++rendered_;
            return div{}(entry->first + entry->second);
        }));
        map.assign(Plain{{"a", "1"}, {"b", "1"}, {"c", "1"}, {"d", "1"}});
        sync();
        EXPECT_EQ(getChildrenBodyTextConcat(parent_), "a1b1c1d1");
        EXPECT_EQ(rendered(), 4);

        map.assign(Plain{{"aa", "1"}, {"b", "1"}, {"c", "2"}, {"d", "1"}});
        sync();
        EXPECT_EQ(getChildrenBodyTextConcat(parent_), "aa1b1c2d1");
        EXPECT_EQ(rendered(), 2);
    }

    TEST_F(TestObservedMap, MapCanBeAssignedWhileEntriesHavePendingChanges)
    {
        Ranked map;
        for (int i = 0; i != 5; ++i)
            map.tryEmplace(std::string(1, static_cast<char>('a' + i)), i);
        show(map);
        for (auto* entry : map.rows().value())
            entry->second.text += "'";
        map.tryEmplace("x", 2);
        map.erase("a");

        std::unordered_map<std::string, Value> next;
        next.try_emplace("e", 1);
        next.try_emplace("c", 2);
        next.try_emplace("y", 3);
        map.assign(std::move(next), [](Value& value, Value const& newValue) {
            value.rank = newValue.rank;
        });
        sync();
        EXPECT_EQ(page(), "e4' c2' y3 ");
    }

    TEST_F(TestObservedMap, ValueThatLeavesWithAnAssignmentCanReadTheMapAndUpdateThePage)
    {
        Unordered map;
        for (auto const* key : {"a", "b", "c"})
            map.tryEmplace(key, 1);
        show(map);
        std::size_t size = 0;
        map.update("b", [&](Value& value) {
            value.onDestroy = [&]() {
                size = map.value().size();
                sync();
            };
        });

        std::unordered_map<std::string, Value> next;
        next.try_emplace("c", 1);
        next.try_emplace("d", 2);
        map.assign(std::move(next), [](Value&, Value&) {});
        sync();
        EXPECT_EQ(page(), "c1 d2 ");
        EXPECT_EQ(size, 2u);
    }

    TEST_F(TestObservedMap, AssignedPlainValueIsShownWhenTheOldOneUpdatesThePage)
    {
        ObservedMap<std::unordered_map<std::string, Owner>> map;
        show(map);
        map.tryEmplace("a", Owner{makeValueThatUpdatesThePage(), "old"});
        sync();

        std::unordered_map<std::string, Owner> next;
        next.try_emplace("a", Owner{makeValueThatUpdatesThePage(), "new"});
        map.assign(std::move(next));
        sync();
        EXPECT_EQ(page(), "new ");
    }

    TEST_F(TestObservedMap, RenderedEntriesAreInTheMapWhileItIsAssigned)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        using Plain = std::unordered_map<std::string, std::string>;
        ObservedMap<Plain> map;
        render(body{reference = parent_}(range(map.rows()), [&map](long long, auto const* entry) {
            return div{}(map.value().at(entry->first));
        }));
        // Not shown yet, the assignment applies these first.
        map.tryEmplace("a", "1");
        map.tryEmplace("b", "1");
        map.assign(Plain{{"b", "2"}, {"c", "2"}});
        sync();
        EXPECT_EQ(getChildrenBodyTextConcat(parent_), "22");
    }

    TEST_F(TestObservedMap, MapCanBeUsedAfterAnAssignmentThatThrew)
    {
        Ranked map;
        map.tryEmplace("a", 1);
        map.tryEmplace("b", 2);
        map.tryEmplace("c", 3);
        show(map);

        std::unordered_map<std::string, Value> next;
        next.try_emplace("c", 1);
        next.try_emplace("x", 1);
        EXPECT_THROW(
            map.assign(
                std::move(next),
                [](Value&, Value&) {
                    throw std::runtime_error{"no"};
                }),
            std::runtime_error);
        map.tryEmplace("d", 4);
        sync();
        EXPECT_EQ(page(), "a1 b2 c3 d4 ");
        EXPECT_EQ(map.value().size(), 4u);
    }

    TEST_F(TestObservedMap, AnotherOrderRendersNoRow)
    {
        using Map = std::unordered_map<std::string, Value>;
        using Order = std::function<bool(Map::value_type const&, Map::value_type const&)>;
        ObservedMap<Map, Order> map{Order{ByRank{}}};
        map.tryEmplace("b", 1);
        map.tryEmplace("c", 2);
        map.tryEmplace("a", 3);
        show(map);
        EXPECT_EQ(page(), "b1 c2 a3 ");
        rendered();

        map.sortBy([](auto const& lhs, auto const& rhs) {
            return lhs.first < rhs.first;
        });
        sync();
        EXPECT_EQ(page(), "a3 b1 c2 ");
        EXPECT_EQ(rendered(), 0);

        map.tryEmplace("bb", 9);
        sync();
        EXPECT_EQ(page(), "a3 b1 bb9 c2 ");
    }

    template <typename Map>
    void TestObservedMap::randomChanges(unsigned seed)
    {
        constexpr bool isArrivalOrder = std::is_same_v<Map, Unordered>;
        std::mt19937 generator{seed};
        const auto pick = [&generator](int limit) {
            return std::uniform_int_distribution<int>{0, limit}(generator);
        };

        Map map;
        show(map);
        std::vector<std::string> added;
        for (int step = 0; step != 2000; ++step)
        {
            const auto key = std::string(1, static_cast<char>('a' + pick(25)));
            switch (pick(6))
            {
                case 0:
                case 1:
                    if (map.tryEmplace(key, pick(9)))
                        added.push_back(key);
                    break;
                case 2:
                    if (map.erase(key))
                        std::erase(added, key);
                    break;
                case 3:
                    map.update(key, [&](Value& value) {
                        value.text = std::to_string(pick(9));
                    });
                    break;
                case 4:
                    map.modify(key, [&](Value& value) {
                        value.rank = pick(9);
                    });
                    break;
                case 5:
                {
                    std::unordered_map<std::string, Value> next;
                    for (auto const& [other, value] : map.value())
                    {
                        if (pick(4) != 0)
                            next.try_emplace(other, value.rank);
                    }
                    next.try_emplace(key, pick(9));
                    map.assign(std::move(next), [&](Value& value, Value const&) {
                        value.text = std::to_string(pick(9));
                    });
                    std::erase_if(added, [&map](std::string const& other) {
                        return !map.value().contains(other);
                    });
                    if (std::find(added.begin(), added.end(), key) == added.end())
                        added.push_back(key);
                    break;
                }
                default:
                    sync();
                    std::string expected;
                    std::vector<std::string> keys;
                    for (auto const* entry : map.rows().value())
                    {
                        keys.push_back(entry->first);
                        expected +=
                            entry->first + std::to_string(entry->second.rank) + entry->second.text.value() + " ";
                    }
                    ASSERT_EQ(page(), expected) << "step " << step;
                    ASSERT_EQ(map.value().size(), keys.size()) << "step " << step;
                    if constexpr (isArrivalOrder)
                    {
                        ASSERT_EQ(keys, added) << "step " << step;
                    }
                    else
                    {
                        const auto isBefore = [&map](std::string const& lhs, std::string const& rhs) {
                            return map.value().at(lhs).rank < map.value().at(rhs).rank;
                        };
                        ASSERT_TRUE(std::is_sorted(keys.begin(), keys.end(), isBefore)) << "step " << step;
                    }
            }
        }
    }

    TEST_F(TestObservedMap, RandomChangesInTheOrderOfArrival)
    {
        randomChanges<Unordered>(1);
    }

    TEST_F(TestObservedMap, RandomChangesInTheGivenOrder)
    {
        randomChanges<Ranked>(2);
    }
}
