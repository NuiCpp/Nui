#pragma once

#include <nui/utility/assert.hpp>

#include <interval-tree/interval_tree.hpp>
#include <interval-tree/tree_hooks.hpp>

#include <cstddef>
#include <algorithm>
#include <vector>
#include <optional>
#include <utility>

namespace Nui
{
    enum RangeOperationType
    {
        Keep = 0b0001,
        Modify = 0b0010,
        Insert = 0b0100,
        Erase = 0b1000,
        Move = 0b10000
    };

    namespace Detail
    {
        template <typename ValueType, typename IntervalKind = lib_interval_tree::closed>
        class RangeStateInterval;

        template <typename ValueType, typename IntervalKind>
        class RangeStateInterval
        {
          public:
            using value_type = ValueType;
            using interval_kind = IntervalKind;

          public:
            // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
            RangeStateInterval(value_type low, value_type high)
                : low_{low}
                , high_{high}
            {}
            // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
            void reset(value_type low, value_type high)
            {
                low_ = low;
                high_ = high;
            }
            friend bool operator==(RangeStateInterval const& lhs, RangeStateInterval const& rhs)
            {
                return lhs.low_ == rhs.low_ && lhs.high_ == rhs.high_;
            }
            friend bool operator!=(RangeStateInterval const& lhs, RangeStateInterval const& rhs)
            {
                return !(lhs == rhs);
            }
            value_type low() const
            {
                return low_;
            }
            value_type high() const
            {
                return high_;
            }
            void low(value_type value)
            {
                low_ = value;
            }
            void high(value_type value)
            {
                high_ = value;
            }
            bool overlaps(value_type l, value_type h) const
            {
                // return low_ <= h && l <= high_;
                return overlapsOrIsAdjacent(l, h);
            }
            // looks inclusive, but inclusive now means adjacent:
            bool overlaps_exclusive(value_type l, value_type h) const
            {
                return low_ <= h && l <= high_;
            }
            bool overlaps(RangeStateInterval const& other) const
            {
                // return overlaps(other.low_, other.high_);
                return overlapsOrIsAdjacent(other);
            }
            bool overlapsOrIsAdjacent(value_type l, value_type h) const
            {
                return low_ <= h + 1 && l - 1 <= high_;
            }
            bool overlapsOrIsAdjacent(RangeStateInterval const& other) const
            {
                return low_ <= other.high_ + 1 && other.low_ - 1 <= high_;
            }
            bool overlaps_exclusive(RangeStateInterval const& other) const
            {
                return overlaps_exclusive(other.low_, other.high_);
            }
            bool within(value_type value) const
            {
                return interval_kind::within(low_, high_, value);
            }
            bool within(RangeStateInterval const& other) const
            {
                return low_ <= other.low_ && high_ >= other.high_;
            }
            void shiftRight(value_type offset)
            {
                low_ += offset;
                high_ += offset;
            }
            void shiftLeft(value_type offset)
            {
                low_ -= offset;
                high_ -= offset;
            }
            bool isLeftOf(RangeStateInterval const& other) const
            {
                return high_ < other.low_;
            }
            value_type operator-(RangeStateInterval const& other) const
            {
                if (overlaps(other))
                    return 0;
                if (high_ < other.low_)
                    return other.low_ - high_;
                return low_ - other.high_;
            }
            value_type size() const
            {
                return high_ - low_;
            }
            // undefined if they do not overlap
            RangeStateInterval expand(RangeStateInterval const& other) const
            {
                const auto low = std::min(low_, other.low_);
                // +1, because if they overlap they share a side, so its not double counted
                // [0, 1] and [1, 2] -> [0, 2]
                // [8, 8] and [8, 8] -> [8, 9]
                const auto high = low + size() + other.size() + 1;
                return {low, high};
            }
            RangeStateInterval join(RangeStateInterval const& other) const
            {
                return RangeStateInterval{std::min(low_, other.low_), std::max(high_, other.high_)};
            }

          private:
            value_type low_;
            value_type high_;
        };

        struct CustomIntervalTreeNode
            : public lib_interval_tree::node<long, RangeStateInterval<long>, CustomIntervalTreeNode>
        {
            using lib_interval_tree::node<long, RangeStateInterval<long>, CustomIntervalTreeNode>::node;

            // Shifts move the interval and max of this node only. The max of its ancestors has to be recalculated
            // afterwards (recalculateMaxUpwards).
            void shiftRight(long offset)
            {
                this->interval_.low(this->interval_.low() + offset);
                this->interval_.high(this->interval_.high() + offset);
                this->max_ = this->max_ + offset;
            }

            void shiftLeft(long offset)
            {
                this->interval_.low(this->interval_.low() - offset);
                this->interval_.high(this->interval_.high() - offset);
                this->max_ = this->max_ - offset;
            }

            // Recalculates the max of this node and of all its ancestors from their intervals and children.
            void recalculateMaxUpwards()
            {
                for (auto* node = this; node != nullptr; node = node->parent_)
                {
                    node->max_ = node->interval_.high();
                    if (node->left_ != nullptr)
                        node->max_ = std::max(node->max_, node->left_->max_);
                    if (node->right_ != nullptr)
                        node->max_ = std::max(node->max_, node->right_->max_);
                }
            }
        };

        struct IntervalTreeHook : public lib_interval_tree::hooks::regular
        {
            using node_type = CustomIntervalTreeNode;
        };

        // stream iterator for intervals
        template <typename T, typename Kind>
        std::ostream& operator<<(std::ostream& os, RangeStateInterval<T, Kind> const& interval)
        {
            os << "[" << interval.low() << ", " << interval.high() << "]";
            return os;
        }
    }

    class RangeEventContext
    {
      public:
        explicit RangeEventContext()
            : RangeEventContext(false)
        {}
        explicit RangeEventContext(bool disableOptimizations)
            : trackedRanges_{}
            , operationType_{RangeOperationType::Keep}
            , nextEraseOverride_{std::nullopt}
            , fullRangeUpdate_{false}
            , disableOptimizations_{disableOptimizations}
        {}
        enum class InsertResult
        {
            Perform,
            PerformAndRetry,
            Accepted,
            Rejected
        };
        void performFullRangeUpdate()
        {
            fullRangeUpdate_ = true;
        }
        /// @brief Done before the erasure is performed:
        /// @return true if a fixup was performed
        bool eraseNotify(long low, long high)
        {
            // Applied while the erased rows still exist, because their elements can have pending changes of their own.
            if (operationType_ == RangeOperationType::Move)
                return true;
            if (operationType_ == RangeOperationType::Keep || operationType_ == RangeOperationType::Erase ||
                fullRangeUpdate_ || disableOptimizations_ || trackedRanges_.empty())
                return false;
            if (operationType_ == RangeOperationType::Modify)
                return eraseModificationFixup(low, high);
            return eraseInsertionFixup(low, high);
        }
        bool eraseNotify(std::size_t low, std::size_t high)
        {
            return eraseNotify(static_cast<long>(low), static_cast<long>(high));
        }
        /// @brief Done before the insertion is performed:
        /// @return true if the pending changes have to be applied first
        bool insertNotify() const
        {
            // Modifications are rendered from the container, an insertion would shift the rows they are read from.
            return operationType_ == RangeOperationType::Modify && !fullRangeUpdate_ && !disableOptimizations_ &&
                !trackedRanges_.empty();
        }
        /// @brief Done before rows are moved:
        /// @return true if the pending changes have to be applied first
        bool moveNotify() const
        {
            // Inserts and modifications are rendered from the container, where the rows are about to change places.
            // Erasures could wait, they are applied too to have one rule.
            return operationType_ != RangeOperationType::Keep && operationType_ != RangeOperationType::Move;
        }
        /// @param low The row that is moved, for RangeOperationType::Move.
        /// @param high Its index after the move, for RangeOperationType::Move.
        InsertResult insertModificationRange(long low, long high, RangeOperationType type)
        {
            if (disableOptimizations_)
            {
                fullRangeUpdate_ = true;
                return InsertResult::Perform;
            }

            // The full update renders this change too.
            if (fullRangeUpdate_)
                return InsertResult::Accepted;

            if (operationType_ == RangeOperationType::Keep)
            {
                operationType_ = type;
            }
            else if (operationType_ != type)
                return InsertResult::PerformAndRetry;

            switch (type)
            {
                default:
                    return InsertResult::Rejected;
                case RangeOperationType::Modify:
                {
                    // Insert and merge interval only:
                    trackedRanges_.insert_overlap({low, high});
                    break;
                }
                case RangeOperationType::Insert:
                {
                    insertInsertRange(low, high);
                    break;
                }
                case RangeOperationType::Move:
                {
                    trackedMoves_.emplace_back(low, high);
                    break;
                }
                case RangeOperationType::Erase:
                {
                    if (nextEraseOverride_)
                    {
                        const auto eraseOverride = *nextEraseOverride_;
                        nextEraseOverride_ = std::nullopt;
                        // Every erased position was a pending insert that eraseInsertionFixup cut out:
                        // nothing is left to erase from the rendered children.
                        if (eraseOverride.high() < eraseOverride.low())
                        {
                            if (trackedRanges_.empty())
                                operationType_ = RangeOperationType::Keep;
                            break;
                        }
                        insertEraseRange(eraseOverride.low(), eraseOverride.high());
                    }
                    else
                        insertEraseRange(low, high);
                    break;
                }
            }

            return InsertResult::Accepted;
        }
        InsertResult insertModificationRange(std::size_t low, std::size_t high, RangeOperationType type)
        {
            return insertModificationRange(static_cast<long>(low), static_cast<long>(high), type);
        }
        void reset(bool requireFullRangeUpdate = false)
        {
            trackedRanges_.clear();
            trackedMoves_.clear();
            fullRangeUpdate_ = requireFullRangeUpdate;
            operationType_ = RangeOperationType::Keep;
        }
        /// Everything is rendered, also the pending inserts that eraseNotify cut out for the erase that follows.
        void onFullRangeUpdateDone()
        {
            reset();
            nextEraseOverride_ = std::nullopt;
            ++fullRangeUpdateCount_;
        }
        std::size_t fullRangeUpdateCount() const noexcept
        {
            return fullRangeUpdateCount_;
        }
        /// Replacing rows can destroy components that update the page, which resets this context. Until the changes are
        /// rendered (reset), only a full range update is right.
        auto takeTrackedRanges()
        {
            auto ranges = std::move(trackedRanges_);
            reset(true);
            return ranges;
        }
        bool isInDefaultState() const
        {
            return trackedRanges_.empty() && operationType_ == RangeOperationType::Keep;
        }
        bool isFullRangeUpdate() const noexcept
        {
            return fullRangeUpdate_;
        }
        void setDisableOptimizations(bool disable) noexcept
        {
            disableOptimizations_ = disable;
        }
        auto begin() const
        {
            return trackedRanges_.begin();
        }
        auto end() const
        {
            return trackedRanges_.end();
        }
        auto rbegin() const
        {
            return trackedRanges_.rbegin();
        }
        auto rend() const
        {
            return trackedRanges_.rend();
        }
        /// Pairs of the index before and after the move, in the order they were made.
        std::vector<std::pair<long, long>> takeMoves() noexcept
        {
            return std::exchange(trackedMoves_, {});
        }
        RangeOperationType operationType() const noexcept
        {
            return operationType_;
        }

      private:
        void insertInsertRange(long low, long high)
        {
            // TODO: perform optimization using interval tree specialization for shifting subtrees.
            const auto count = high - low + 1;

            // A pending insert that holds low or ends right before it takes the new rows. Tracking them on their own
            // would make the inserts overlap, which renders rows twice or not at all.
            auto it = trackedRanges_.overlap_find({low - 1, low}, true);
            if (it != trackedRanges_.end())
            {
                auto* const interval = it.node()->interval();
                interval->high(interval->high() + count);
            }
            else
            {
                it = trackedRanges_.insert({low, high});
            }
            auto* const inserted = it.node();

            // move all subsequent intervals to the right:
            // TODO: This is the expensive part and should be optimized.
            for (++it; it != trackedRanges_.end(); ++it)
            {
                it.node()->shiftRight(count);
            }
            // Every node that did not shift but has shifted nodes below it is an ancestor of the inserted one, because
            // the shifted nodes are the ones after it.
            inserted->recalculateMaxUpwards();
        }
        void insertEraseRange(long low, long high)
        {
            auto newRange = Detail::RangeStateInterval<long>{low, high};
            const bool processed = [&newRange, this]() {
                for (auto it = trackedRanges_.begin(); it != trackedRanges_.end(); ++it)
                {
                    // Shift erasure over when previous erasures shrank the range,
                    // since erasures are replayed from the end.
                    if (it->low() < newRange.low())
                    {
                        //  +1 because the range includes its end
                        newRange.shiftRight(it->size() + 1);
                    }
                    else if (it->overlapsOrIsAdjacent(newRange))
                    {
                        do
                        {
                            newRange = it->expand(newRange);

                            // Remove the old range and insert the new one
                            it = trackedRanges_.erase(it);
                        } while (it != trackedRanges_.end() && it->overlapsOrIsAdjacent(newRange));
                        trackedRanges_.insert(newRange);
                        return true;
                    }
                    else
                    {
                        return false;
                    }
                }
                return false;
            }();
            if (!processed)
            {
                trackedRanges_.insert_overlap(newRange);
            }
        }

        /**
         * @brief This is necessary to remove previous inserts that are now erased.
         *
         * @param low
         * @param high
         */
        bool eraseInsertionFixup(long low, long high)
        {
            const auto lastInterval = *trackedRanges_.rbegin();

            // If the erase interval is left of the last insert interval, we must apply the changes and
            // retry. The following optimization would make the insert positions invalid.
            // TODO: Moving them might be possible, but expensive.
            if (high < lastInterval.high())
                return true;

            const auto eraseRange = Detail::RangeStateInterval<long>{low, high};
            // Erased positions that are pending inserts. They are cut out of the inserts and never rendered, so the
            // erase that is left for the rendered children is shorter by that many.
            long cutCount = 0;

            // if erase is completely at the end of a previous insert, we can cut the inserted elements out.
            for (auto iter = trackedRanges_.overlap_find(eraseRange, true); iter != trackedRanges_.end();
                 iter = trackedRanges_.overlap_find(eraseRange, true))
            {
                const auto insertInterval = *iter;

                // erase does not reach the end of the insert:
                if (insertInterval.high() > high)
                    break; // bail out

                trackedRanges_.erase(iter);
                // if beginning of insert is left of erase, we have to keep the left part of the insert
                if (insertInterval.low() < low)
                {
                    trackedRanges_.insert({insertInterval.low(), low - 1});
                    cutCount += insertInterval.high() - low + 1;
                }
                else
                    cutCount += insertInterval.size() + 1;
            }

            // The cut positions all lie within [low, high], so what remains of the erase on the children after the
            // flush that follows starts at low.
            if (cutCount != 0)
                nextEraseOverride_ = Detail::RangeStateInterval<long>{low, high - cutCount};

            // Other tracking cases are too complicated.
            // The reason is that cutting the intervals is not enough, we also have to modify where these insertions are
            // taken from.
            return true;
        }

        /**
         * @brief This is necessary to remove previous modifies that are now erased.
         *
         * @param low
         * @param high
         */
        bool eraseModificationFixup(long low, long high)
        {
            auto range = Detail::RangeStateInterval<long>{low, high};

            auto iter = trackedRanges_.overlap_find(range, false);

            if (iter == trackedRanges_.end())
            {
                // If we dont have an overlap, there might still be a case where modifications exists
                // after the erase. In that case we have to apply these changes immediately and retry the erase.
                // (Shifting the previous modifications would work too, but is more expensive)
                const auto lastInterval = *trackedRanges_.rbegin();

                // If the erase interval is left of the last modification interval, we must apply the changes and
                // retry. An overlap would have been found otherwise.
                return high < lastInterval.low();
            }

            // find all overlapping modifications and cut them
            for (; iter != trackedRanges_.end(); iter = trackedRanges_.overlap_find(range, false))
            {
                const auto modInterval = *iter;
                trackedRanges_.erase(iter);

                // cut erasure from found modification interval:
                // 1. erase is within modification interval:
                if (modInterval.within(range))
                {
                    if (modInterval.low() < range.low())
                        trackedRanges_.insert({modInterval.low(), range.low() - 1});
                    if (range.high() < modInterval.high())
                        trackedRanges_.insert({range.high() + 1, modInterval.high()});
                    return true; // cannot overlap any further
                }

                if (modInterval.low() < range.low())
                {
                    // 2. erase starts within modification interval:
                    trackedRanges_.insert({modInterval.low(), range.low() - 1});

                    // reduce range to right part:
                    range.low(range.low() + 1);
                    if (range.low() > range.high())
                        return true;
                }
                else if (range.high() < modInterval.high())
                {
                    // 3. erase ends within modification interval:
                    trackedRanges_.insert({range.high() + 1, modInterval.high()});

                    // reduce range to left part:
                    range.high(range.high() - 1);
                    if (range.low() > range.high())
                        return true;
                }
                else if (range.within(modInterval))
                {
                    // 4. erase encompasses modification interval, only deletion is necessary:
                    continue;
                }
                else
                {
                    NUI_ASSERT(false, "Overlap without overlapping?");
                }
            }
            return true;
        }

      private:
        lib_interval_tree::interval_tree<Detail::RangeStateInterval<long>, Detail::IntervalTreeHook> trackedRanges_;
        std::vector<std::pair<long, long>> trackedMoves_{};
        RangeOperationType operationType_;
        std::optional<Detail::RangeStateInterval<long>> nextEraseOverride_;
        std::size_t fullRangeUpdateCount_{0};
        bool fullRangeUpdate_;
        bool disableOptimizations_;
    };
}