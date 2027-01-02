#pragma once

#include <functional>
#include <utility>

namespace Nui
{
    class OnDestroy
    {
      public:
        explicit OnDestroy(std::function<void()> onDestroy)
            : onDestroy_{std::move(onDestroy)}
        {}
        OnDestroy(OnDestroy const&) = delete;
        OnDestroy(OnDestroy&& other) noexcept
            : onDestroy_{std::exchange(other.onDestroy_, nullptr)}
        {}
        OnDestroy& operator=(OnDestroy const&) = delete;
        /// Calls the function that is replaced, like destroying it does.
        OnDestroy& operator=(OnDestroy&& other) noexcept
        {
            if (this != &other)
            {
                const OnDestroy old{std::move(*this)};
                onDestroy_ = std::exchange(other.onDestroy_, nullptr);
            }
            return *this;
        }
        ~OnDestroy()
        {
            trigger();
        }
        void trigger()
        {
            // Taken out first, the function may use this object.
            if (const auto function = std::exchange(onDestroy_, nullptr))
                function();
        }

      protected:
        bool isArmed() const
        {
            return static_cast<bool>(onDestroy_);
        }
        void disarm()
        {
            onDestroy_ = nullptr;
        }

      private:
        std::function<void()> onDestroy_;
    };
}