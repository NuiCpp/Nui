#include <nui/event_system/event_context.hpp>

namespace Nui
{
    thread_local EventContext globalEventContext;

    void EventContext::executeActiveEventsImmediately()
    {
        // A listener can destroy the component that owns this context.
        const auto engine = impl_;
        engine->eventRegistry().executeActiveEvents();
    }
}