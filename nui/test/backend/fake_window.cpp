#include "fake_window.hpp"

#include <boost/asio/thread_pool.hpp>

#include <condition_variable>
#include <mutex>
#include <stdexcept>
#include <unordered_map>

namespace Nui
{
    struct Window::Implementation
    {
        mutable std::mutex mutex{};
        mutable std::condition_variable called{};
        std::unordered_map<std::string, std::function<void(nlohmann::json const&)>> functions{};
        std::vector<Tests::FakeWindow::Call> calls{};
        boost::asio::thread_pool pool{4};

        ~Implementation()
        {
            pool.stop();
            pool.join();
        }
    };

    struct Detail::WindowAccess
    {
        static Window::Implementation& of(Window const& window)
        {
            return *window.impl_;
        }
    };

    Window::Window()
        : impl_{std::make_shared<Implementation>()}
    {}
    Window::~Window() = default;
    void Window::bind(std::string const& name, std::function<void(nlohmann::json const&)> const& callback)
    {
        std::scoped_lock lock{impl_->mutex};
        impl_->functions[name] = callback;
    }
    void Window::unbind(std::string const& name)
    {
        std::scoped_lock lock{impl_->mutex};
        impl_->functions.erase(name);
    }
    void Window::callFrontend(std::string const& name, std::string const& jsonArgument)
    {
        std::scoped_lock lock{impl_->mutex};
        impl_->calls.push_back({
            .name = name,
            .argument = jsonArgument.empty() ? nlohmann::json{} : nlohmann::json::parse(jsonArgument),
            .time = std::chrono::steady_clock::now(),
        });
        impl_->called.notify_all();
    }
    boost::asio::any_io_executor Window::getExecutor() const
    {
        return impl_->pool.executor();
    }

    // The rest of the hub needs the real window.
    RpcHub::RpcHub(Window& window)
        : window_{&window}
    {}
}

namespace Nui::Tests
{
    void FakeWindow::callBackend(std::string const& name, nlohmann::json const& arguments)
    {
        auto& implementation = Detail::WindowAccess::of(window_);
        std::function<void(nlohmann::json const&)> function;
        {
            std::scoped_lock lock{implementation.mutex};
            function = implementation.functions.at(name);
        }
        function(arguments);
    }

    nlohmann::json FakeWindow::request(std::string const& name, std::vector<nlohmann::json> const& arguments)
    {
        static int counter = 0;
        const auto responseId = "response" + std::to_string(counter++);
        auto all = nlohmann::json::array({responseId});
        for (auto const& argument : arguments)
            all.push_back(argument);
        callBackend(name, all);
        if (!waitForCalls(responseId, 1))
            throw std::runtime_error{name + " did not answer"};
        return callsOf(responseId).front().argument;
    }

    std::vector<FakeWindow::Call> FakeWindow::callsOf(std::string const& name) const
    {
        auto const& implementation = Detail::WindowAccess::of(window_);
        std::scoped_lock lock{implementation.mutex};
        std::vector<Call> result;
        for (auto const& call : implementation.calls)
        {
            if (call.name == name)
                result.push_back(call);
        }
        return result;
    }

    bool FakeWindow::waitForCalls(std::string const& name, std::size_t count) const
    {
        auto const& implementation = Detail::WindowAccess::of(window_);
        std::unique_lock lock{implementation.mutex};
        return implementation.called.wait_for(lock, std::chrono::seconds{5}, [&]() {
            std::size_t found = 0;
            for (auto const& call : implementation.calls)
                found += call.name == name ? 1 : 0;
            return found >= count;
        });
    }
}
