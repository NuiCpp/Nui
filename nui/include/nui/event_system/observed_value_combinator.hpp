#pragma once

#include <nui/event_system/event_context.hpp>
#include <nui/event_system/observed_value.hpp>
#include <nui/utility/tuple_for_each.hpp>
#include <nui/utility/overloaded.hpp>
#include <nui/concepts.hpp>
#include <traits/functions.hpp>

#include <concepts>
#include <tuple>

namespace Nui
{
    template <typename... ObservedValues>
    class ObservedValueCombinatorBase
    {
      public:
        explicit constexpr ObservedValueCombinatorBase(
            Detail::ObservedAddReference_t<ObservedValues>&&... observedValues)
            : observedValues_{std::forward<Detail::ObservedAddReference_t<ObservedValues>>(observedValues)...}
        {}
        explicit constexpr ObservedValueCombinatorBase(
            std::tuple<Detail::ObservedAddReference_t<ObservedValues>...> observedValues)
            : observedValues_{std::move(observedValues)}
        {}

        constexpr void attachEvent(auto eventId) const
        {
            tupleForEach(
                observedValues_,
                Nui::overloaded{
                    [eventId](IsObserved auto const& observed) {
                        observed.attachEvent(eventId);
                    },
                    [eventId](IsWeakObserved auto const& observed) {
                        if (auto shared = observed.lock(); shared)
                            shared->attachEvent(eventId);
                    },
                });
        }

        constexpr void attachOneshotEvent(auto eventId) const
        {
            tupleForEach(
                observedValues_,
                Nui::overloaded{
                    [eventId](IsObserved auto const& observed) {
                        observed.attachOneshotEvent(eventId);
                    },
                    [eventId](IsWeakObserved auto const& observed) {
                        if (auto shared = observed.lock(); shared)
                            shared->attachOneshotEvent(eventId);
                    },
                });
        }

        /**
         * @brief Attaches an event to all observed values. An event id is only valid in its own context, so the
         * function is applied to the event context of the observed values, and again whenever a value uses another
         * context than the one before it.
         *
         * @param registerEvent Registers an event in the given event context and returns its id.
         */
        void attachEventInEachContext(std::invocable<EventContext&> auto&& registerEvent) const
        {
            EventContext const* lastContext = nullptr;
            auto eventId = EventContext::invalidEventId;
            const auto attach = [&](auto const& observed) {
                auto& context = observed.eventContext();
                if (&context != lastContext)
                {
                    eventId = registerEvent(context);
                    lastContext = &context;
                }
                observed.attachEvent(eventId);
            };
            tupleForEach(
                observedValues_,
                Nui::overloaded{
                    [&attach](IsObserved auto const& observed) {
                        attach(observed);
                    },
                    [&attach](IsWeakObserved auto const& observed) {
                        if (auto shared = observed.lock(); shared)
                            attach(*shared);
                    },
                });
        }

        bool usesOnlyGlobalContext() const
        {
            const auto isGlobal = Nui::overloaded{
                [](IsObserved auto const& observed) {
                    return observed.eventContext() == globalEventContext;
                },
                [](IsWeakObserved auto const& observed) {
                    const auto shared = observed.lock();
                    return !shared || shared->eventContext() == globalEventContext;
                },
            };

            return std::apply(
                [isGlobal](auto const&... observed) {
                    return (isGlobal(observed) && ...);
                },
                observedValues_);
        }

        std::tuple<Detail::ObservedAddReference_t<ObservedValues>...> const& observedValues() &
        {
            return observedValues_;
        }

        std::tuple<Detail::ObservedAddReference_t<ObservedValues>...> const& observedValues() const&
        {
            return observedValues_;
        }

        std::tuple<Detail::ObservedAddReference_t<ObservedValues>...>&& observedValues() &&
        {
            return std::move(observedValues_);
        }

        bool isAnyExpired() const
        {
            const auto isExpired = Nui::overloaded{
                [](IsObserved auto const&) {
                    return false;
                },
                [](IsWeakObserved auto const& observed) {
                    return observed.expired();
                },
            };

            return std::apply(
                [isExpired](auto const&... observed) {
                    return (isExpired(observed) || ...);
                },
                observedValues_);
        }

      protected:
        std::tuple<Detail::ObservedAddReference_t<ObservedValues>...> observedValues_;
    };

    template <typename... ObservedValues>
    class ObservedValueCombinator;

    template <typename RendererType, typename... ObservedValues>
    class ObservedValueCombinatorWithGenerator : public ObservedValueCombinatorBase<ObservedValues...>
    {
      public:
        using RendererTypeNoRef = std::decay_t<RendererType>;

        constexpr ObservedValueCombinatorWithGenerator(
            std::tuple<Detail::ObservedAddReference_t<ObservedValues>...> observedValues,
            RendererType generator)
            : ObservedValueCombinatorBase<ObservedValues...>{std::move(observedValues)}
            , generator_{std::move(generator)}
        {}

        ObservedValueCombinator<ObservedValues...> split() &&
        {
            return ObservedValueCombinator<ObservedValues...>{std::move(this->observedValues_)};
        }

        ObservedValueCombinator<ObservedValues...> combinator()
        {
            return ObservedValueCombinator<ObservedValues...>{this->observedValues_};
        }

        constexpr auto value() const
        {
            if constexpr (std::invocable<RendererTypeNoRef>)
                return generator_();
            else
            {
                return std::apply(
                    [&](auto const&... observed) {
                        return generator_([&observed]() {
                            // If weak pointer, lock and unpack:
                            if constexpr (IsWeakObserved<decltype(observed)>)
                            {
                                auto locked = observed.lock();
                                if (locked)
                                    return locked->value();
                                return typename std::decay_t<decltype(observed)>::element_type::observed_type{};
                            }
                            // shared_ptr->value()
                            else if constexpr (IsSharedObserved<decltype(observed)>)
                            {
                                return observed->value();
                            }
                            // regular observed
                            else
                            {
                                return observed.value();
                            }
                        }()...);
                    },
                    this->observedValues_);
            }
        }

        void generate(RendererTypeNoRef generator)
        {
            this->generator_ = std::move(generator);
        }

        /**
         * @brief Creates a new ObservedValueCombinatorWithGenerator that applies the provided function to the output of
         * the current generator.
         *
         * @tparam FunctionT
         * @param function
         * @return ObservedValueCombinatorWithGenerator<FunctionT, ObservedValues...>
         */
        template <typename FunctionT>
        auto regenerate(FunctionT&& function) const&
        {
            auto fn = [fn = std::forward<FunctionT>(function),
                       gen = generator_](typename ObservedValues::observed_type const&... unpacked) {
                return fn(gen(unpacked...));
            };

            return ObservedValueCombinatorWithGenerator<decltype(fn), ObservedValues...>{
                this->observedValues_,
                std::move(fn),
            };
        }

        /**
         * @brief Creates a new ObservedValueCombinatorWithGenerator that applies the provided function to the output of
         * the current generator. (Specialization for rvalue *this)
         *
         * @tparam FunctionT
         * @param function
         * @return ObservedValueCombinatorWithGenerator<FunctionT, ObservedValues...>
         */
        template <typename FunctionT>
        auto regenerate(FunctionT&& function) &&
        {
            auto fn = [fn = std::forward<FunctionT>(function),
                       gen = std::move(generator_)](typename ObservedValues::observed_type const&... unpacked) {
                return fn(gen(unpacked...));
            };

            return ObservedValueCombinatorWithGenerator<decltype(fn), ObservedValues...>{
                std::move(this->observedValues_),
                std::move(fn),
            };
        }

        RendererTypeNoRef generator() const&
        {
            return generator_;
        }
        RendererTypeNoRef generator() &&
        {
            return std::move(generator_);
        }

      protected:
        RendererTypeNoRef generator_;
    };

    template <typename... ObservedValues>
    class ObservedValueCombinator : public ObservedValueCombinatorBase<ObservedValues...>
    {
      public:
        using ObservedValueCombinatorBase<ObservedValues...>::ObservedValueCombinatorBase;
        using ObservedValueCombinatorBase<ObservedValues...>::observedValues_;

        template <typename RendererType>
        requires(
            std::invocable<RendererType> ||
            std::invocable<std::decay_t<RendererType>, typename std::decay_t<ObservedValues>::observed_type...> ||
            Traits::CallableOfArity<RendererType, sizeof...(ObservedValues)>)
        constexpr ObservedValueCombinatorWithGenerator<std::decay_t<RendererType>, ObservedValues...>
        generate(RendererType&& generator) const&
        {
            return ObservedValueCombinatorWithGenerator<std::decay_t<RendererType>, ObservedValues...>{
                observedValues_, std::forward<RendererType>(generator)};
        }

        template <typename RendererType>
        requires(
            std::invocable<RendererType> ||
            std::invocable<std::decay_t<RendererType>, typename std::decay_t<ObservedValues>::observed_type...> ||
            Traits::CallableOfArity<RendererType, sizeof...(ObservedValues)>)
        constexpr ObservedValueCombinatorWithGenerator<std::decay_t<RendererType>, ObservedValues...>
        generate(RendererType&& generator) &&
        {
            return ObservedValueCombinatorWithGenerator<std::decay_t<RendererType>, ObservedValues...>{
                std::move(observedValues_), std::forward<RendererType>(generator)};
        }
    };
    template <typename... ObservedValues>
    ObservedValueCombinator(ObservedValues&&...)
        -> ObservedValueCombinator<std::decay_t<Detail::ObservedAddReference_t<ObservedValues>>...>;
    template <typename... ObservedValues>
    ObservedValueCombinator(std::tuple<Detail::ObservedAddReference_t<ObservedValues>...>)
        -> ObservedValueCombinator<std::decay_t<Detail::ObservedAddReference_t<ObservedValues>>...>;

    /**
     * @brief Calls the function that follows, or the one given to generate, again when one of the values changes.
     *
     * That function must not change these or any other observed values, and must not execute events.
     */
    template <typename... ObservedValues>
    requires(IsObservedLike<ObservedValues> && ...)
    ObservedValueCombinator<std::decay_t<Detail::ObservedAddReference_t<ObservedValues>>...>
    observe(ObservedValues&&... observedValues)
    {
        return ObservedValueCombinator<std::decay_t<Detail::ObservedAddReference_t<ObservedValues>>...>{
            std::forward<Detail::ObservedAddReference_t<ObservedValues>>(observedValues)...};
    }

    template <typename... Types>
    struct IsObservedValueCombinatorImpl
    {
        static constexpr bool value = false;
    };

    template <typename... Types>
    struct IsObservedValueCombinatorImpl<ObservedValueCombinator<Types...>>
    {
        static constexpr bool value = true;
    };

    template <typename... Types>
    struct IsObservedValueCombinatorWithGeneratorImpl
    {
        static constexpr bool value = false;
    };

    template <typename... Types>
    struct IsObservedValueCombinatorWithGeneratorImpl<ObservedValueCombinatorWithGenerator<Types...>>
    {
        static constexpr bool value = true;
    };

    template <typename T>
    concept IsObservedValueCombinator = IsObservedValueCombinatorImpl<std::decay_t<T>>::value;

    template <typename T>
    concept IsObservedValueCombinatorWithGenerator = IsObservedValueCombinatorWithGeneratorImpl<std::decay_t<T>>::value;
}