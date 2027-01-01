#pragma once

#include <nui/event_system/observed_value.hpp>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <iterator>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Nui
{
    namespace Detail
    {
        /// Marks the values of one longest run that increases. The rows in it can stay where they are.
        inline std::vector<bool> longestIncreasing(std::vector<std::size_t> const& values)
        {
            // tails[n] is the index of the smallest value that ends a run of n + 1 values.
            std::vector<std::size_t> tails;
            std::vector<std::size_t> previous(values.size());
            for (std::size_t i = 0; i != values.size(); ++i)
            {
                const auto tail =
                    std::lower_bound(tails.begin(), tails.end(), values[i], [&values](std::size_t index, auto value) {
                        return values[index] < value;
                    });
                if (tail != tails.begin())
                    previous[i] = *std::prev(tail);
                if (tail == tails.end())
                    tails.push_back(i);
                else
                    *tail = i;
            }

            std::vector<bool> isInRun(values.size());
            auto index = tails.empty() ? std::size_t{0} : tails.back();
            for (auto left = tails.size(); left != 0; --left)
            {
                isInRun[index] = true;
                index = previous[index];
            }
            return isInRun;
        }

        /**
         * @param count How many items there are, the functions are called with the index of a row or of an item.
         * @param makeRow Called as makeRow(item) for items that have no row.
         * @param updateRow Called as updateRow(row, item) for the others, before any row is added, erased or moved.
         */
        template <typename Rows>
        void updateByKey(
            Rows& rows,
            std::size_t count,
            auto const& keyOfRow,
            auto const& keyOfItem,
            auto const& makeRow,
            auto const& updateRow)
        {
            using RowType = typename Rows::value_type;
            using KeyType = std::decay_t<decltype(keyOfItem(std::size_t{0}))>;

            auto const& shown = std::as_const(rows).value();
            const auto at = [&shown](std::size_t index) {
                return shown.begin() + static_cast<typename Rows::difference_type>(index);
            };

            // Most updates change little, the rows at both ends often are the same.
            const auto shorter = std::min(shown.size(), count);
            std::size_t first = 0;
            while (first != shorter && keyOfRow(first) == keyOfItem(first))
                ++first;
            std::size_t last = 0;
            while (last != shorter - first && keyOfRow(shown.size() - 1 - last) == keyOfItem(count - 1 - last))
                ++last;

            // From here on, items are counted from the first one in between.
            const auto itemCount = count - first - last;
            std::unordered_map<KeyType, std::size_t> itemByKey;
            itemByKey.reserve(itemCount);
            for (std::size_t item = 0; item != itemCount; ++item)
                itemByKey.emplace(keyOfItem(first + item), item);

            constexpr auto noSlot = static_cast<std::size_t>(-1);
            std::vector<std::size_t> gone;
            // The rows that stay get a slot each, which is their place once the others are erased.
            std::vector<std::size_t> rowInSlot;
            std::vector<std::size_t> itemInSlot;
            std::vector<std::size_t> slotOfItem(itemCount, noSlot);
            for (auto row = first; row != shown.size() - last; ++row)
            {
                const auto found = itemByKey.find(keyOfRow(row));
                // An item has one row, also when a key is there twice.
                if (found == itemByKey.end() || slotOfItem[found->second] != noSlot)
                {
                    gone.push_back(row);
                    continue;
                }
                slotOfItem[found->second] = itemInSlot.size();
                rowInSlot.push_back(row);
                itemInSlot.push_back(found->second);
            }

            for (std::size_t row = 0; row != first; ++row)
                updateRow(row, row);
            for (std::size_t slot = 0; slot != rowInSlot.size(); ++slot)
                updateRow(rowInSlot[slot], first + itemInSlot[slot]);
            for (std::size_t i = last; i != 0; --i)
                updateRow(shown.size() - i, count - i);

            for (auto end = gone.size(); end != 0;)
            {
                auto begin = end - 1;
                while (begin != 0 && gone[begin - 1] + 1 == gone[begin])
                    --begin;
                rows.erase(at(gone[begin]), at(gone[end - 1] + 1));
                end = begin;
            }

            if (!std::is_sorted(itemInSlot.begin(), itemInSlot.end()))
            {
                // From the back, each row that can not stay goes directly in front of the one that follows it.
                const auto stays = longestIncreasing(itemInSlot);
                // The items in the order of their rows, each move is made here too.
                auto order = std::move(itemInSlot);
                // The row that the next one goes in front of.
                auto next = order.size();
                for (auto item = itemCount; item-- != 0;)
                {
                    if (slotOfItem[item] == noSlot)
                        continue;
                    if (stays[slotOfItem[item]])
                    {
                        while (order[--next] != item)
                        {}
                        continue;
                    }
                    const auto row = std::find(order.begin(), order.end(), item);
                    const auto from = static_cast<std::size_t>(row - order.begin());
                    if (from < next)
                        --next;
                    rows.move(first + from, first + next);
                    order.erase(row);
                    order.insert(order.begin() + static_cast<std::ptrdiff_t>(next), item);
                }
            }

            std::vector<RowType> added;
            for (std::size_t item = 0; item != itemCount; ++item)
            {
                if (slotOfItem[item] != noSlot)
                    continue;
                added.push_back(makeRow(first + item));
                if (item + 1 != itemCount && slotOfItem[item + 1] == noSlot)
                    continue;
                rows.insert(
                    at(first + item + 1 - added.size()),
                    std::make_move_iterator(added.begin()),
                    std::make_move_iterator(added.end()));
                added.clear();
            }
        }
    }

    /**
     * @brief Changes an observed list into another one that is known as a whole, for example after loading it again.
     *
     * Rows and items with the same key belong together. Only what differs is changed: rows without an item are erased,
     * items without a row are inserted, and rows in another place are moved. All others keep their element on the page.
     * Changes that are known one by one do not need this, make them on the list directly.
     *
     * For rows that do not change themselves, but show their values with Observed members. A row that stays is never
     * rendered again. Moved rows have to keep their address for that, so hold them by pointer.
     *
     * Each key should be there once. Otherwise it is undefined which of its rows stay. Keys need std::hash and ==.
     *
     * These are different kinds of changes, so the page can be updated before all of them are made, see Observed.
     * Nothing that runs meanwhile may change the list, which includes the destructors of rows.
     *
     * @param rows An observed std::vector or std::deque.
     * @param items The new list, anything with size() and a [] that gives a reference.
     * @param keyOfRow Gives the key of a row. Like the next one a function or a pointer to a member.
     * @param keyOfItem Gives the key of an item, of the same type.
     * @param makeRow Called as makeRow(item), makes the row of an item that is not shown yet.
     * @param updateRow Called as updateRow(row, item) for each row that stays, to show the values of the item. Must not
     * destroy something that the element of the row shows.
     */
    template <typename Rows, typename Items, typename MakeRow, typename UpdateRow>
    requires(Rows::isRandomAccess)
    void updateByKey(
        Rows& rows,
        Items&& items,
        auto const& keyOfRow,
        auto const& keyOfItem,
        MakeRow&& makeRow,
        UpdateRow&& updateRow)
    {
        static_assert(
            std::is_reference_v<decltype(std::as_const(items)[std::size_t{0}])>,
            "The [] of items has to give a reference, keys can refer to the item.");
        Detail::updateByKey(
            rows,
            items.size(),
            [&](std::size_t row) -> decltype(auto) {
                return std::invoke(keyOfRow, std::as_const(rows).value()[row]);
            },
            [&](std::size_t item) -> decltype(auto) {
                return std::invoke(keyOfItem, std::as_const(items)[item]);
            },
            [&](std::size_t item) {
                return makeRow(items[item]);
            },
            [&](std::size_t row, std::size_t item) {
                updateRow(rows.value()[row], items[item]);
            });
    }

    /**
     * @brief The same for rows that are plain values. Rows that stay are compared with ==, different ones are replaced
     * and rendered again.
     *
     * @param rows An observed std::vector or std::deque.
     * @param newRows The new list.
     * @param keyOf Gives the key of a row, a function or a pointer to a member.
     */
    template <typename Rows>
    requires(Rows::isRandomAccess)
    void updateByKey(Rows& rows, typename Rows::observed_type newRows, auto const& keyOf)
    {
        Detail::updateByKey(
            rows,
            newRows.size(),
            [&](std::size_t row) -> decltype(auto) {
                return std::invoke(keyOf, std::as_const(rows).value()[row]);
            },
            [&](std::size_t item) -> decltype(auto) {
                return std::invoke(keyOf, std::as_const(newRows)[item]);
            },
            [&](std::size_t item) {
                return std::move(newRows[item]);
            },
            [&](std::size_t row, std::size_t item) {
                if (!(std::as_const(rows).value()[row] == newRows[item]))
                    rows[row] = std::move(newRows[item]);
            });
    }
}
