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
                trigger();
                onDestroy_ = std::exchange(other.onDestroy_, nullptr);
            }
            return *this;
        }
        ~OnDestroy()
        {
            if (onDestroy_)
                onDestroy_();
        }
        void trigger()
        {
            if (onDestroy_)
            {
                onDestroy_();
                onDestroy_ = nullptr;
            }
        }

      protected:
        void disarm()
        {
            onDestroy_ = nullptr;
        }

      private:
        std::function<void()> onDestroy_;
    };
}