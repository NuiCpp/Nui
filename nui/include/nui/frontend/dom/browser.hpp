#pragma once

#include <nui/frontend/val.hpp>

#include <functional>
#include <string_view>

namespace Nui::Dom::Browser
{
    /// The document of the page. It is only looked up once, because that takes about as long as creating an element.
    Nui::val const& document();

    /// Makes a JS function that calls the given one. It is deleted once JS no longer uses the JS function.
    Nui::val makeFunction(std::function<void(Nui::val)> function);

    // What every element needs. A JS function for each is a lot faster than the same calls with Nui::val.
    Nui::val createElement(char const* name);
    void appendChild(Nui::val const& parent, Nui::val const& child);
    /// Keeps focus and scroll positions where the browser has moveBefore. Without a next node it becomes the last one.
    void moveBefore(Nui::val const& parent, Nui::val const& child, Nui::val const& next);
    /// Shows the node where the placeholder is and removes that. A node that is already there is not taken out of the
    /// page, that would take its focus and scroll positions.
    void replacePlaceholder(Nui::val const& placeholder, Nui::val const& node);
    void setAttribute(Nui::val const& element, std::string_view name, std::string_view value);
    void removeAttribute(Nui::val const& element, std::string_view name);
    void setProperty(Nui::val const& element, std::string_view name, Nui::val const& value);
    /// Remembers what the property is before it is set. False when that was done before.
    bool rememberProperty(Nui::val const& element, std::string_view name);
    /// Gives a remembered property back what it was. What the user typed or checked is reset as well.
    void restoreProperty(Nui::val const& element, std::string_view name);
    void setTextContent(Nui::val const& element, std::string_view text);
}
