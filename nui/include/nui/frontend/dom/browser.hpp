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
    void setAttribute(Nui::val const& element, std::string_view name, std::string_view value);
    void removeAttribute(Nui::val const& element, std::string_view name);
    void setProperty(Nui::val const& element, std::string_view name, Nui::val const& value);
    void setTextContent(Nui::val const& element, std::string_view text);
}
