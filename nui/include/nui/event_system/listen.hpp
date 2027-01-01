#pragma once

#include <nui/event_system/event_context.hpp>
#include <nui/event_system/observed_value.hpp>

#include <utility>
#include <memory>
#include <functional>
#include <type_traits>

namespace Nui
{
    /**
     * @brief This class keeps track of an event registered to an observed value and removes it on destruction.
     */
    template <typename ObservedType>
    struct ListenRemover
    {
      public:
        using ObservedMemberType =
            std::conditional_t<IsSharedObserved<ObservedType>, ObservedType, ObservedType const*>;

        ListenRemover()
            : id_{EventContext::invalidEventId}
            , obs_{nullptr}
        {}
        ListenRemover(EventContext::EventIdType id, ObservedType const& obs)
            : id_{id}
            , obs_{[&obs]() -> ObservedMemberType {
                if constexpr (IsSharedObserved<ObservedType>)
                    return obs;
                else
                    return &obs;
            }()}
        {}
        ~ListenRemover()
        {
            removeEvent();
        }
        ListenRemover(ListenRemover const&) = delete;
        ListenRemover& operator=(ListenRemover const&) = delete;
        ListenRemover(ListenRemover&& other) noexcept
            : id_{std::exchange(other.id_, EventContext::invalidEventId)}
            , obs_{std::exchange(other.obs_, nullptr)}
        {}
        ListenRemover& operator=(ListenRemover&& other) noexcept
        {
            if (this != &other)
            {
                removeEvent();

                id_ = std::exchange(other.id_, EventContext::invalidEventId);
                obs_ = std::exchange(other.obs_, nullptr);
            }
            return *this;
        }

        /**
         * @brief Remove the event from the event context and detach it from the observed value.
         */
        void removeEvent()
        {
            if (id_ != EventContext::invalidEventId && obs_ != nullptr)
            {
                obs_->detachEvent(id_);
                obs_->eventContext().removeEvent(id_);
                id_ = EventContext::invalidEventId;
            }
        }

        /**
         * @brief Disarm the remover so that it won't remove the event on destruction.
         */
        void disarm()
        {
            id_ = EventContext::invalidEventId;
            obs_ = nullptr;
        }

      private:
        EventRegistry::EventIdType id_;
        ObservedMemberType obs_;
    };

    /**
     * @brief This function allows to listen to changes of an observed value by registering an event to it. The returned
     * EventIdType can be used to manually remove the event from the event context, but it is recommended to use
     * smartListen instead, which returns a ListenRemover that automatically removes the event listen.
     *
     * The onEvent function can optionally return a bool, which will be used to determine whether the event should be
     * reinserted into the event context after execution. If onEvent returns false, the event will be removed from the
     * event context.
     *
     * Be careful to NOT cause any more changes to any observed value within the onEvent function, as this will cause
     * infinite recursion. If you need to cause changes to observed values, consider using smartListen, which will delay
     * the execution of onEvent until after all currently active events have been executed, allowing you to safely cause
     * changes to observed values within onEvent. Alternatively use the delayToAfterProcessing function of the event
     * context to delay specific changes until after processing manually.
     *
     * Also do not destroy an observed value there that an element or a listener still uses, for example by erasing the
     * row of a list that owns it. That uses freed memory. Debug builds report it with an assert when the destroyed
     * value is read.
     *
     * @tparam ValueT The type of the contained observed value.
     * @tparam Tags The tags associated with the observed value.
     * @tparam FunctionT The type of the onEvent function. Needs to be of signature that accepts the observed value
     * contents as an argument.
     * @param obs The observed value to listen to.
     * @param onEvent The function to call when the observed value changes.
     * @return EventRegistry::EventIdType The id of the registered event.
     */
    template <typename ValueT, typename Tags, typename FunctionT>
    EventRegistry::EventIdType listen(Observed<ValueT, Tags> const& obs, FunctionT&& onEvent)
    {
        const auto eventId = obs.eventContext().registerEvent(
            Event{
                [obs = Detail::CopyableObservedWrap{obs},
                 onEvent = std::forward<FunctionT>(onEvent)](std::size_t) mutable {
                    [[maybe_unused]] const Detail::ListenCallbackScope scope{};
                    if constexpr (std::is_same_v<decltype(onEvent(obs.value())), bool>)
                        return onEvent(obs.value());
                    else
                        onEvent(obs.value());
                    return true;
                },
                []() {
                    return true;
                }});
        obs.attachEvent(eventId);
        return eventId;
    }

    /**
     * @brief This function allows to listen to changes of an observed value by registering an event to it. The returned
     * EventIdType can be used to manually remove the event from the event context, but it is recommended to use
     * smartListen instead, which returns a ListenRemover that automatically removes the event listen.
     *
     * The onEvent function can optionally return a bool, which will be used to determine whether the event should be
     * reinserted into the event context after execution. If onEvent returns false, the event will be removed from the
     * event context.
     *
     * Be careful to NOT cause any more changes to any observed value within the onEvent function, as this will cause
     * infinite recursion. If you need to cause changes to observed values, consider using smartListen, which will delay
     * the execution of onEvent until after all currently active events have been executed, allowing you to safely cause
     * changes to observed values within onEvent. Alternatively use the delayToAfterProcessing function of the event
     * context to delay specific changes until after processing manually.
     *
     * Also do not destroy an observed value there that an element or a listener still uses, for example by erasing the
     * row of a list that owns it. That uses freed memory. Debug builds report it with an assert when the destroyed
     * value is read.
     *
     * The overload accepting a shared_ptr to an observed value is useful when the observed value can go out of scope
     * while the event is still registered, as it allows the event to be automatically removed when the observed value
     * is destroyed.
     *
     * @tparam ValueT The type of the contained observed value.
     * @tparam Tags The tags associated with the observed value.
     * @tparam FunctionT The type of the onEvent function. Needs to be of signature that accepts the observed value
     * contents as an argument.
     * @param obs A shared_ptr of an observed value to listen to.
     * @param onEvent The function to call when the observed value changes.
     * @return EventRegistry::EventIdType The id of the registered event.
     */
    template <typename ValueT, typename Tags, typename FunctionT>
    EventRegistry::EventIdType listen(std::shared_ptr<Observed<ValueT, Tags>> const& obs, FunctionT&& onEvent)
    {
        const auto eventId = obs->eventContext().registerEvent(
            Event{
                [weak = std::weak_ptr<Observed<ValueT, Tags>>{obs},
                 onEvent = std::forward<FunctionT>(onEvent)](std::size_t) mutable {
                    if (auto obs = weak.lock(); obs)
                    {
                        [[maybe_unused]] const Detail::ListenCallbackScope scope{};
                        if constexpr (std::is_same_v<decltype(onEvent(obs->value())), bool>)
                            return onEvent(obs->value());
                        else
                            onEvent(obs->value());
                        return true;
                    }
                    return false;
                },
                [weak = std::weak_ptr<Observed<ValueT, Tags>>{obs}]() {
                    return !weak.expired();
                }});
        obs->attachEvent(eventId);
        return eventId;
    }

    /**
     * @brief Similar to listen but returns a ListenRemover that automatically removes the event on destruction. It also
     * delays the execution of onEvent until after all currently active events have been executed, allowing you to
     * safely cause changes to observed values within onEvent without causing infinite recursion.
     *
     * Do not change the observed container that is listened to. Inserting or erasing can apply earlier changes first,
     * which calls onEvent before the insertion or erasure is done. Changing the same container there invalidates the
     * iterator or position that the caller is still using.
     *
     * @tparam ValueT The type of the contained observed value.
     * @tparam FunctionT The type of the onEvent function. Needs to be of signature that accepts the observed value
     * contents as an argument.
     * @param obs The observed value to listen to.
     * @param onEvent The function to call when the observed value changes.
     * @return ListenRemover<Observed<ValueT, Tags>> A ListenRemover that will automatically remove the event on
     * destruction.
     */
    template <typename ValueT, typename Tags, typename FunctionT>
    [[nodiscard("The returned ListenRemover must be stored to keep the listener alive")]]
    ListenRemover<Observed<ValueT, Tags>> smartListen(Observed<ValueT, Tags> const& obs, FunctionT&& onEvent)
    {
        auto listener = std::make_shared<std::decay_t<FunctionT>>(std::forward<FunctionT>(onEvent));
        const auto eventId = listen(obs, [listener = std::move(listener), &obs](auto&& value) {
            // The listener can be removed before the delayed call.
            obs.eventContext().delayToAfterProcessing(
                [weakListener = std::weak_ptr{listener}, value = std::forward<decltype(value)>(value)]() mutable {
                    if (const auto listener = weakListener.lock(); listener)
                        (*listener)(std::forward<decltype(value)>(value));
                });
        });
        return ListenRemover{eventId, obs};
    }

    /**
     * @brief Similar to listen but returns a ListenRemover that automatically removes the event on destruction. It also
     * delays the execution of onEvent until after all currently active events have been executed, allowing you to
     * safely cause changes to observed values within onEvent without causing infinite recursion.
     *
     * Do not change the observed container that is listened to. Inserting or erasing can apply earlier changes first,
     * which calls onEvent before the insertion or erasure is done. Changing the same container there invalidates the
     * iterator or position that the caller is still using.
     *
     * @tparam ValueT The type of the contained observed value.
     * @tparam FunctionT The type of the onEvent function. Needs to be of signature that accepts the observed value
     * contents as an argument.
     * @param obs A shared pointer to the observed value to listen to.
     * @param onEvent The function to call when the observed value changes.
     * @return ListenRemover<std::shared_ptr<Observed<ValueT, Tags>>> A ListenRemover that will automatically remove the
     * event on destruction.
     */
    template <typename ValueT, typename Tags, typename FunctionT>
    [[nodiscard("The returned ListenRemover must be stored to keep the listener alive")]]
    ListenRemover<std::shared_ptr<Observed<ValueT, Tags>>>
    smartListen(std::shared_ptr<Observed<ValueT, Tags>> const& obs, FunctionT&& onEvent)
    {
        auto listener = std::make_shared<std::decay_t<FunctionT>>(std::forward<FunctionT>(onEvent));
        const auto eventId =
            listen(obs, [listener = std::move(listener), &context = obs->eventContext()](auto&& value) {
                // The listener can be removed before the delayed call.
                context.delayToAfterProcessing(
                    [weakListener = std::weak_ptr{listener}, value = std::forward<decltype(value)>(value)]() mutable {
                        if (const auto listener = weakListener.lock(); listener)
                            (*listener)(std::forward<decltype(value)>(value));
                    });
            });
        return ListenRemover{eventId, obs};
    }
}