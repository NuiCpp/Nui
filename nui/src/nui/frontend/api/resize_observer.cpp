#include <nui/frontend/api/resize_observer.hpp>

#include <nui/frontend/utility/functions.hpp>

#include <nui/frontend/api/console.hpp>

#include <utility>

namespace Nui::WebApi
{
    ResizeObserver::ResizeObserver(
        std::function<void(std::vector<ResizeObserverEntry> const&, ResizeObserver const&)> callback)
        : ResizeObserver{std::make_unique<Callback>(std::move(callback), this)}
    {}
    ResizeObserver::ResizeObserver(std::unique_ptr<Callback> callback)
        : ValWrapper{Nui::val::global("ResizeObserver")
                         .new_(
                             Nui::bind(
                                 [callback = callback.get()](Nui::val entriesVal, Nui::val) {
                                     std::vector<ResizeObserverEntry> entries;
                                     for (auto const& entryVal : entriesVal)
                                     {
                                         entries.emplace_back(entryVal);
                                     }
                                     callback->function(entries, *callback->observer);
                                 },
                                 std::placeholders::_1,
                                 std::placeholders::_2))}
        , callback_{std::move(callback)}
    {}
    ResizeObserver::ResizeObserver(Nui::val event)
        : ValWrapper(std::move(event))
        , callback_{}
    {}
    ResizeObserver::ResizeObserver(ResizeObserver&& other) noexcept
        : ValWrapper{std::exchange(other.val_, Nui::val::undefined())}
        , callback_{std::move(other.callback_)}
    {
        if (callback_)
            callback_->observer = this;
    }
    ResizeObserver& ResizeObserver::operator=(ResizeObserver&& other) noexcept
    {
        if (this != &other)
        {
            const ResizeObserver old{std::move(*this)};
            val_ = std::exchange(other.val_, Nui::val::undefined());
            callback_ = std::move(other.callback_);
            if (callback_)
                callback_->observer = this;
        }
        return *this;
    }
    ResizeObserver::~ResizeObserver()
    {
        if (!val_.isNull() && !val_.isUndefined())
            disconnect();
    }
    void ResizeObserver::disconnect() const
    {
        val_.call<void>("disconnect");
    }
    void ResizeObserver::observe(Nui::val target) const
    {
        val_.call<void>("observe", target);
    }
    void ResizeObserver::observe(Nui::val target, ObserveOptions const& options) const
    {
        Nui::val optionsVal = Nui::val::object();
        optionsVal.set("box", options.box);
        val_.call<void>("observe", target, optionsVal);
    }
    void ResizeObserver::unobserve(Nui::val target) const
    {
        val_.call<void>("unobserve", target);
    }
}