#include <frontend/main_page.hpp>

#include <nui/frontend/api/console.hpp>
#include <nui/frontend/attributes.hpp>
#include <nui/frontend/elements.hpp>

Nui::ElementRenderer MainPage::render() {
  using namespace Nui;
  using namespace Nui::Elements;
  using namespace Nui::Attributes;
  using namespace Nui::Attributes::Literals;
  using Nui::Elements::div; // because of the global div.

  // clang-format off
  return body{}(
    h1{}("Hello World"),
    button{
      onClick = [this]() {
        items_.push_back("Item " + std::to_string(items_.size() + 1));
        WebApi::Console::log("Items", items_.value());
      }
    }("Add Item"),
    ul{}(
      range(items_),
      [](std::size_t index, std::string const& item) {
        return li{"data-index"_attr = index}(item);
      }
    )
  );
  // clang-format on
}