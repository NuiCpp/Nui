#pragma once

#include <nui/data_structures/selectables_registry.hpp>
#include <nui/event_system/event.hpp>
#include <nui/utility/scope_exit.hpp>
#include <nui/utility/visit_overloaded.hpp>

#include <limits>

namespace Nui
{
    class EventRegistry
    {
      public:
        using RegistryType = SelectablesRegistry<Event>;
        using EventIdType = SelectablesRegistry<Event>::IdType;
        constexpr static EventIdType invalidEventId = std::numeric_limits<EventIdType>::max();

      public:
        EventRegistry() = default;
        EventRegistry(const EventRegistry&) = delete;
        EventRegistry(EventRegistry&&) = default;
        EventRegistry& operator=(const EventRegistry&) = delete;
        EventRegistry& operator=(EventRegistry&&) = default;
        ~EventRegistry() = default;

        EventIdType registerEvent(Event event)
        {
            return registry_.append(std::move(event));
        }

        /**
         * @brief Remove an event from the registry. If the event is currently active, it will be deselected first.
         *
         * @param id Id of the event to remove.
         */
        void removeEvent(EventIdType id)
        {
            if (!registry_.deselect(id, [](auto const&) {
                    return false;
                }))
            {
                registry_.erase(id);
            }
        }

        /**
         * @brief Returns false when the event was removed. May still return true for a while after the removal.
         */
        bool hasEvent(EventIdType id) const
        {
            return registry_.contains(id);
        }

        /**
         * @brief Returns a pointer to the selected event (only valid until the next activation or event execution). May
         * return nullptr when the event id was not found.
         *
         * @param id
         * @return auto*
         */
        RegistryType::SelectionResult activateEvent(EventIdType id)
        {
            return registry_.select(id);
        }

        /**
         * @brief An active event does not run until it is activated again.
         *
         * @param id
         */
        void deactivateEvent(EventIdType id)
        {
            registry_.deselect(id, [](auto const&) {
                return true;
            });
        }

        /**
         * @brief Activate an after effect.
         *
         * @param id
         * @return RegistryType::SelectionResult
         */
        RegistryType::SelectionResult activateAfterEffect(EventIdType id)
        {
            return afterEffects_.select(id);
        }

        /**
         * @brief After effects are used to cause something to happen after all other events have been processed.
         * After effects are executed in indeterminate order.
         *
         * @param event
         * @return EventIdType
         */
        EventIdType registerAfterEffect(Event event)
        {
            return afterEffects_.append(std::move(event));
        }

        void executeEvent(EventIdType id)
        {
            executingEvents_ = true;
            const auto resetExecuting = ScopeExit{[this]() noexcept {
                executingEvents_ = false;
            }};
            registry_.deselect(id, [](SelectablesRegistry<Event>::ItemWithId const& itemWithId) -> bool {
                if (!itemWithId.item)
                    return false;
                return itemWithId.item.value()(itemWithId.id);
            });
        }

        /**
         * @brief Executes all active events, then the after effects and the delayed functions. Can also be called by an
         * event, that one continues afterwards.
         */
        void executeActiveEvents()
        {
            executingEvents_ = true;
            const auto resetExecuting = ScopeExit{[this]() noexcept {
                executingEvents_ = false;
            }};
            // Events can activate others that come before them or already ran. Listeners that never stop activating
            // each other are skipped at some point.
            for (int pass = 0; registry_.hasSelected(); ++pass)
            {
                registry_.deselectAll(
                    [skip = pass >= maxPasses](SelectablesRegistry<Event>::ItemWithId const& itemWithId) -> bool {
                        if (!itemWithId.item)
                            return false;
                        return skip || itemWithId.item.value()(itemWithId.id);
                    });
            }
            afterEffects_.deselectAll([](SelectablesRegistry<Event>::ItemWithId const& itemWithId) -> bool {
                if (!itemWithId.item)
                    return false;
                return itemWithId.item.value()(itemWithId.id);
            });
            executingEvents_ = false;
            auto funcs = std::move(delayedAfterProcessing_);
            delayedAfterProcessing_.clear();
            for (auto& func : funcs)
                func();
        }

        void cleanInvalidEvents()
        {
            std::vector<EventIdType> invalidIds;
            for (auto const& itemWithId : registry_.rawRange())
            {
                if (!itemWithId.item)
                    continue;
                if (!static_cast<bool>(itemWithId.item.value()))
                    invalidIds.push_back(itemWithId.id);
            }

            for (auto const& id : invalidIds)
                registry_.erase(id);
        }

        void removeAfterEffect(EventIdType id)
        {
            afterEffects_.erase(id);
        }

        void clear()
        {
            registry_.clear();
            afterEffects_.clear();
        }

        /**
         * @brief Returns whether any event waits for the next execution.
         */
        bool hasActiveEvents() const
        {
            return registry_.hasSelected();
        }

        bool isExecutingEvents() const
        {
            return executingEvents_;
        }

        void delayToAfterProcessing(std::function<void()> func)
        {
            delayedAfterProcessing_.push_back(std::move(func));
        }

      private:
        constexpr static int maxPasses = 100;

        RegistryType registry_;
        RegistryType afterEffects_;
        bool executingEvents_{false};
        std::vector<std::function<void()>> delayedAfterProcessing_;
    };
}