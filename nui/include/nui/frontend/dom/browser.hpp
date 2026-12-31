#pragma once

#include <nui/frontend/val.hpp>

#include <functional>

namespace Nui::Dom::Browser
{
    /// The document of the page. It is only looked up once, because that takes about as long as creating an element.
    Nui::val const& document();

    /// Makes a JS function that calls the given one. It is deleted once JS no longer uses the JS function.
    Nui::val makeFunction(std::function<void(Nui::val)> function);
}
