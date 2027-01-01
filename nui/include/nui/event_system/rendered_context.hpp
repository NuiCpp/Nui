#pragma once

#include <nui/event_system/event_context.hpp>
#include <nui/utility/assert.hpp>

#include <memory>
#include <utility>
#include <vector>

namespace Nui::Detail
{
    /// The event contexts of a part of the page. Copies share them.
    class RenderedContext
    {
      public:
        /// Everything outside of parts, which has the globalEventContext.
        RenderedContext() = default;

        RenderedContext(EventContext const& context)
            : contexts_{
                  context == globalEventContext ? nullptr : std::make_shared<std::vector<EventContext>>(1, context)}
        {}

        explicit RenderedContext(std::vector<EventContext> contexts)
            : contexts_{std::make_shared<std::vector<EventContext>>(std::move(contexts))}
        {
            NUI_ASSERT(!contexts_->empty(), "A part of the page needs an event context.");
        }

        /// Updates all of them in their order.
        void executeActiveEventsImmediately() const
        {
            if (!contexts_)
            {
                globalEventContext.executeActiveEventsImmediately();
                return;
            }
            for (auto& context : *contexts_)
                context.executeActiveEventsImmediately();
        }

        /// The one of the values of the part, which is the first besides the globalEventContext.
        EventContext const& own() const
        {
            if (contexts_)
            {
                for (auto const& context : *contexts_)
                {
                    if (!(context == globalEventContext))
                        return context;
                }
            }
            return globalEventContext;
        }

      private:
        std::shared_ptr<std::vector<EventContext>> contexts_{};
    };

    /// The event contexts of the part of the page that is rendered right now. Event handlers take them when they are
    /// made and update them after each call. Events that render something later also take them, and set them again
    /// while they do.
    extern thread_local RenderedContext renderedContext;

    /// Everything rendered during its lifetime belongs to the given event contexts.
    class RenderedContextScope
    {
      public:
        explicit RenderedContextScope(RenderedContext context);
        ~RenderedContextScope();
        RenderedContextScope(RenderedContextScope const&) = delete;
        RenderedContextScope(RenderedContextScope&&) = delete;
        RenderedContextScope& operator=(RenderedContextScope const&) = delete;
        RenderedContextScope& operator=(RenderedContextScope&&) = delete;

      private:
        RenderedContext before_;
    };

    /// Checks that a value of the given event context can be shown in the part that is rendered right now.
    inline void assertUsableInRenderedPart([[maybe_unused]] EventContext const& context)
    {
        NUI_ASSERT(
            renderedContext.own() == globalEventContext || context == renderedContext.own() ||
                context == globalEventContext,
            "A part of the page can only show values of its own event context and of the globalEventContext.");
    }
}
