#include <nui/event_system/event_context.hpp>
#include <nui/event_system/rendered_context.hpp>

#include <utility>

namespace Nui
{
    thread_local EventContext globalEventContext;

    namespace Detail
    {
        thread_local RenderedContext renderedContext;

        RenderedContextScope::RenderedContextScope(RenderedContext context)
            : before_{std::exchange(renderedContext, std::move(context))}
        {}

        RenderedContextScope::~RenderedContextScope()
        {
            renderedContext = std::move(before_);
        }
    }

    void EventContext::executeActiveEventsImmediately()
    {
        // A listener can destroy the component that owns this context.
        const auto engine = impl_;
        engine->eventRegistry().executeActiveEvents();
    }
}
