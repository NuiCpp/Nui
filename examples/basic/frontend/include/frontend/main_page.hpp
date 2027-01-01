#pragma once

#include <nui/event_system/observed_value.hpp>
#include <nui/frontend/element_renderer.hpp>

#include <string>
#include <vector>

class MainPage {
public:
  Nui::ElementRenderer render();

private:
  Nui::Observed<std::vector<std::string>> items_{{"Item 1", "Item 2"}};
};