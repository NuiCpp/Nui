#pragma once

#include <nui/frontend/val.hpp>

namespace Nui::Dom::Browser
{
    /// The document of the page. It is only looked up once, because that takes about as long as creating an element.
    Nui::val const& document();
}
