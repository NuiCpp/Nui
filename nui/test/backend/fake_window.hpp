#pragma once

#include <nui/backend/rpc_hub.hpp>
#include <nui/window.hpp>

#include <nlohmann/json.hpp>

#include <chrono>
#include <string>
#include <vector>

namespace Nui::Tests
{
    /**
     * @brief A window without a browser. It runs bound functions on request and records the calls to the frontend.
     */
    class FakeWindow
    {
      public:
        struct Call
        {
            std::string name;
            nlohmann::json argument;
            std::chrono::steady_clock::time_point time;
        };

        /// Calls a function the way the frontend does.
        void callBackend(std::string const& name, nlohmann::json const& arguments);

        /// Calls a function and returns what it answers.
        nlohmann::json request(std::string const& name, std::vector<nlohmann::json> const& arguments);

        std::vector<Call> callsOf(std::string const& name) const;

        /// Waits until the frontend function was called that many times, false after 5 seconds.
        bool waitForCalls(std::string const& name, std::size_t count) const;

        Window& window()
        {
            return window_;
        }

      private:
        Window window_{};
    };
}
