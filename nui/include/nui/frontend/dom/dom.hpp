#pragma once

#include <nui/core.hpp>
#include <nui/event_system/rendered_context.hpp>
#include <nui/frontend/elements/impl/html_element.hpp>
#include <nui/frontend/dom/element.hpp>

#include <memory>

namespace Nui::Dom
{
    class Dom
    {
      public:
        explicit Dom(std::optional<Nui::val> contentRoot = std::nullopt);
        Dom(const Dom&) = default;
        Dom(Dom&&) = default;
        Dom& operator=(const Dom&) = default;
        Dom& operator=(Dom&&) = default;
        ~Dom() = default;

        Element& root();
        template <typename T>
        void setBody(T&& body)
        {
            const Nui::Detail::RenderedContextScope scope{globalEventContext};
            root().replaceElement(std::forward<T>(body));
        }

      private:
        std::shared_ptr<Element> root_;
    };
}
