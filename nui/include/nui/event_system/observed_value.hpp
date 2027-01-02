#pragma once

#include <nui/concepts.hpp>
#include <nui/event_system/range_event_context.hpp>
#include <nui/event_system/event_context.hpp>
#include <nui/utility/assert.hpp>
#include <nui/utility/meta/pick_first.hpp>

#include <algorithm>
#include <memory>
#include <vector>
#include <functional>
#include <type_traits>
#include <list>
#include <utility>
#include <deque>
#include <string>
#include <cassert>
#include <set>
#include <concepts>
#include <iterator>
#include <exception>
#include <unordered_map>
#include <map>

namespace Nui
{
    struct CustomEventContextFlag_t
    {};
    inline constexpr CustomEventContextFlag_t CustomEventContextFlag{};

    class ObservedBase
    {
      public:
        explicit ObservedBase(CustomEventContextFlag_t, EventContext& ctx)
            : eventContext_{&ctx}
            , attachedEvents_{}
            , attachedOneshotEvents_{}
        {}
        virtual ~ObservedBase() = default;
        ObservedBase(ObservedBase const&) = delete;
        /// Events are made for a specific observed value, only the contained value is moved.
        ObservedBase(ObservedBase&& other) noexcept
            : eventContext_{other.eventContext_}
            , attachedEvents_{}
            , attachedOneshotEvents_{}
        {}
        ObservedBase& operator=(ObservedBase const&) = delete;
        ObservedBase& operator=(ObservedBase&&) noexcept
        {
            return *this;
        }

        void attachEvent(EventContext::EventIdType eventId) const
        {
            dropRemovedEventsWhenFull(attachedEvents_);
            attachedEvents_.emplace_back(eventId);
        }
        void attachOneshotEvent(EventContext::EventIdType eventId) const
        {
            dropRemovedEventsWhenFull(attachedOneshotEvents_);
            attachedOneshotEvents_.emplace_back(eventId);
        }
        void detachEvent(EventContext::EventIdType eventId) const
        {
            attachedEvents_.erase(
                std::remove(std::begin(attachedEvents_), std::end(attachedEvents_), eventId),
                std::end(attachedEvents_));
        }

        std::size_t attachedEventCount() const
        {
            return attachedEvents_.size();
        }
        std::size_t attachedOneshotEventCount() const
        {
            return attachedOneshotEvents_.size();
        }
        std::size_t totalAttachedEventCount() const
        {
            return attachedEvents_.size() + attachedOneshotEvents_.size();
        }

        /**
         * @brief You should never need to do this.
         */
        void detachAllEvents()
        {
            attachedEvents_.clear();
            attachedOneshotEvents_.clear();
        }

        virtual void update(bool /*force*/ = false) const
        {
            NUI_ASSERT(eventContext_ != nullptr, "Event context must never be null.");

            for (auto& event : attachedEvents_)
            {
                auto activationResult = eventContext_->activateEvent(event);
                if (!activationResult.found)
                    event = EventRegistry::invalidEventId;
            }
            for (auto& event : attachedOneshotEvents_)
                eventContext_->activateEvent(event);
            attachedOneshotEvents_.clear();
            attachedEvents_.erase(
                std::remove(std::begin(attachedEvents_), std::end(attachedEvents_), EventRegistry::invalidEventId),
                std::end(attachedEvents_));
        }

        void updateNow(bool force = false) const
        {
            NUI_ASSERT(eventContext_ != nullptr, "Event context must never be null.");

            update(force);
            eventContext_->executeActiveEventsImmediately();
        }

        EventContext& eventContext() const
        {
            NUI_ASSERT(eventContext_ != nullptr, "Event context must never be null.");
            return *eventContext_;
        }

      private:
        /// Elements remove their events without telling the observed value. Checking only before the list would grow, and
        /// growing it when most events are still there, keeps attaching cheap.
        void dropRemovedEventsWhenFull(std::vector<EventContext::EventIdType>& events) const
        {
            NUI_ASSERT(eventContext_ != nullptr, "Event context must never be null.");

            if (events.size() < events.capacity())
                return;
            std::erase_if(events, [this](auto id) {
                return !eventContext_->hasEvent(id);
            });
            if (events.size() > events.capacity() / 2)
                events.reserve(events.capacity() * 2);
        }

      protected:
        EventContext* eventContext_;
        mutable std::vector<EventContext::EventIdType> attachedEvents_;
        mutable std::vector<EventContext::EventIdType> attachedOneshotEvents_;
    };

    template <typename ContainedT, typename Tags = void>
    class ModifiableObserved : public ObservedBase
    {
      public:
        using value_type = ContainedT;
        using observed_type = ContainedT;
        using tags = Tags;

      public:
        class ModificationProxy
        {
          public:
            explicit ModificationProxy(ModifiableObserved& observed)
                : observed_{&observed}
                , now_{false}
            {}
            explicit ModificationProxy(ModifiableObserved& observed, bool now)
                : observed_{&observed}
                , now_{now}
            {}
            ModificationProxy(ModificationProxy const&) = delete;
            ModificationProxy& operator=(ModificationProxy const&) = delete;
            ModificationProxy(ModificationProxy&& other) noexcept
                : observed_{other.observed_}
                , now_{other.now_}
            {
                other.observed_ = nullptr;
            }
            ModificationProxy& operator=(ModificationProxy&& other) noexcept
            {
                if (this != &other)
                {
                    observed_ = other.observed_;
                    now_ = other.now_;
                    other.observed_ = nullptr;
                }
                return *this;
            }
            ~ModificationProxy()
            {
                try
                {
                    if (observed_ == nullptr)
                        return;

                    if (now_)
                        observed_->updateNow(true);
                    else
                        observed_->update(true);
                }
                // NOLINTNEXTLINE(bugprone-empty-catch)
                catch (...)
                {
                    // TODO: log?
                }
            }
            auto& value()
            {
                return observed_->contained_;
            }
            auto* operator->()
            {
                return &observed_->contained_;
            }
            auto& operator*()
            {
                return observed_->contained_;
            }
            explicit operator ContainedT&()
            {
                return observed_->contained_;
            }

          private:
            ModifiableObserved* observed_;
            bool now_;
        };

      public:
        ModifiableObserved()
            : ObservedBase{CustomEventContextFlag, globalEventContext}
            , contained_{}
        {}
        ModifiableObserved(const ModifiableObserved&) = delete;
        ModifiableObserved(ModifiableObserved&& other) noexcept
            : ObservedBase{std::move(other)}
            , contained_{std::move(other.contained_)}
        {
            other.update(true);
        };
        ModifiableObserved& operator=(const ModifiableObserved&) = delete;
        ModifiableObserved& operator=(ModifiableObserved&& other) noexcept
        {
            if (this != &other)
            {
                ObservedBase::operator=(std::move(other));
                contained_ = std::move(other.contained_);
                update(true);
                other.update(true);
            }
            return *this;
        };
        ModifiableObserved& operator=(ContainedT const& contained)
        {
            contained_ = contained;
            update(true);
            return *this;
        }
        ModifiableObserved& operator=(ContainedT&& contained)
        {
            contained_ = std::move(contained);
            update(true);
            return *this;
        }
        ~ModifiableObserved() override = default;

        template <typename T = ContainedT>
        requires std::is_constructible_v<ContainedT, T>
        explicit ModifiableObserved(T&& t)
            : ObservedBase{CustomEventContextFlag, globalEventContext}
            , contained_{std::forward<T>(t)}
        {}

        explicit ModifiableObserved(EventContext& ctx)
            : ObservedBase{CustomEventContextFlag, ctx}
            , contained_{}
        {}

        template <typename T = ContainedT>
        requires std::is_constructible_v<ContainedT, T>
        ModifiableObserved(EventContext& ctx, T&& t)
            : ObservedBase{CustomEventContextFlag, ctx}
            , contained_{std::forward<T>(t)}
        {}

        /**
         * @brief Assign a completely new value.
         *
         * @param t
         * @return ModifiableObserved&
         */
        template <typename T = ContainedT>
        ModifiableObserved& operator=(T&& t)
        {
            contained_ = std::forward<T>(t);
            update(true);
            return *this;
        }

        template <typename T = ContainedT, typename U>
        requires PlusAssignable<T, U>
        ModifiableObserved<T, Tags>& operator+=(U const& rhs)
        {
            this->contained_ += rhs;
            update(true);
            return *this;
        }
        template <typename T = ContainedT, typename U>
        requires MinusAssignable<T, U>
        ModifiableObserved<T, Tags>& operator-=(U const& rhs)
        {
            this->contained_ -= rhs;
            update(true);
            return *this;
        }

        template <typename T = ContainedT>
        requires std::equality_comparable_with<ContainedT, T> && Fundamental<T> && Fundamental<ContainedT>
        ModifiableObserved& operator=(T&& t)
        {
            assignChecked(std::forward<T>(t));
            return *this;
        }

        template <typename T = ContainedT>
        requires std::equality_comparable_with<ContainedT, T>
        ModifiableObserved& assignChecked(T&& other)
        {
            if (contained_ != other)
            {
                contained_ = std::forward<T>(other);
                update(true);
            }
            return *this;
        }

        /**
         * @brief Can be used to make mutations to the underlying class that get commited when the returned proxy is
         * destroyed.
         *
         * @return ModificationProxy
         */
        ModificationProxy modify()
        {
            return ModificationProxy{*this};
        }

        ModificationProxy modifyNow()
        {
            return ModificationProxy{*this, true};
        }

        explicit operator bool() const
        requires std::convertible_to<ContainedT, bool>
        {
            return static_cast<bool>(contained_);
        }

        ContainedT& value()
        {
            return contained_;
        }
        ContainedT const& value() const
        {
            return contained_;
        }
        ContainedT& operator*()
        {
            return contained_;
        }
        ContainedT const& operator*() const
        {
            return contained_;
        }
        ContainedT* operator->()
        {
            return &contained_;
        }
        ContainedT const* operator->() const
        {
            return &contained_;
        }

        /**
         * @brief Sets the value without making an update.
         */
        template <typename T>
        requires std::constructible_from<ContainedT, T>
        void assignWithoutUpdate(T&& t)
        {
            contained_ = std::forward<ContainedT>(t);
        }

      protected:
        ContainedT contained_;
    };

    template <typename ContainerT, typename Tags = void>
    class ObservedContainer;

    namespace ContainerWrapUtility
    {
        template <typename T, typename ContainerT, typename Tags = void>
        class ReferenceWrapper
        {
          public:
            ReferenceWrapper(ObservedContainer<ContainerT, Tags>* owner, std::size_t pos, T& ref)
                : owner_{owner}
                , pos_{pos}
                , ref_{&ref}
            {}
            ReferenceWrapper(ReferenceWrapper const&) = default;
            ReferenceWrapper(ReferenceWrapper&& other) noexcept
                : owner_{other.owner_}
                , pos_{other.pos_}
                , ref_{other.ref_}
            {
                other.owner_ = nullptr;
                other.pos_ = 0;
                other.ref_ = nullptr;
            }
            /// A named wrapper refers to the other row afterwards, no row changes. Also in for (auto&& row : rows).
            ReferenceWrapper& operator=(ReferenceWrapper const&) & = default;
            ReferenceWrapper& operator=(ReferenceWrapper&& other) & noexcept
            {
                if (this != &other)
                {
                    owner_ = other.owner_;
                    pos_ = other.pos_;
                    ref_ = other.ref_;
                    other.owner_ = nullptr;
                    other.pos_ = 0;
                    other.ref_ = nullptr;
                }
                return *this;
            }
            /// Copies the row: rows[0] = rows[1].
            ReferenceWrapper& operator=(ReferenceWrapper const& other) &&
            {
                return *this = T(*other.ref_);
            }
            ~ReferenceWrapper() = default;
            // NOLINTNEXTLINE(hicpp-explicit-conversions)
            operator T&()
            {
                return *ref_;
            }
            T& operator*()
            {
                owner_->insertRangeChecked(pos_, pos_, RangeOperationType::Modify);
                return *ref_;
            }
            T const& operator*() const
            {
                return *ref_;
            }
            T* operator->()
            {
                owner_->insertRangeChecked(pos_, pos_, RangeOperationType::Modify);
                return ref_;
            }
            T const* operator->() const
            {
                return ref_;
            }
            T& get()
            {
                owner_->insertRangeChecked(pos_, pos_, RangeOperationType::Modify);
                return *ref_;
            }
            T const& getReadonly()
            {
                return *ref_;
            }
            /// The old value is destroyed last. Tracking can execute events first, also those of an element that shows
            /// something in the old value.
            ReferenceWrapper& operator=(T val)
            {
                std::swap(*ref_, val);
                owner_->insertRangeChecked(pos_, pos_, RangeOperationType::Modify);
                return *this;
            }
            bool operator==(ReferenceWrapper const& other) const
            {
                return *ref_ == *other.ref_;
            }
            bool operator==(T const& other) const
            {
                return *ref_ == other;
            }

          protected:
            ObservedContainer<ContainerT, Tags>* owner_;
            std::size_t pos_;
            T* ref_;
        };

        template <typename T, typename ContainerT, typename Tags = void>
        auto& unwrapReferenceWrapper(ReferenceWrapper<T, ContainerT, Tags>& wrapper)
        {
            return wrapper.get();
        }
        template <typename T, typename ContainerT, typename Tags = void>
        auto const& unwrapReferenceWrapper(ReferenceWrapper<T, ContainerT, Tags> const& wrapper)
        {
            return wrapper.get();
        }
        auto& unwrapReferenceWrapper(auto& ref)
        {
            return ref;
        }
        auto const& unwrapReferenceWrapper(auto const& ref)
        {
            return ref;
        }

        template <typename T, typename ContainerT, typename Tags = void>
        class PointerWrapper
        {
          public:
            PointerWrapper(ObservedContainer<ContainerT, Tags>* owner, std::size_t pos, T* ptr) noexcept
                : owner_{owner}
                , pos_{pos}
                , ptr_{ptr}
            {}
            // NOLINTNEXTLINE(hicpp-explicit-conversions)
            operator T&()
            {
                return *ptr_;
            }
            T& operator*()
            {
                owner_->insertRangeChecked(pos_, pos_, RangeOperationType::Modify);
                return *ptr_;
            }
            T const& operator*() const
            {
                return *ptr_;
            }
            T* operator->()
            {
                owner_->insertRangeChecked(pos_, pos_, RangeOperationType::Modify);
                return ptr_;
            }
            T const* operator->() const
            {
                return ptr_;
            }
            T& get()
            {
                owner_->insertRangeChecked(pos_, pos_, RangeOperationType::Modify);
                return *ptr_;
            }
            T const& getReadonly()
            {
                return *ptr_;
            }
            PointerWrapper& operator=(T* ptr)
            {
                ptr_ = ptr;
                owner_->insertRangeChecked(pos_, pos_, RangeOperationType::Modify);
                return *this;
            }

          protected:
            ObservedContainer<ContainerT, Tags>* owner_;
            std::size_t pos_;
            T* ptr_;
        };

        template <typename WrappedIterator, typename ContainerT, typename Tags = void>
        class IteratorWrapper
        {
          public:
            using iterator_category = std::random_access_iterator_tag;
            using value_type = typename WrappedIterator::value_type;
            using difference_type = typename WrappedIterator::difference_type;
            using pointer = PointerWrapper<value_type, ContainerT, Tags>;
            using reference = ReferenceWrapper<value_type, ContainerT, Tags>;

          public:
            IteratorWrapper(ObservedContainer<ContainerT, Tags>* owner, WrappedIterator it)
                : owner_{owner}
                , it_{std::move(it)}
            {}
            IteratorWrapper(IteratorWrapper const&) = default;
            IteratorWrapper(IteratorWrapper&&) = default;
            IteratorWrapper& operator=(IteratorWrapper const&) = default;
            IteratorWrapper& operator=(IteratorWrapper&&) = default;
            ~IteratorWrapper() = default;
            IteratorWrapper& operator+=(difference_type n)
            {
                it_ += n;
                return *this;
            }
            IteratorWrapper& operator-=(difference_type n)
            {
                it_ -= n;
                return *this;
            }
            IteratorWrapper& operator++()
            {
                ++it_;
                return *this;
            }
            IteratorWrapper operator++(int)
            {
                return IteratorWrapper{it_++};
            }
            IteratorWrapper& operator--()
            {
                --it_;
                return *this;
            }
            IteratorWrapper operator--(int)
            {
                return IteratorWrapper{it_--};
            }
            friend IteratorWrapper operator+(IteratorWrapper const& wrap, difference_type n)
            {
                return IteratorWrapper{wrap.owner_, wrap.it_ + n};
            }
            friend IteratorWrapper operator-(IteratorWrapper const& wrap, difference_type n)
            {
                return IteratorWrapper{wrap.owner_, wrap.it_ - n};
            }
            difference_type operator-(IteratorWrapper const& other) const
            {
                return it_ - other.it_;
            }
            auto operator*()
            {
                if constexpr (std::is_same_v<WrappedIterator, typename ContainerT::reverse_iterator>)
                    return ReferenceWrapper<value_type, ContainerT, Tags>{
                        owner_,
                        owner_->contained_.size() - static_cast<std::size_t>(1) -
                            static_cast<std::size_t>(it_ - owner_->contained_.rbegin()),
                        *it_};
                else
                    return ReferenceWrapper<value_type, ContainerT, Tags>{
                        owner_, static_cast<std::size_t>(it_ - owner_->contained_.begin()), *it_};
            }
            auto operator*() const
            {
                return *it_;
            }
            auto operator->()
            {
                if constexpr (std::is_same_v<WrappedIterator, typename ContainerT::reverse_iterator>)
                    return PointerWrapper<value_type, ContainerT, Tags>{
                        owner_,
                        owner_->contained_.size() - static_cast<std::size_t>(1) -
                            static_cast<std::size_t>(it_ - owner_->contained_.rbegin()),
                        &*it_};
                else
                    return PointerWrapper<value_type, ContainerT, Tags>{
                        owner_, static_cast<std::size_t>(it_ - owner_->contained_.begin()), &*it_};
            }
            auto operator->() const
            {
                return &*it_;
            }
            IteratorWrapper operator[](std::size_t offset) const
            {
                return IteratorWrapper{owner_, it_[offset]};
            }
            bool operator<(IteratorWrapper const& other) const
            {
                return it_ < other.it_;
            }
            bool operator>(IteratorWrapper const& other) const
            {
                return it_ > other.it_;
            }
            bool operator<=(IteratorWrapper const& other) const
            {
                return it_ <= other.it_;
            }
            bool operator>=(IteratorWrapper const& other) const
            {
                return it_ >= other.it_;
            }
            bool operator==(IteratorWrapper const& other) const
            {
                return it_ == other.it_;
            }
            WrappedIterator getWrapped() const
            {
                return it_;
            }

          private:
            ObservedContainer<ContainerT, Tags>* owner_;
            WrappedIterator it_;
        };
    };

    template <typename ContainerT, typename Tags>
    class ObservedContainer : public ModifiableObserved<ContainerT, Tags>
    {
      public:
        using observed_type = ContainerT;
        friend class ContainerWrapUtility::ReferenceWrapper<typename ContainerT::value_type, ContainerT, Tags>;
        friend class ContainerWrapUtility::PointerWrapper<typename ContainerT::value_type, ContainerT, Tags>;

        using value_type = typename ContainerT::value_type;
        using allocator_type = typename ContainerT::allocator_type;
        using size_type = typename ContainerT::size_type;
        using difference_type = typename ContainerT::difference_type;
        using reference = ContainerWrapUtility::ReferenceWrapper<typename ContainerT::value_type, ContainerT, Tags>;
        using const_reference = typename ContainerT::const_reference;
        using pointer = ContainerWrapUtility::PointerWrapper<typename ContainerT::value_type, ContainerT, Tags>;
        using const_pointer = typename ContainerT::const_pointer;

        using iterator = ContainerWrapUtility::IteratorWrapper<typename ContainerT::iterator, ContainerT, Tags>;
        using const_iterator = typename ContainerT::const_iterator;
        using reverse_iterator =
            ContainerWrapUtility::IteratorWrapper<typename ContainerT::reverse_iterator, ContainerT, Tags>;
        using const_reverse_iterator = typename ContainerT::const_reverse_iterator;

        using ModifiableObserved<ContainerT, Tags>::contained_;

      public:
        explicit ObservedContainer(EventContext& ctx)
            : ModifiableObserved<ContainerT, Tags>{ctx}
        {}
        explicit ObservedContainer()
            : ModifiableObserved<ContainerT, Tags>{}
        {}
        template <typename T = ContainerT>
        requires std::constructible_from<ContainerT, T>
        ObservedContainer(EventContext& ctx, T&& t)
            : ModifiableObserved<ContainerT, Tags>{ctx, std::forward<T>(t)}
        {}
        template <typename T = ContainerT>
        requires std::constructible_from<ContainerT, T>
        explicit ObservedContainer(T&& t)
            : ModifiableObserved<ContainerT, Tags>{std::forward<T>(t)}
        {}

        ObservedContainer(const ObservedContainer&) = delete;
        // Ranges are rendered from a specific observed container, so their contexts stay with it.
        ObservedContainer(ObservedContainer&& other) noexcept
            : ModifiableObserved<ContainerT, Tags>{std::move(other)}
        {
            other.forEachReaderContext([](RangeEventContext& c) {
                c.reset(true);
            });
        }
        ObservedContainer& operator=(const ObservedContainer&) = delete;
        ObservedContainer& operator=(ObservedContainer&& other) noexcept
        {
            if (this != &other)
            {
                *this = std::move(other.contained_);
                other.update(true);
            }
            return *this;
        }
        ~ObservedContainer()
        {
            if (readerContexts_)
                ObservedBase::eventContext_->removeAfterEffect(afterEffectId_);
        }

        constexpr auto map(auto&& function) const;
        constexpr auto map(auto&& function);

        template <typename T = ContainerT>
        ObservedContainer& operator=(T&& t)
        {
            if constexpr (keepsReplacedRows && std::is_same_v<T, ContainerT>)
            {
                const auto old = std::exchange(contained_, std::move(t));
                update(true);
            }
            else
            {
                replaceRows([&t](ContainerT& rows) {
                    rows = std::forward<T>(t);
                });
            }
            return *this;
        }
        template <typename T = ContainerT>
        requires std::equality_comparable_with<ContainerT, T>
        ObservedContainer& assignChecked(T&& other)
        {
            if (contained_ != other)
                *this = std::forward<T>(other);
            return *this;
        }
        /// Ranges show the new rows after the next update of this container. Until then, nothing that the elements of
        /// the old rows show may be updated, because those rows are gone already.
        template <typename T>
        requires std::constructible_from<ContainerT, T>
        void assignWithoutUpdate(T&& t)
        {
            ModifiableObserved<ContainerT, Tags>::assignWithoutUpdate(std::forward<T>(t));
            forEachReaderContext([](RangeEventContext& c) { c.reset(true); });
        }
        void assign(size_type count, const value_type& value)
        {
            replaceRows([&](ContainerT& rows) {
                rows.assign(count, value);
            });
        }
        template <typename Iterator>
        void assign(Iterator first, Iterator last)
        {
            replaceRows([&](ContainerT& rows) {
                rows.assign(first, last);
            });
        }
        void assign(std::initializer_list<value_type> ilist)
        {
            replaceRows([&](ContainerT& rows) {
                rows.assign(ilist);
            });
        }

        // Element access
        reference front()
        {
            return reference{this, 0, contained_.front()};
        }
        const_reference front() const
        {
            return contained_.front();
        }
        reference back()
        {
            return reference{this, contained_.size() - 1, contained_.back()};
        }
        const_reference back() const
        {
            return contained_.back();
        }
        pointer data() noexcept
        {
            return pointer{this, 0, contained_.data()};
        }
        const_pointer data() const noexcept
        {
            return contained_.data();
        }
        reference at(size_type pos)
        {
            return reference{this, pos, contained_.at(pos)};
        }
        const_reference at(size_type pos) const
        {
            return contained_.at(pos);
        }
        reference operator[](size_type pos)
        {
            return reference{this, pos, contained_[pos]};
        }
        const_reference operator[](size_type pos) const
        {
            return contained_[pos];
        }

        // Iterators
        iterator begin() noexcept
        {
            return iterator{this, contained_.begin()};
        }
        const_iterator begin() const noexcept
        {
            return contained_.begin();
        }
        iterator end() noexcept
        {
            return iterator{this, contained_.end()};
        }
        const_iterator end() const noexcept
        {
            return contained_.end();
        }
        const_iterator cbegin() const noexcept
        {
            return contained_.cbegin();
        }
        const_iterator cend() const noexcept
        {
            return contained_.cend();
        }
        reverse_iterator rbegin() noexcept
        {
            return reverse_iterator{this, contained_.rbegin()};
        }
        const_reverse_iterator rbegin() const noexcept
        {
            return contained_.rbegin();
        }
        reverse_iterator rend() noexcept
        {
            return reverse_iterator{this, contained_.rend()};
        }
        const_reverse_iterator rend() const noexcept
        {
            return contained_.rend();
        }
        const_reverse_iterator crbegin() const noexcept
        {
            return contained_.crbegin();
        }
        const_reverse_iterator crend() const noexcept
        {
            return contained_.crend();
        }

        // Capacity
        bool empty() const noexcept
        {
            return contained_.empty();
        }
        std::size_t size() const noexcept
        {
            return contained_.size();
        }
        template <typename U = ContainerT>
        Detail::PickFirst_t<std::size_t, decltype(std::declval<U>().max_size())> max_size() const noexcept
        {
            return contained_.max_size();
        }
        template <typename U = ContainerT>
        Detail::PickFirst_t<void, decltype(std::declval<U>().reserve(std::declval<std::size_t>()))>
        reserve(size_type capacity)
        {
            return contained_.reserve(capacity);
        }
        template <typename U = ContainerT>
        Detail::PickFirst_t<std::size_t, decltype(std::declval<U>().capacity())> capacity() const noexcept
        {
            return contained_.capacity();
        }
        template <typename U = ContainerT>
        Detail::PickFirst_t<void, decltype(std::declval<U>().shrink_to_fit())> shrink_to_fit()
        {
            return contained_.shrink_to_fit();
        }

        // Modifiers
        void clear()
        {
            replaceRows([](ContainerT& rows) {
                rows.clear();
            });
        }
        template <typename U = ContainerT>
        Detail::PickFirst_t<
            std::pair<typename ContainerT::iterator, bool>,
            decltype(std::declval<U>().insert(std::declval<const value_type&>()))>
        insert(const value_type& value)
        {
            NUI_ASSERT(ObservedBase::eventContext_ != nullptr, "Event context must never be null.");

            const auto result = contained_.insert(value);
            forEachReaderContext([](RangeEventContext& c) { c.performFullRangeUpdate(); });
            update();
            ObservedBase::eventContext_->executeActiveEventsImmediately();
            return result;
        }
        template <typename U = ContainerT>
        Detail::PickFirst_t<
            std::pair<typename ContainerT::iterator, bool>,
            decltype(std::declval<U>().insert(std::declval<value_type&&>()))>
        insert(value_type&& value)
        {
            NUI_ASSERT(ObservedBase::eventContext_ != nullptr, "Event context must never be null.");

            const auto result = contained_.insert(std::move(value));
            forEachReaderContext([](RangeEventContext& c) { c.performFullRangeUpdate(); });
            update();
            ObservedBase::eventContext_->executeActiveEventsImmediately();
            return result;
        }
        iterator insert(iterator pos, const value_type& value)
        {
            return insert(pos.getWrapped(), value);
        }
        iterator insert(const_iterator pos, const value_type& value)
        {
            const auto distance = pos - cbegin();
            insertNotify();
            auto it = contained_.insert(pos, value);
            insertRangeChecked(distance, distance, RangeOperationType::Insert);
            return iterator{this, it};
        }
        iterator insert(iterator pos, value_type&& value)
        {
            return insert(pos.getWrapped(), std::move(value));
        }
        iterator insert(const_iterator pos, value_type&& value)
        {
            const auto distance = pos - cbegin();
            insertNotify();
            auto it = contained_.insert(pos, std::move(value));
            insertRangeChecked(distance, distance, RangeOperationType::Insert);
            return iterator{this, it};
        }
        iterator insert(iterator pos, size_type count, const value_type& value)
        {
            return insert(pos.getWrapped(), count, value);
        }
        iterator insert(const_iterator pos, size_type count, const value_type& value)
        {
            const auto distance = pos - cbegin();
            insertNotify();
            auto it = contained_.insert(pos, count, value);
            insertRangeChecked(distance, distance + count - 1, RangeOperationType::Insert);
            return iterator{this, it};
        }
        template <typename Iterator>
        iterator insert(iterator pos, Iterator first, Iterator last)
        {
            return insert(pos.getWrapped(), first, last);
        }
        template <typename Iterator>
        iterator insert(const_iterator pos, Iterator first, Iterator last)
        {
            const auto distance = pos - cbegin();
            insertNotify();
            auto it = contained_.insert(pos, first, last);
            insertRangeChecked(distance, distance + std::distance(first, last) - 1, RangeOperationType::Insert);
            return iterator{this, it};
        }
        iterator insert(iterator pos, std::initializer_list<value_type> ilist)
        {
            return insert(pos.getWrapped(), ilist);
        }
        iterator insert(const_iterator pos, std::initializer_list<value_type> ilist)
        {
            const auto distance = pos - cbegin();
            insertNotify();
            auto it = contained_.insert(pos, ilist);
            insertRangeChecked(distance, distance + ilist.size() - 1, RangeOperationType::Insert);
            return iterator{this, it};
        }
        template <typename... Args>
        iterator emplace(const_iterator pos, Args&&... args)
        {
            const auto distance = pos - cbegin();
            insertNotify();
            auto it = contained_.emplace(pos, std::forward<Args>(args)...);
            insertRangeChecked(distance, distance, RangeOperationType::Insert);
            return iterator{this, it};
        }
        iterator erase(iterator pos)
        {
            const auto distance = pos - begin();
            const auto erased = eraseNotify(distance, distance);
            auto it = contained_.erase(pos.getWrapped());
            insertRangeChecked(distance, distance, RangeOperationType::Erase);
            return iterator{this, it};
        }
        iterator erase(const_iterator pos)
        {
            const auto distance = pos - cbegin();
            const auto erased = eraseNotify(distance, distance);
            auto it = contained_.erase(pos);
            insertRangeChecked(distance, distance, RangeOperationType::Erase);
            return iterator{this, it};
        }
        iterator erase(iterator first, iterator last)
        {
            const auto distance = first - begin();
            const auto distance2 = std::distance(first, last);
            const auto erased = eraseNotify(distance, distance + distance2 - 1);
            auto it = contained_.erase(first.getWrapped(), last.getWrapped());
            insertRangeChecked(distance, distance + distance2 - 1, RangeOperationType::Erase);
            return iterator{this, it};
        }
        iterator erase(const_iterator first, const_iterator last)
        {
            const auto distance = first - cbegin();
            const auto distance2 = std::distance(first, last);
            const auto erased = eraseNotify(distance, distance + distance2 - 1);
            auto it = contained_.erase(first, last);
            insertRangeChecked(distance, distance + distance2 - 1, RangeOperationType::Erase);
            return iterator{this, it};
        }
        template <typename U = ContainerT>
        Detail::PickFirst_t<void, decltype(std::declval<U>().push_back(std::declval<const value_type&>()))>
        push_back(const value_type& value)
        {
            insertNotify();
            contained_.push_back(value);
            insertRangeChecked(size() - 1, size() - 1, RangeOperationType::Insert);
        }
        template <typename U = ContainerT>
        Detail::PickFirst_t<void, decltype(std::declval<U>().push_back(std::declval<value_type>()))>
        push_back(value_type&& value)
        {
            insertNotify();
            contained_.push_back(std::move(value));
            insertRangeChecked(size() - 1, size() - 1, RangeOperationType::Insert);
        }
        template <typename U = ContainerT>
        Detail::PickFirst_t<void, decltype(std::declval<U>().push_front(std::declval<const value_type&>()))>
        push_front(const value_type& value)
        {
            insertNotify();
            contained_.push_front(value);
            insertRangeChecked(0, 0, RangeOperationType::Insert);
        }
        template <typename U = ContainerT>
        Detail::PickFirst_t<void, decltype(std::declval<U>().push_front(std::declval<value_type>()))>
        push_front(value_type&& value)
        {
            insertNotify();
            contained_.push_front(std::move(value));
            insertRangeChecked(0, 0, RangeOperationType::Insert);
        }
        template <typename... Args>
        void emplace_back(Args&&... args)
        {
            insertNotify();
            contained_.emplace_back(std::forward<Args>(args)...);
            insertRangeChecked(size() - 1, size() - 1, RangeOperationType::Insert);
        }
        template <typename U = ContainerT, typename... Args>
        Detail::PickFirst_t<void, decltype(std::declval<U>().emplace_front())> emplace_front(Args&&... args)
        {
            insertNotify();
            contained_.emplace_front(std::forward<Args>(args)...);
            insertRangeChecked(0, 0, RangeOperationType::Insert);
        }
        void pop_back()
        {
            if (contained_.empty())
                return;
            const auto erased = eraseNotify(size() - 1, size() - 1);
            contained_.pop_back();
            insertRangeChecked(size(), size(), RangeOperationType::Erase);
        }
        template <typename U = ContainerT>
        Detail::PickFirst_t<void, decltype(std::declval<U>().pop_front())> pop_front()
        {
            if (contained_.empty())
                return;
            const auto erased = eraseNotify(0, 0);
            contained_.pop_front();
            insertRangeChecked(0, 0, RangeOperationType::Erase);
        }
        template <typename U = ContainerT>
        Detail::PickFirst_t<void, decltype(std::declval<U>().resize(std::declval<std::size_t>()))>
        resize(size_type count)
        {
            const auto sizeBefore = contained_.size();
            const auto erased = count < sizeBefore ? eraseNotify(count, sizeBefore - 1) : ErasedRows{};
            if (sizeBefore < count)
                insertNotify();
            contained_.resize(count);
            if (sizeBefore < count)
            {
                insertRangeChecked(sizeBefore, count - 1, RangeOperationType::Insert);
            }
            else if (count < sizeBefore)
            {
                insertRangeChecked(count, sizeBefore - 1, RangeOperationType::Erase);
            }
        }
        template <typename U = ContainerT>
        Detail::PickFirst_t<
            void,
            decltype(std::declval<U>().resize(std::declval<std::size_t>(), std::declval<value_type const&>()))>
        resize(size_type count, value_type const& fillValue)
        {
            const auto sizeBefore = contained_.size();
            const auto erased = count < sizeBefore ? eraseNotify(count, sizeBefore - 1) : ErasedRows{};
            if (sizeBefore < count)
                insertNotify();
            contained_.resize(count, fillValue);
            if (sizeBefore < count)
            {
                insertRangeChecked(sizeBefore, count - 1, RangeOperationType::Insert);
            }
            else if (count < sizeBefore)
            {
                insertRangeChecked(count, sizeBefore - 1, RangeOperationType::Erase);
            }
        }
        /**
         * @brief Moves a row. Its element on the page moves along and is not rendered again.
         *
         * The row renderer is not called, so an index it got as an argument keeps its old value. Elements that refer to
         * something in the row, for example an Observed, need the row to keep its address. Store such rows behind a
         * pointer.
         *
         * @param from The index of the row.
         * @param to The index of the row after the move, the rows in between shift by one.
         */
        void move(size_type from, size_type to)
        requires requires(ContainerT& container) { container[0]; }
        {
            if (from == to)
                return;
            moveNotify();
            const auto at = [this](size_type index) {
                return contained_.begin() + static_cast<difference_type>(index);
            };
            if (from < to)
                std::rotate(at(from), at(from + 1), at(to + 1));
            else
                std::rotate(at(to), at(from), at(from + 1));
            insertRangeChecked(from, to, RangeOperationType::Move);
        }
        /**
         * @brief Swaps two rows. Their elements on the page move along and are not rendered again.
         *
         * The same applies to the row index and to references as for move.
         */
        void swap(size_type lhs, size_type rhs)
        requires requires(ContainerT& container) { container[0]; }
        {
            if (lhs == rhs)
                return;
            if (rhs < lhs)
                std::swap(lhs, rhs);
            moveNotify();
            std::iter_swap(
                contained_.begin() + static_cast<difference_type>(lhs),
                contained_.begin() + static_cast<difference_type>(rhs));
            insertRangeChecked(lhs, rhs, RangeOperationType::Move);
            if (rhs - lhs > 1)
                insertRangeChecked(rhs - 1, lhs, RangeOperationType::Move);
        }
        void swap(ContainerT& other)
        {
            contained_.swap(other);
            forEachReaderContext([](RangeEventContext& c) { c.reset(true); });
            update();
        }

        // Other
        ContainerT& value()
        {
            return contained_;
        }
        ContainerT const& value() const
        {
            return contained_;
        }
        /// @return Expires when this container is destroyed.
        std::weak_ptr<void> attachReaderContext(std::shared_ptr<RangeEventContext> const& ctx) const
        {
            if (!readerContexts_)
            {
                readerContexts_ = std::make_shared<std::vector<std::weak_ptr<RangeEventContext>>>();
                afterEffectId_ = registerAfterEffect();
            }
            // Rendered by a destructor of a row that is erased right now, then it waits for the rows like the others.
            if (isErasing())
                ctx->beginErase(0, -1);
            readerContexts_->emplace_back(ctx);
            return readerContexts_;
        }

        std::size_t readerContextCount() const
        {
            return readerContexts_ ? readerContexts_->size() : 0;
        }

      protected:
        void update(bool force = false) const override
        {
            if (force)
                forEachReaderContext([](RangeEventContext& c) { c.reset(true); });
            if (readerContexts_)
                ObservedBase::eventContext_->activateAfterEffect(afterEffectId_);
            ObservedBase::update(force);
        }

      protected:
        template <typename Fn>
        void forEachReaderContext(Fn const& fn) const
        {
            if (!readerContexts_)
                return;
            auto& readers = *readerContexts_;
            auto it = readers.begin();
            while (it != readers.end())
            {
                if (auto shared = it->lock())
                {
                    if constexpr (std::is_invocable_v<Fn const&, std::shared_ptr<RangeEventContext> const&>)
                        fn(shared);
                    else
                        fn(*shared);
                    ++it;
                }
                else
                {
                    it = readers.erase(it);
                }
            }
        }

        void insertRangeChecked(std::size_t low, std::size_t high, RangeOperationType type)
        {
            // The flush before a retry renders the change in the contexts that took it already. Only the ones that
            // could not take it are asked again, the others would render it twice. Modifications are asked of all
            // contexts again, because they can be tracked before the element changes.
            std::vector<std::shared_ptr<RangeEventContext>> retryContexts;
            std::function<void(int)> doInsert;
            doInsert = [&](int retries) {
                NUI_ASSERT(ObservedBase::eventContext_ != nullptr, "Event context must never be null.");

                bool needsFlush = false;
                bool rejected = false;
                std::vector<std::shared_ptr<RangeEventContext>> contextsToRetry;
                auto const insert = [&](std::shared_ptr<RangeEventContext> const& c) {
                    auto const r = c->insertModificationRange(low, high, type);
                    if (r == RangeEventContext::InsertResult::Perform)
                        needsFlush = true;
                    else if (r == RangeEventContext::InsertResult::PerformAndRetry)
                        contextsToRetry.push_back(c);
                    else if (r == RangeEventContext::InsertResult::Rejected)
                        rejected = true;
                };
                if (retries == 0 || type == RangeOperationType::Modify)
                    forEachReaderContext(insert);
                else
                    std::for_each(retryContexts.begin(), retryContexts.end(), insert);
                const bool needsRetry = !contextsToRetry.empty();
                retryContexts = std::move(contextsToRetry);
                std::vector<std::size_t> fullUpdatesBefore;
                for (auto const& c : retryContexts)
                    fullUpdatesBefore.push_back(c->fullRangeUpdateCount());

                if (needsFlush && !needsRetry)
                {
                    update();
                    ObservedBase::eventContext_->executeActiveEventsImmediately();
                }
                else if (needsRetry)
                {
                    update();
                    ObservedBase::eventContext_->executeActiveEventsImmediately();

                    // Rendered from the changed container by the flush, asked again it would show the change twice.
                    std::size_t index = 0;
                    std::erase_if(retryContexts, [&](std::shared_ptr<RangeEventContext> const& c) {
                        return c->fullRangeUpdateCount() != fullUpdatesBefore[index++];
                    });

                    if (retries < 3)
                        doInsert(retries + 1);
                    else
                    {
                        forEachReaderContext([](RangeEventContext& c) { c.reset(true); });
                        update();
                        ObservedBase::eventContext_->executeActiveEventsImmediately();
                        // The full range update renders the change, but this should never be necessary.
                        NUI_ASSERT(false, "Range tracking did not settle after 3 flushes, rendered the range anew.");
                        return;
                    }
                }
                else if (rejected)
                {
                    forEachReaderContext([](RangeEventContext& c) { c.reset(true); });
                    update();
                    ObservedBase::eventContext_->executeActiveEventsImmediately();
                    NUI_ASSERT(false, "Range tracking rejected a change, rendered the range anew.");
                    return;
                }
                else
                {
                    // all Accepted (or no readers)
                    update();
                }
            };

            doInsert(0);
        }

        auto registerAfterEffect() const
        {
            NUI_ASSERT(ObservedBase::eventContext_ != nullptr, "Event context must never be null.");
            return ObservedBase::eventContext_->registerAfterEffect(
                Event{[weakReaders = std::weak_ptr<std::vector<std::weak_ptr<RangeEventContext>>>{
                          readerContexts_}](EventContext::EventIdType) {
                    auto sharedReaders = weakReaders.lock();
                    if (!sharedReaders)
                        return false;
                    for (auto& w : *sharedReaders)
                    {
                        // Changes that no element rendered are left for a full range update.
                        if (auto r = w.lock())
                            r->reset(r->isFullRangeUpdate() || !r->isInDefaultState());
                    }
                    return true;
                }});
        }

        void insertNotify()
        {
            bool anyPendingChange = false;
            forEachReaderContext([&](RangeEventContext& c) {
                if (c.insertNotify())
                    anyPendingChange = true;
            });
            if (anyPendingChange) // FORCE update:
            {
                update();
                ObservedBase::eventContext_->executeActiveEventsImmediately();
            }
        }

        void moveNotify()
        {
            bool anyPendingChange = false;
            forEachReaderContext([&](RangeEventContext& c) {
                if (c.moveNotify())
                    anyPendingChange = true;
            });
            if (anyPendingChange) // FORCE update:
            {
                update();
                ObservedBase::eventContext_->executeActiveEventsImmediately();
            }
        }

        /// Old rows are destroyed after the change is tracked. Their destructors can update the page, which must not
        /// happen while the container changes, or while elements of destroyed rows are still shown.
        static constexpr bool keepsReplacedRows =
            !std::is_trivially_destructible_v<value_type> && requires(ContainerT& container) { container.front(); };

        /// What shows the list with observe is not attached while its event waits for the update.
        bool mayShowRows() const
        {
            return !contained_.empty() &&
                (this->totalAttachedEventCount() != 0 || ObservedBase::eventContext_->hasActiveEvents());
        }

        /// @param fill Gives the new rows to the container it is called with.
        template <typename Fn>
        void replaceRows(Fn const& fill)
        {
            if constexpr (keepsReplacedRows)
            {
                if (mayShowRows())
                {
                    ContainerT rows{contained_.get_allocator()};
                    // Rows that are added later do not move in memory, if they did not before.
                    if constexpr (requires { rows.reserve(contained_.capacity()); })
                        rows.reserve(contained_.capacity());
                    fill(rows);
                    const auto old = std::exchange(contained_, std::move(rows));
                    update(true);
                    return;
                }
            }
            fill(contained_);
            update(true);
        }

        bool isErasing() const
        {
            if (!readerContexts_)
                return false;
            // They are always marked together.
            for (auto const& weak : *readerContexts_)
            {
                if (auto const context = weak.lock())
                    return context->isErasing();
            }
            return false;
        }

        /// Has to live until the erase is tracked.
        struct ErasedRows
        {
            ObservedContainer* erasing;
            std::vector<value_type> rows;

            explicit ErasedRows(ObservedContainer* erasing = nullptr, std::vector<value_type> rows = {})
                : erasing{erasing}
                , rows{std::move(rows)}
            {}
            ErasedRows(ErasedRows const&) = delete;
            ErasedRows(ErasedRows&&) = delete;
            ErasedRows& operator=(ErasedRows const&) = delete;
            ErasedRows& operator=(ErasedRows&&) = delete;
            ~ErasedRows()
            {
                // The container threw, what it holds now is not known.
                if (erasing != nullptr && erasing->isErasing())
                {
                    erasing->forEachReaderContext([](RangeEventContext& c) {
                        c.endErase();
                    });
                    erasing->update(true);
                }
            }
        };

        /// Moving a row that is held by value activates the events of an Observed inside of it, and breaks what refers
        /// to the row. These rows are destroyed by the container, which can not be read meanwhile.
        void beginErase(std::size_t index, std::size_t high)
        {
            const auto isRange = [this](EventContext::EventIdType id) {
                bool result = false;
                forEachReaderContext([&](RangeEventContext& c) {
                    result = result || c.eventId() == id;
                });
                return result;
            };
            forEachReaderContext([&](RangeEventContext& c) {
                c.beginErase(static_cast<long>(index), static_cast<long>(high));
            });
            // Listeners wait, tracking the erase activates them again.
            for (auto const id : ObservedBase::attachedEvents_)
            {
                if (isRange(id))
                    ObservedBase::eventContext_->activateEvent(id);
                else
                    ObservedBase::eventContext_->deactivateEvent(id);
            }
        }

        [[nodiscard]] ErasedRows eraseNotify(std::size_t index, std::size_t high)
        {
            bool anyFixup = false;
            forEachReaderContext([&](RangeEventContext& c) {
                if (c.eraseNotify(index, high))
                    anyFixup = true;
            });
            const auto sizeBefore = contained_.size();
            if (anyFixup) // FORCE update:
            {
                update();
                ObservedBase::eventContext_->executeActiveEventsImmediately();
            }
            ObservedContainer* erasing = nullptr;
            std::vector<value_type> rows;
            if constexpr (!std::is_trivially_destructible_v<value_type>)
            {
                if constexpr (requires { typename value_type::element_type; })
                {
                    // A listener can change the list during the update, then these are other rows.
                    if (mayShowRows() && contained_.size() == sizeBefore)
                    {
                        const auto first = std::next(contained_.begin(), static_cast<difference_type>(index));
                        const auto last = std::next(first, static_cast<difference_type>(high + 1 - index));
                        rows.assign(std::make_move_iterator(first), std::make_move_iterator(last));
                    }
                }
                else if (readerContextCount() != 0)
                {
                    erasing = this;
                    beginErase(index, high);
                }
            }
            return ErasedRows{erasing, std::move(rows)};
        }

      protected:
        // Created with the after effect when the first range is attached.
        mutable std::shared_ptr<std::vector<std::weak_ptr<RangeEventContext>>> readerContexts_{};
        mutable EventContext::EventIdType afterEffectId_{EventContext::invalidEventId};
    };

    /**
     * @brief A value that updates the elements, attributes, ranges and listeners that use it when it changes.
     *
     * They refer to the object they were made for, so it has to outlive them. Avoid moving an observed value that is
     * already in use: only the contained value is moved, and everything that uses the old object stays with it. If the
     * owner has to change, use a std::shared_ptr<Observed<T>> and pass that to elements and listeners instead.
     *
     * An event context can be given as the first argument, the default is the globalEventContext. Changes are then
     * shown by an update of that context. The context object has to outlive the observed value and must not be moved.
     *
     * Changes of a container are shown after the next update at the latest. When exactly is undefined if insertions,
     * erasures, moves and other changes are mixed: earlier changes can be applied right away, which also calls
     * listeners.
     *
     * Functions that render, which are those given to elements together with range or observe and those given to
     * generate, must not change any observed value and must not execute events. They only read. Change values in event
     * handlers instead.
     */
    template <typename T, typename Tags = void>
    class Observed : public ModifiableObserved<T, Tags>
    {
      public:
        using observed_type = T;
        using ModifiableObserved<T, Tags>::ModifiableObserved;
        using ModifiableObserved<T, Tags>::operator=;
        using ModifiableObserved<T, Tags>::operator->;

        Observed& operator=(T const& contained)
        {
            ModifiableObserved<T, Tags>::operator=(contained);
            return *this;
        }
        Observed& operator=(T&& contained)
        {
            ModifiableObserved<T, Tags>::operator=(std::move(contained));
            return *this;
        }
    };
    template <typename... Parameters, typename Tags>
    class Observed<std::vector<Parameters...>, Tags> : public ObservedContainer<std::vector<Parameters...>, Tags>
    {
      public:
        static constexpr auto isRandomAccess = true;
        using ObservedContainer<std::vector<Parameters...>, Tags>::ObservedContainer;
        using ObservedContainer<std::vector<Parameters...>, Tags>::operator=;
        using ObservedContainer<std::vector<Parameters...>, Tags>::operator->;
        using observed_type = std::vector<Parameters...>;

        Observed<std::vector<Parameters...>, Tags>& operator=(std::vector<Parameters...> const& contained)
        {
            ObservedContainer<std::vector<Parameters...>, Tags>::operator=(contained);
            return *this;
        }
        Observed<std::vector<Parameters...>, Tags>& operator=(std::vector<Parameters...>&& contained)
        {
            ObservedContainer<std::vector<Parameters...>, Tags>::operator=(std::move(contained));
            return *this;
        }
    };
    template <typename... Parameters, typename Tags>
    class Observed<std::deque<Parameters...>, Tags> : public ObservedContainer<std::deque<Parameters...>, Tags>
    {
      public:
        static constexpr auto isRandomAccess = true;
        using ObservedContainer<std::deque<Parameters...>, Tags>::ObservedContainer;
        using ObservedContainer<std::deque<Parameters...>, Tags>::operator=;
        using ObservedContainer<std::deque<Parameters...>, Tags>::operator->;
        using observed_type = std::deque<Parameters...>;

        Observed<std::deque<Parameters...>, Tags>& operator=(std::deque<Parameters...> const& contained)
        {
            ObservedContainer<std::deque<Parameters...>, Tags>::operator=(contained);
            return *this;
        }
        Observed<std::deque<Parameters...>, Tags>& operator=(std::deque<Parameters...>&& contained)
        {
            ObservedContainer<std::deque<Parameters...>, Tags>::operator=(std::move(contained));
            return *this;
        }
    };
    template <typename... Parameters, typename Tags>
    class Observed<std::basic_string<Parameters...>, Tags>
        : public ObservedContainer<std::basic_string<Parameters...>, Tags>
    {
      public:
        static constexpr auto isRandomAccess = true;
        using ObservedContainer<std::basic_string<Parameters...>, Tags>::ObservedContainer;
        using ObservedContainer<std::basic_string<Parameters...>, Tags>::operator=;
        using ObservedContainer<std::basic_string<Parameters...>, Tags>::operator->;
        using observed_type = std::basic_string<Parameters...>;

        Observed<std::basic_string<Parameters...>, Tags>& operator=(std::basic_string<Parameters...> const& contained)
        {
            ObservedContainer<std::basic_string<Parameters...>, Tags>::operator=(contained);
            return *this;
        }
        Observed<std::basic_string<Parameters...>, Tags>& operator=(std::basic_string<Parameters...>&& contained)
        {
            ObservedContainer<std::basic_string<Parameters...>, Tags>::operator=(std::move(contained));
            return *this;
        }

        /// Appends, so that ranges only render the added characters.
        template <typename U>
        requires PlusAssignable<std::basic_string<Parameters...>, U>
        Observed<std::basic_string<Parameters...>, Tags>& operator+=(U const& rhs)
        {
            this->insertNotify();
            const auto sizeBefore = this->contained_.size();
            this->contained_ += rhs;
            if (this->contained_.size() != sizeBefore)
                this->insertRangeChecked(sizeBefore, this->contained_.size() - 1, RangeOperationType::Insert);
            return *this;
        }

        Observed<std::basic_string<Parameters...>, Tags>&
        erase(std::size_t index = 0, std::size_t count = std::string::npos)
        {
            if (count == std::size_t{0})
                return *this;
            const auto sizeBefore = this->contained_.size();
            if (index >= sizeBefore)
            {
                // Erases nothing, or throws std::out_of_range for an index past the end.
                this->contained_.erase(index, count);
                return *this;
            }
            const auto high = index + std::min(count, sizeBefore - index) - 1;
            const auto erased = this->eraseNotify(index, high);
            this->contained_.erase(index, count);
            this->insertRangeChecked(index, high, RangeOperationType::Erase);
            return *this;
        }
    };
    template <typename... Parameters, typename Tags>
    class Observed<std::set<Parameters...>, Tags> : public ObservedContainer<std::set<Parameters...>, Tags>
    {
      public:
        static constexpr auto isRandomAccess = false;
        using ObservedContainer<std::set<Parameters...>, Tags>::ObservedContainer;
        using ObservedContainer<std::set<Parameters...>, Tags>::operator=;
        using ObservedContainer<std::set<Parameters...>, Tags>::operator->;
        using observed_type = std::set<Parameters...>;

        std::weak_ptr<void> attachReaderContext(std::shared_ptr<RangeEventContext> const& ctx) const
        {
            ctx->setDisableOptimizations(true);
            return ObservedContainer<std::set<Parameters...>, Tags>::attachReaderContext(ctx);
        }

        Observed<std::set<Parameters...>, Tags>& operator=(std::set<Parameters...> const& contained)
        {
            ObservedContainer<std::set<Parameters...>, Tags>::operator=(contained);
            return *this;
        }
        Observed<std::set<Parameters...>, Tags>& operator=(std::set<Parameters...>&& contained)
        {
            ObservedContainer<std::set<Parameters...>, Tags>::operator=(std::move(contained));
            return *this;
        }
    };
    template <typename... Parameters, typename Tags>
    class Observed<std::list<Parameters...>, Tags> : public ObservedContainer<std::list<Parameters...>, Tags>
    {
      public:
        static constexpr auto isRandomAccess = false;
        using ObservedContainer<std::list<Parameters...>, Tags>::ObservedContainer;
        using ObservedContainer<std::list<Parameters...>, Tags>::operator=;
        using ObservedContainer<std::list<Parameters...>, Tags>::operator->;
        using observed_type = std::list<Parameters...>;

        std::weak_ptr<void> attachReaderContext(std::shared_ptr<RangeEventContext> const& ctx) const
        {
            ctx->setDisableOptimizations(true);
            return ObservedContainer<std::list<Parameters...>, Tags>::attachReaderContext(ctx);
        }

        Observed<std::list<Parameters...>, Tags>& operator=(std::list<Parameters...> const& contained)
        {
            ObservedContainer<std::list<Parameters...>, Tags>::operator=(contained);
            return *this;
        }
        Observed<std::list<Parameters...>, Tags>& operator=(std::list<Parameters...>&& contained)
        {
            ObservedContainer<std::list<Parameters...>, Tags>::operator=(std::move(contained));
            return *this;
        }
    };

    template <typename... MapArgs, typename Tags>
    class Observed<std::unordered_map<MapArgs...>, Tags>
        : public ModifiableObserved<std::unordered_map<MapArgs...>, Tags>
    {
      public:
        static constexpr auto isRandomAccess = false;
        using observed_type = std::unordered_map<MapArgs...>;
        using ModifiableObserved<observed_type, Tags>::ModifiableObserved;
        using ModifiableObserved<observed_type, Tags>::operator=;
        using ModifiableObserved<observed_type, Tags>::operator->;

        Observed& operator=(observed_type const& contained)
        {
            ModifiableObserved<observed_type, Tags>::operator=(contained);
            return *this;
        }
        Observed& operator=(observed_type&& contained)
        {
            ModifiableObserved<observed_type, Tags>::operator=(std::move(contained));
            return *this;
        }
    };

    template <typename... MapArgs, typename Tags>
    class Observed<std::map<MapArgs...>, Tags> : public ModifiableObserved<std::map<MapArgs...>, Tags>
    {
      public:
        static constexpr auto isRandomAccess = false;
        using observed_type = std::map<MapArgs...>;
        using ModifiableObserved<observed_type, Tags>::ModifiableObserved;
        using ModifiableObserved<observed_type, Tags>::operator=;
        using ModifiableObserved<observed_type, Tags>::operator->;

        Observed& operator=(observed_type const& contained)
        {
            ModifiableObserved<observed_type, Tags>::operator=(contained);
            return *this;
        }
        Observed& operator=(observed_type&& contained)
        {
            ModifiableObserved<observed_type, Tags>::operator=(std::move(contained));
            return *this;
        }
    };

    template <typename Tags>
    class Observed<void, Tags> : public ObservedBase
    {
      public:
        using ObservedBase::ObservedBase;
        using ObservedBase::operator=;
        using observed_type = void;

        Observed()
            : ObservedBase{CustomEventContextFlag, globalEventContext}
        {}
        Observed(const Observed&) = delete;
        Observed(Observed&& other) noexcept
            : ObservedBase{std::move(other)}
        {
            update();
        };
        Observed& operator=(const Observed&) = delete;
        Observed& operator=(Observed&& other) noexcept
        {
            if (this != &other)
            {
                ObservedBase::operator=(std::move(other));
                update();
            }
            return *this;
        };
        ~Observed() override = default;

        explicit Observed(EventContext& ctx)
            : ObservedBase{CustomEventContextFlag, ctx}
        {}

        void modify() const
        {
            update();
        };

        void modifyNow() const
        {
            updateNow();
        };
    };

    namespace Detail
    {
        template <typename T, typename Tags = void>
        struct IsObserved
        {
            static constexpr bool value = false;
        };

        template <typename T, typename Tags>
        struct IsObserved<Observed<T, Tags>>
        {
            static constexpr bool value = true;
        };

        template <typename T>
        struct IsWeakObserved
        {
            static constexpr bool value = false;
        };

        template <typename T, typename Tags>
        struct IsWeakObserved<std::weak_ptr<Observed<T, Tags>>>
        {
            static constexpr bool value = true;
        };

        template <typename T>
        struct IsSharedObserved
        {
            static constexpr bool value = false;
        };

        template <typename T, typename Tags>
        struct IsSharedObserved<std::shared_ptr<Observed<T, Tags>>>
        {
            static constexpr bool value = true;
        };

        template <typename T>
        struct IsObservedLike
        {
            static constexpr bool value =
                IsObserved<T>::value || IsWeakObserved<T>::value || IsSharedObserved<T>::value;
        };
    }

    template <typename T, typename Tags>
    requires Incrementable<T>
    inline ModifiableObserved<T, Tags>& operator++(ModifiableObserved<T, Tags>& observedValue)
    {
        ++observedValue.value();
        observedValue.update();
        return observedValue;
    }
    template <typename T, typename Tags>
    requires Incrementable<T>
    inline T operator++(ModifiableObserved<T, Tags>& observedValue, int)
    {
        auto tmp = observedValue.value();
        ++observedValue.value();
        observedValue.update();
        return tmp;
    }

    template <typename T, typename Tags>
    inline auto operator--(ModifiableObserved<T, Tags>& observedValue)
        -> ModifiableObserved<Detail::PickFirst_t<T, decltype(--std::declval<T>())>, Tags>&
    {
        --observedValue.value();
        observedValue.update();
        return observedValue;
    }
    template <typename T, typename Tags>
    inline auto operator--(ModifiableObserved<T, Tags>& observedValue, int)
        -> Detail::PickFirst_t<T, decltype(std::declval<T>()--)>
    {
        auto tmp = observedValue.value();
        --observedValue.value();
        observedValue.update();
        return tmp;
    }

    template <typename T>
    concept IsObserved = Detail::IsObserved<std::decay_t<T>>::value;
    template <typename T>
    concept IsSharedObserved = Detail::IsSharedObserved<std::decay_t<T>>::value;
    template <typename T>
    concept IsWeakObserved = Detail::IsWeakObserved<std::decay_t<T>>::value;
    template <typename T>
    concept IsObservedLike = Detail::IsObservedLike<std::decay_t<T>>::value;

    namespace Detail
    {
        template <typename T, typename Tags = void>
        struct CopyableObservedWrap // minimal wrapper to make Observed<T, Tags> copiable
        {
          public:
            explicit constexpr CopyableObservedWrap(Observed<T, Tags> const& observed)
                : observed_{&observed}
            {}

            T const& value() const
            {
                return observed_->value();
            }

          private:
            Observed<T, Tags> const* observed_;
        };

        template <typename T>
        struct ObservedAddReference
        {
            using type = T const&;
        };
        template <>
        struct ObservedAddReference<void>
        {
            using type = void;
        };
        template <typename T, typename Tags>
        struct ObservedAddReference<std::weak_ptr<Observed<T, Tags>>>
        {
            using type = std::weak_ptr<Observed<T, Tags>>;
        };
        template <typename T, typename Tags>
        struct ObservedAddReference<std::shared_ptr<Observed<T, Tags>>>
        {
            using type = std::weak_ptr<Observed<T, Tags>>;
        };
        template <typename T, typename Tags>
        struct ObservedAddReference<std::weak_ptr<const Observed<T, Tags>>>
        {
            using type = std::weak_ptr<const Observed<T, Tags>>;
        };
        template <typename T, typename Tags>
        struct ObservedAddReference<std::shared_ptr<const Observed<T, Tags>>>
        {
            using type = std::weak_ptr<const Observed<T, Tags>>;
        };

        template <typename T>
        struct ObservedAddMutableReference
        {
            using type = T&;
            using raw = T;
        };
        template <>
        struct ObservedAddMutableReference<void>
        {
            using type = void;
            using raw = void;
        };
        template <typename T, typename Tags>
        struct ObservedAddMutableReference<std::weak_ptr<Observed<T, Tags>>>
        {
            using type = std::weak_ptr<Observed<T, Tags>>;
            using raw = Observed<T, Tags>;
        };
        template <typename T, typename Tags>
        struct ObservedAddMutableReference<std::shared_ptr<Observed<T, Tags>>>
        {
            using type = std::weak_ptr<Observed<T, Tags>>;
            using raw = Observed<T, Tags>;
        };

        template <typename T>
        using ObservedAddReference_t = typename ObservedAddReference<std::decay_t<T>>::type;
        template <typename T>
        using ObservedAddMutableReference_t = typename ObservedAddMutableReference<std::remove_reference_t<T>>::type;
        template <typename T>
        using ObservedAddMutableReference_raw = typename ObservedAddMutableReference<std::remove_reference_t<T>>::raw;
    }

    template <typename T, typename Tags = void>
    struct UnpackObserved
    {
        using type = T;
    };
    template <typename T, typename Tags>
    struct UnpackObserved<Observed<T, Tags>>
    {
        using type = T;
    };
    template <typename T, typename Tags>
    struct UnpackObserved<std::weak_ptr<Observed<T, Tags>>>
    {
        using type = T;
    };
    template <typename T, typename Tags>
    struct UnpackObserved<std::shared_ptr<Observed<T, Tags>>>
    {
        using type = T;
    };
    template <typename T, typename Tags>
    struct UnpackObserved<std::weak_ptr<const Observed<T, Tags>>>
    {
        using type = T;
    };
    template <typename T, typename Tags>
    struct UnpackObserved<std::shared_ptr<const Observed<T, Tags>>>
    {
        using type = T;
    };
    template <typename T, typename Tags = void>
    using UnpackObserved_t = typename UnpackObserved<T, Tags>::type;
}