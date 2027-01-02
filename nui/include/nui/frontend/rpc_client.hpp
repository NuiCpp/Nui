#pragma once

#include <nui/frontend/val.hpp>

#include <traits/functions.hpp>
#include <nui/frontend/api/console.hpp>
#include <nui/frontend/utility/functions.hpp>
#include <nui/frontend/utility/val_conversion.hpp>
#include <nui/shared/on_destroy.hpp>

#include <fmt/format.h>

#include <chrono>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>

namespace Nui
{
    namespace Detail
    {
        template <typename ReturnType, typename ArgsTypes, typename IndexSeq>
        struct FunctionWrapperImpl
        {};

        template <typename ArgT>
        constexpr static auto extractMember(Nui::val const& val) -> decltype(auto)
        {
            if constexpr (std::is_same_v<std::decay_t<ArgT>, Nui::val>)
                return val;
            else
            {
                std::decay_t<ArgT> value;
                convertFromVal(val, value);
                return value;
            }
        }

        template <typename ReturnType>
        struct FunctionWrapperImpl<ReturnType, std::tuple<Nui::val>, std::index_sequence<0>>
        {
            template <typename FunctionT>
            constexpr static auto wrapFunction(FunctionT&& func)
            {
                return [func = std::forward<FunctionT>(func)](Nui::val const& args) mutable {
                    func(args);
                };
            }
        };

        template <typename ReturnType, typename ArgType>
        struct FunctionWrapperImpl<ReturnType, std::tuple<ArgType>, std::index_sequence<0>>
        {
            template <typename FunctionT>
            constexpr static auto wrapFunction(FunctionT&& func)
            {
                return [func = std::forward<FunctionT>(func)](Nui::val const& arg) mutable {
                    func(extractMember<ArgType>(arg));
                };
            }
        };

        template <typename ReturnType, typename... ArgsTypes, std::size_t... Is>
        struct FunctionWrapperImpl<ReturnType, std::tuple<ArgsTypes...>, std::index_sequence<Is...>>
        {
            template <typename FunctionT>
            constexpr static auto wrapFunction(FunctionT&& func)
            {
                return [func = std::forward<FunctionT>(func)](Nui::val const& args) mutable {
                    func(extractMember<ArgsTypes>(args[Is])...);
                };
            }
        };

        template <typename ReturnType, typename ArgsTypes>
        struct FunctionWrapperImpl2
        {};

        template <typename ReturnType, typename... ArgsTypes>
        struct FunctionWrapperImpl2<ReturnType, std::tuple<ArgsTypes...>>
            : public FunctionWrapperImpl<ReturnType, std::tuple<ArgsTypes...>, std::index_sequence_for<ArgsTypes...>>
        {};

        template <typename FunctionT>
        struct FunctionWrapper
            : public FunctionWrapperImpl2<
                  typename Traits::FunctionTraits<std::decay_t<FunctionT>>::ReturnType,
                  typename Traits::FunctionTraits<std::decay_t<FunctionT>>::ArgsTuple>
        {};
    }

    class RpcClient
    {
      public:
        class RemoteCallable
        {
          public:
            template <typename... Args>
            auto operator()(Args&&... args) const
            {
                using namespace std::string_literals;
                if (!resolve())
                {
                    WebApi::Console::error("Remote callable with name '"s + name_ + "' is undefined");
                    return Nui::val::undefined();
                }
                if (backChannel_.empty())
                    return callable_(convertToVal(args)...);
                return callable_(convertToVal(backChannel_), convertToVal(args)...);
            }
            auto operator()(Nui::val val) const
            {
                using namespace std::string_literals;
                if (!resolve())
                {
                    WebApi::Console::error("Remote callable with name '"s + name_ + "' is undefined");
                    return Nui::val::undefined();
                }
                if (backChannel_.empty())
                    return callable_(val);
                return callable_(convertToVal(backChannel_), val);
            }

            bool isValid() const
            {
                return resolve();
            }

            explicit operator bool() const
            {
                return isValid();
            }

            explicit RemoteCallable(std::string name)
                : name_{std::move(name)}
                , backChannel_{}
                , callable_{Nui::val::undefined()}
                , isSet_{false}
            {}

            RemoteCallable(std::string name, std::string backChannel)
                : name_{std::move(name)}
                , backChannel_{std::move(backChannel)}
                , callable_{Nui::val::undefined()}
                , isSet_{false}
            {}

          private:
            bool resolve() const
            {
                using namespace std::string_literals;
                if (isSet_)
                    return true;

                const auto rpcObject = Nui::val::global("nui_rpc");
                if (rpcObject.isUndefined())
                    return false;

                callable_ = Nui::val::global("nui_rpc")["backend"][name_.c_str()];
                isSet_ = !callable_.isUndefined();
                return isSet_;
            }

          private:
            std::string name_;
            std::string backChannel_;
            mutable Nui::val callable_;
            mutable bool isSet_;
        };

        /**
         * @brief Get a callable remote function.
         *
         * @param name Name of the function.
         * @return auto A wrapper that can be called.
         */
        static auto getRemoteCallable(std::string name)
        {
            return RemoteCallable{std::move(name)};
        }

        /**
         * @brief Get a callable remote function and call it immediately.
         *
         * @param name Name of the function.
         * @param args Arguments to pass to the function.
         * @return auto The result of the function.
         */
        template <typename... ArgsT>
        static auto call(std::string name, ArgsT&&... args)
        {
            return getRemoteCallable(std::move(name))(std::forward<ArgsT>(args)...);
        }

        /**
         * @brief Get a callable remote function and call it immediately with a callback.
         *
         * @param name Name of the function.
         * @param cb The callback function.
         * @param args Arguments to pass to the function.
         * @return auto The result of the function.
         */
        template <typename FunctionT, typename... ArgsT>
        static auto callWithBackChannel(std::string name, FunctionT&& cb, ArgsT&&... args)
        {
            return getRemoteCallableWithBackChannel(std::move(name), std::forward<FunctionT>(cb))(
                std::forward<ArgsT>(args)...);
        }

        /**
         * @brief Get a callable remote function and register a temporary callable for a response.
         */
        template <typename FunctionT>
        static auto getRemoteCallableWithBackChannel(std::string name, FunctionT&& func)
        {
            auto tempFn = registerFunctionOnce(std::forward<FunctionT>(func), name);
            return RemoteCallable{std::move(name), std::move(tempFn)};
        }

        /**
         * @brief Registers a single shot function that is removed after it was called.
         *
         * @param func The function to call.
         * @return std::string The generated name of the function.
         */
        template <typename FunctionT>
        static std::string registerFunctionOnce(FunctionT&& func, std::string const& functionAddendum = "")
        {
            using namespace std::string_literals;
            if (Nui::val::global("nui_rpc").isUndefined())
            {
                WebApi::Console::error("rpc was not setup by backend"s);
                return {};
            }
            auto tempId = Nui::val::global("nui_rpc")["tempId"].as<uint32_t>() + 1;
            Nui::val::global("nui_rpc").set("tempId", tempId);
            const auto tempIdString = fmt::format("temp_{}_{}", tempId, functionAddendum);
            Nui::val::global("nui_rpc")["frontend"].set(
                tempIdString,
                Nui::bind(
                    [funcInner = Detail::FunctionWrapper<FunctionT>::wrapFunction(std::forward<FunctionT>(func)),
                     tempIdString](Nui::val param) mutable {
                        try
                        {
                            funcInner(param);
                        }
                        catch (std::exception const& exc)
                        {
                            // If you see this, never let an exception bubble up from your rpc function!
                            WebApi::Console::error(
                                "Caught exception leaving rpc function '{}': {}", tempIdString, exc.what());
                        }
                        catch (...)
                        {
                            // If you see this, never let an exception bubble up from your rpc function!
                            // Also, please only throw things that derive from std::exception!
                            WebApi::Console::error("Caught unknown exception leaving rpc function '{}'", tempIdString);
                        }
                        Nui::val::global("nui_rpc")["frontend"].delete_(tempIdString);
                    },
                    std::placeholders::_1));
            return tempIdString;
        }

        /**
         * @brief Register a permanent function that is callable from the backend.
         *
         * @param name The name of the function.
         * @param func The function itself.
         */
        template <typename FunctionT>
        static void registerFunction(std::string const& name, FunctionT&& func)
        {
            using namespace std::string_literals;
            if (Nui::val::global("nui_rpc").isUndefined())
            {
                WebApi::Console::error("rpc was not setup by backend"s);
                return;
            }
            Nui::val::global("nui_rpc")["frontend"].set(
                name.c_str(),
                Nui::bind(
                    [funcInner = Detail::FunctionWrapper<FunctionT>::wrapFunction(std::forward<FunctionT>(func)),
                     name](Nui::val param) mutable {
                        try
                        {
                            funcInner(param);
                        }
                        catch (std::exception const& exc)
                        {
                            // If you see this, never let an exception bubble up from your rpc function!
                            WebApi::Console::error("Caught exception leaving rpc function '{}': {}", name, exc.what());
                        }
                        catch (...)
                        {
                            // If you see this, never let an exception bubble up from your rpc function!
                            // Also, please only throw things that derive from std::exception!
                            WebApi::Console::error("Caught unknown exception leaving rpc function '{}'", name);
                        }
                    },
                    std::placeholders::_1));
        }

        /**
         * @brief Unregister a function.
         *
         * @param name The name of the function.
         */
        static void unregisterFunction(std::string const& name)
        {
            using namespace std::string_literals;
            if (Nui::val::global("nui_rpc").isUndefined())
            {
                WebApi::Console::error("rpc was not setup by backend"s);
                return;
            }
            Nui::val::global("nui_rpc")["frontend"].delete_(name.c_str());
        }

        struct AutoUnregister : public OnDestroy
        {
            AutoUnregister()
                : OnDestroy{[]() {}}
            {}
            explicit AutoUnregister(std::string name)
                : OnDestroy{[name]() {
                    unregisterFunction(name);
                }}
                , name_{std::move(name)}
            {}
            ~AutoUnregister() = default;

            AutoUnregister(AutoUnregister const&) = delete;
            AutoUnregister(AutoUnregister&& other) noexcept
                : OnDestroy{std::move(other)}
                , name_{std::exchange(other.name_, {})}
            {}
            AutoUnregister& operator=(AutoUnregister const&) = delete;
            /// Unregisters the function that is replaced, unless the new one was registered with the same name.
            AutoUnregister& operator=(AutoUnregister&& other) noexcept
            {
                if (this != &other)
                {
                    // Taken out first, the function that is replaced can own other.
                    AutoUnregister next{std::move(other)};
                    if (next.isArmed() && name_ == next.name_)
                        disarm();
                    const AutoUnregister old{std::move(*this)};
                    OnDestroy::operator=(std::move(next));
                    name_ = std::move(next.name_);
                }
                return *this;
            }

            void reset()
            {
                trigger();
                name_.clear();
            }

          private:
            std::string name_{};
        };

        template <typename FunctionT>
        static AutoUnregister autoRegisterFunction(std::string const& name, FunctionT&& func)
        {
            registerFunction(name, std::forward<FunctionT>(func));
            return AutoUnregister{name};
        }

        static void awaitRpcAvailable(
            std::function<void(bool timeout)> onAvailable,
            std::chrono::seconds maxWait,
            std::chrono::milliseconds checkInterval = std::chrono::milliseconds(100))
        {
            auto startTime = std::chrono::steady_clock::now();
            std::shared_ptr<int> intervalId = std::make_shared<int>(0);
            auto ask = []() -> void {
                auto view = Nui::val::global("__webview__");
                if (view.isUndefined())
                    return;
                view.call<void>("post", std::string{R"({"type": "rpc_alive"})"});
                return;
            };
            *intervalId =
                Nui::val::global()
                    .call<Nui::val>(
                        "setInterval",
                        Nui::bind([onAvailable = std::move(onAvailable), intervalId, startTime, maxWait, ask]() {
                            const auto now = std::chrono::steady_clock::now();
                            if (now - startTime > maxWait)
                            {
                                // Timeout
                                Nui::val::global().call<void>("clearInterval", *intervalId);
                                onAvailable(true);
                                return;
                            }

                            if (Nui::val::global("nui_rpc").isUndefined())
                                return ask();

                            auto rpcObject = Nui::val::global("nui_rpc");
                            if (!rpcObject.hasOwnProperty("initialized"))
                                return ask();

                            if (!rpcObject["initialized"].as<bool>())
                                return ask();

                            Nui::val::global().call<void>("clearInterval", *intervalId);
                            onAvailable(false);
                        }),
                        static_cast<int>(checkInterval.count()))
                    .as<int>();
        }
    };
}