#include <nui/frontend/dom/browser.hpp>

#include "array.hpp"

#include <algorithm>
#include <iterator>
#include <string>
#include <utility>

namespace Nui::Dom::Browser
{
    Nui::val const& document()
    {
        // Every test has a document of its own.
        static Nui::val document;
        document = Nui::val::global("document");
        return document;
    }

    Nui::val makeFunction(std::function<void(Nui::val)> function)
    {
        return Nui::val{std::move(function)};
    }

    Nui::val createElement(char const* name)
    {
        return document().call<Nui::val>("createElement", Nui::val{name});
    }

    void appendChild(Nui::val const& parent, Nui::val const& child)
    {
        parent.call<Nui::val>("appendChild", child);
    }

    void moveBefore(Nui::val const& parent, Nui::val const& child, Nui::val const& next)
    {
        parent.call<Nui::val>("insertBefore", child, next);
    }

    void replacePlaceholder(Nui::val const& placeholder, Nui::val const& node)
    {
        if (placeholder.hasOwnProperty("parentNode"))
        {
            auto const& nodes = placeholder["parentNode"]["childNodes"].as<Nui::Tests::Engine::Array const&>();
            const auto it = std::find(nodes.begin(), nodes.end(), placeholder.handle());
            if (it != nodes.begin() && it != nodes.end() && *std::prev(it) == node.handle())
            {
                placeholder.call<void>("remove");
                return;
            }
        }
        placeholder.call<Nui::val>("replaceWith", node);
    }

    void setAttribute(Nui::val const& element, std::string_view name, std::string_view value)
    {
        element.call<Nui::val>("setAttribute", Nui::val{std::string{name}}, Nui::val{std::string{value}});
    }

    void removeAttribute(Nui::val const& element, std::string_view name)
    {
        element.call<Nui::val>("removeAttribute", Nui::val{std::string{name}});
    }

    void setProperty(Nui::val const& element, std::string_view name, Nui::val const& value)
    {
        element.set(Nui::val{std::string{name}}, value);
    }

    // The mocked elements have no properties of their own, so there is nothing to remember.
    bool rememberProperty(Nui::val const&, std::string_view)
    {
        return false;
    }

    void restoreProperty(Nui::val const& element, std::string_view name)
    {
        Nui::val{element}.delete_(std::string{name});
    }

    void setTextContent(Nui::val const& element, std::string_view text)
    {
        element.set("textContent", Nui::val{std::string{text}});
    }
}
