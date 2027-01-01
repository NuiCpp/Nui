#pragma once

#include <nui/event_system/observed_value.hpp>
#include <nui/event_system/update_by_key.hpp>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

namespace Nui
{
    /// @brief Shows the entries of an ObservedMap in the order they were added in.
    struct ArrivalOrder
    {};

    /// @brief Shows the entries of an ObservedMap in the order of their keys, for maps that are sorted like std::map.
    struct KeyOrder
    {};

    namespace Detail
    {
        template <typename MapT>
        struct DefaultMapOrder
        {
            using type = ArrivalOrder;
        };
        template <typename MapT>
        requires requires { typename MapT::key_compare; }
        struct DefaultMapOrder<MapT>
        {
            using type = KeyOrder;
        };
    }

    /**
     * @brief A map whose entries can be shown with range. Only the rows of changed entries are rendered.
     *
     * The order on the page does not come from the map, because that of a std::unordered_map can change completely when
     * an entry is added. It is a list of pointers to the entries, which the map never moves in memory.
     *
     * @code
     * ObservedMap<std::unordered_map<std::string, Operation>> operations;
     *
     * div{}(range(operations.rows()), [](long long, auto* entry) {
     *     return div{}(entry->second.name);
     * });
     *
     * operations.tryEmplace(id, "Download");
     * operations.erase(id);
     * @endcode
     *
     * The same rules apply as for an observed std::vector: the page is updated by the event context, or earlier if
     * different kinds of changes are mixed, and the map has to outlive the elements that show it.
     *
     * @tparam MapT A std::unordered_map, a std::map, or another map that keeps its entries in nodes. Its hash,
     * comparison and allocator are default constructed.
     * @tparam OrderT ArrivalOrder, KeyOrder, or a function that is called with two entries and returns whether the
     * first one is shown before the second. It may only depend on what is changed with the functions of this class, and
     * must not throw.
     */
    template <typename MapT, typename OrderT = typename Detail::DefaultMapOrder<MapT>::type>
    requires requires { typename MapT::node_type; }
    class ObservedMap
    {
      private:
        static constexpr bool isArrivalOrder = std::is_same_v<OrderT, ArrivalOrder>;
        static constexpr bool isKeyOrder = std::is_same_v<OrderT, KeyOrder>;

      public:
        using key_type = typename MapT::key_type;
        using Entry = typename MapT::value_type;
        using Rows = Observed<std::vector<Entry*>>;

        ObservedMap()
            : order_{defaultOrder()}
        {}
        explicit ObservedMap(OrderT order)
            : order_{std::move(order)}
        {}
        /// @param context The event context that updates the page, see Observed.
        explicit ObservedMap(EventContext& context, OrderT order = defaultOrder())
            : order_{std::move(order)}
            , rows_{context}
        {}
        ~ObservedMap() = default;
        ObservedMap(ObservedMap const&) = delete;
        ObservedMap(ObservedMap&&) = delete;
        ObservedMap& operator=(ObservedMap const&) = delete;
        ObservedMap& operator=(ObservedMap&&) = delete;

        MapT const& value() const
        {
            return map_;
        }

        /// The entries in the order they are shown in, for range and observe.
        Rows const& rows() const
        {
            return rows_;
        }

        /**
         * @brief Adds an entry, unless the key is there already.
         *
         * @param args What the value is made of.
         * @return Whether the entry was added.
         */
        template <typename... Args>
        bool tryEmplace(key_type const& key, Args&&... args)
        {
            const auto [entry, isNew] = map_.try_emplace(key, std::forward<Args>(args)...);
            if (isNew)
                rows_.insert(placeOfNew(*entry), &*entry);
            return isNew;
        }

        /// @return Whether the key was there.
        bool erase(key_type const& key)
        {
            const auto entry = map_.find(key);
            if (entry == map_.end())
                return false;
            rows_.erase(placeOf(*entry));
            // Destroyed when the map can be used again, the destructor of a value can change something too.
            [[maybe_unused]] const auto erased = map_.extract(entry);
            return true;
        }

        void clear()
        {
            rows_.clear();
            [[maybe_unused]] const auto erased = std::exchange(map_, MapT{});
        }

        /**
         * @brief Changes a value and renders its row again. It also moves if its place in the order is another one.
         *
         * @param change Called with the value.
         * @return Whether the key was there.
         */
        template <typename Fn>
        bool modify(key_type const& key, Fn&& change)
        {
            const auto found = map_.find(key);
            if (found == map_.end())
                return false;
            auto& entry = *found;
            // Tracking can apply earlier changes first, for that the row still has to show the old value.
            markAsChanged(entry);
            std::forward<Fn>(change)(entry.second);
            // Once more, in case that something in the old value updated the page when it was destroyed.
            markAsChanged(entry);
            restoreOrder(entry);
            return true;
        }

        /**
         * @brief Changes Observed members of a value. Its row is not rendered again, but moves if its place in the
         * order is another one.
         *
         * @param change Called with the value. Must not destroy something that the element of the row shows.
         * @return Whether the key was there.
         */
        template <typename Fn>
        bool update(key_type const& key, Fn&& change)
        {
            const auto found = map_.find(key);
            if (found == map_.end())
                return false;
            auto& entry = *found;
            std::forward<Fn>(change)(entry.second);
            restoreOrder(entry);
            return true;
        }

        /**
         * @brief Takes over a whole new map, for example after loading it again. Entries whose key is in both stay, and
         * keep their row and address. Values are compared with ==, different ones are replaced and rendered again.
         *
         * In ArrivalOrder the new entries are shown last.
         */
        void assign(MapT newEntries)
        {
            assignEntries(newEntries, [this](std::size_t row, Entry& entry, auto& newValue) {
                if (entry.second == newValue)
                    return;
                // Tracked before the change, like in modify. The old value is destroyed last.
                rows_[row].get();
                std::swap(entry.second, newValue);
            });
        }

        /**
         * @brief The same for values with Observed members. The rows of entries that stay are never rendered again.
         *
         * @param updateValue Called as updateValue(value, newValue) for each entry that stays, to take over the new
         * value. Must not use the map, or destroy something that the element of the row shows.
         */
        template <typename UpdateValue>
        void assign(MapT newEntries, UpdateValue&& updateValue)
        {
            assignEntries(newEntries, [&updateValue](std::size_t, Entry& entry, auto& newValue) {
                updateValue(entry.second, newValue);
            });
        }

        /// @brief Shows the entries in another order, without rendering a row again. OrderT can be a std::function.
        void sortBy(OrderT order)
        requires(!isArrivalOrder && !isKeyOrder)
        {
            order_ = std::move(order);
            showInOrder(rows_.value());
        }

      private:
        static OrderT defaultOrder()
        {
            static_assert(std::is_empty_v<OrderT>, "Give the order to the constructor, it has no default.");
            return OrderT{};
        }

        auto comesBefore() const
        {
            return [this](Entry const* lhs, Entry const* rhs) -> bool {
                if constexpr (isKeyOrder)
                    return map_.key_comp()(lhs->first, rhs->first);
                else
                    return order_(*lhs, *rhs);
            };
        }

        auto placeOf(Entry const& entry) const
        {
            return std::find(rows_.cbegin(), rows_.cend(), &entry);
        }

        auto placeOfNew(Entry const& entry) const
        {
            if constexpr (isArrivalOrder)
                return rows_.cend();
            else
                return std::upper_bound(rows_.cbegin(), rows_.cend(), &entry, comesBefore());
        }

        void markAsChanged(Entry const& entry)
        {
            rows_[static_cast<std::size_t>(placeOf(entry) - rows_.cbegin())].get();
        }

        void restoreOrder(Entry const& entry)
        {
            if constexpr (!isArrivalOrder && !isKeyOrder)
            {
                // Only this entry can be in the wrong place, the ones before and after it are in order.
                const auto from = placeOf(entry);
                auto to = std::upper_bound(rows_.cbegin(), from, &entry, comesBefore());
                if (to == from)
                    to = std::prev(std::lower_bound(std::next(from), rows_.cend(), &entry, comesBefore()));
                rows_.move(
                    static_cast<std::size_t>(from - rows_.cbegin()), static_cast<std::size_t>(to - rows_.cbegin()));
            }
        }

        void assignEntries(MapT& newEntries, auto const& updateEntry)
        {
            static_assert(
                std::allocator_traits<typename MapT::allocator_type>::is_always_equal::value,
                "Entries are moved from one map into the other, which needs equal allocators.");

            std::vector<Entry*> order;
            order.reserve(newEntries.size());
            std::vector<Entry*> gone;
            for (std::size_t row = 0; row != rows_.size(); ++row)
            {
                auto& entry = *std::as_const(rows_)[row];
                if (const auto found = newEntries.find(entry.first); found != newEntries.end())
                {
                    updateEntry(row, entry, found->second);
                    order.push_back(&entry);
                }
                else
                    gone.push_back(&entry);
            }
            for (auto& entry : newEntries)
            {
                if (!map_.contains(entry.first))
                    order.push_back(&entry);
            }

            // Every entry that has a row is in the map, until the row is erased.
            map_.merge(newEntries);
            showInOrder(std::move(order));
            // Destroyed when the map can be used again, like in erase.
            std::vector<typename MapT::node_type> erased;
            erased.reserve(gone.size());
            for (auto const* entry : gone)
                erased.push_back(map_.extract(map_.find(entry->first)));
        }

        void showInOrder(std::vector<Entry*> order)
        {
            if constexpr (!isArrivalOrder)
                std::stable_sort(order.begin(), order.end(), comesBefore());
            updateByKey(rows_, std::move(order), [](Entry* entry) {
                return entry;
            });
        }

      private:
        MapT map_{};
        OrderT order_;
        Rows rows_{};
    };
}
