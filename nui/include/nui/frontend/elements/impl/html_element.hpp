#pragma once

#include <nui/event_system/observed_value.hpp>
#include <nui/event_system/observed_value_combinator.hpp>
#include <nui/event_system/range.hpp>
#include <nui/event_system/event_context.hpp>
#include <nui/frontend/dom/element_fwd.hpp>
#include <nui/frontend/elements/detail/fragment_context.hpp>
#include <nui/frontend/elements/impl/html_element_bridge.hpp>
#include <nui/frontend/attributes/impl/attribute.hpp>
#include <nui/frontend/elements/impl/materialize.hpp>
#include <nui/frontend/elements/impl/make_children_update_event.hpp>
#include <nui/frontend/elements/impl/range_renderer.hpp>
#include <nui/concepts.hpp>
#include <nui/utility/scope_exit.hpp>

#include <traits/functions.hpp>
#include <nui/frontend/val.hpp>

#include <vector>
#include <utility>
#include <concepts>
#include <memory>
#include <functional>

namespace Nui
{
    class HtmlElement;

    namespace Detail
    {
        /// Moves the values into a vector, an initializer list would copy them.
        template <typename T, typename... Args>
        std::vector<T> makeVector(Args&&... args)
        {
            if constexpr ((std::convertible_to<Args, T> && ...))
            {
                std::vector<T> result;
                result.reserve(sizeof...(Args));
                (result.emplace_back(std::forward<Args>(args)), ...);
                return result;
            }
            else
                return std::vector<T>{std::forward<Args>(args)...};
        }
    }

    //----------------------------------------------------------------------------------------------
    // Workaround Helper Classes for Linkage Bug in WASM-LD.
    //----------------------------------------------------------------------------------------------
    template <typename HtmlElem>
    struct ChildrenRenderer
    {
      public:
        ChildrenRenderer(
            HtmlElem htmlElement,
            std::vector<std::function<std::shared_ptr<Dom::Element>(Dom::Element&, Renderer const&)>> children);

        std::shared_ptr<Dom::Element> operator()(Dom::Element& parentElement, Renderer const& gen) const;

      private:
        HtmlElem htmlElement_;
        std::vector<std::function<std::shared_ptr<Dom::Element>(Dom::Element&, Renderer const&)>> children_;
    };
    template <typename HtmlElem>
    struct TrivialRenderer
    {
      public:
        explicit TrivialRenderer(HtmlElem htmlElement);
        std::shared_ptr<Dom::Element> operator()(Dom::Element& parentElement, Renderer const& gen) const;

      private:
        HtmlElem htmlElement_;
    };
    //----------------------------------------------------------------------------------------------
    class HtmlElement
    {
      public:
        friend class DomElement;

        HtmlElement(HtmlElement const&) = default;
        HtmlElement(HtmlElement&&) = default;
        HtmlElement& operator=(HtmlElement const&) = default;
        HtmlElement& operator=(HtmlElement&&) = default;
        virtual ~HtmlElement() = default;

        HtmlElement(char const* name, HtmlElementBridge const* bridge, std::vector<Attribute> const& attributes)
            : name_{name}
            , bridge_{bridge}
            , attributes_{attributes}
        {}
        HtmlElement(char const* name, HtmlElementBridge const* bridge, std::vector<Attribute>&& attributes)
            : name_{name}
            , bridge_{bridge}
            , attributes_{std::move(attributes)}
        {}
        template <typename... T>
        HtmlElement(char const* name, HtmlElementBridge const* bridge, T&&... attributes)
            : name_{name}
            , bridge_{bridge}
            , attributes_{Detail::makeVector<Attribute>(std::forward<T>(attributes)...)}
        {}

        HtmlElement clone() const
        {
            return {name_, bridge_, attributes_};
        }

      private:
        template <typename... ObservedValues, Traits::Callable GeneratorT>
        auto reactiveRender(ObservedValueCombinator<ObservedValues...> observedValues, GeneratorT&& elementRenderer) &&
        {
            return [self = std::move(*this),
                    observedValues = std::move(observedValues),
                    elementRenderer =
                        std::forward<GeneratorT>(elementRenderer)](auto& parentElement, Renderer const& gen) {
                using ElementType = std::decay_t<decltype(parentElement)>;

                // function is called when observed values change to refabricate the children. It holds itself only
                // weakly: the event that calls it owns it, so it is released even when that event is removed uncalled.
                auto childrenRefabricator = std::make_shared<std::function<void()>>();

                auto&& createdSelf = renderElement(gen, parentElement, self);

                using RenderInvokeResultType = Traits::FunctionTraits<decltype(elementRenderer)>::ReturnType;
                auto render = [](auto& elementRenderer, auto const& observedValues) {
                    if constexpr (Traits::FunctionTraits<std::decay_t<decltype(elementRenderer)>>::arity == 0)
                    {
                        return elementRenderer();
                    }
                    else
                    {
                        // Call renderer function that takes observed values as arguments, with the current values of
                        // the observed values.
                        return std::apply(
                            [&](auto const&... observed) {
                                return elementRenderer([&observed]() {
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
                            observedValues.observedValues());
                    }
                };

                if (gen.type == RendererType::Inplace)
                {
                    *childrenRefabricator = [observedValues,
                                             elementRenderer,
                                             render,
                                             fragmentContext = Detail::FragmentContext<ElementType>{},
                                             createdSelfWeak = std::weak_ptr<ElementType>(createdSelf),
                                             childrenRefabricatorWeak = std::weak_ptr{childrenRefabricator}]() mutable {
                        auto childrenRefabricator = childrenRefabricatorWeak.lock();
                        fragmentContext.clear();

                        auto parent = createdSelfWeak.lock();
                        if (!childrenRefabricator || !parent || observedValues.isAnyExpired())
                            return;

                        // Not removed with the parent, which can contain several fragments.
                        static_cast<void>(
                            Detail::makeChildrenUpdateEvent(observedValues, childrenRefabricator, createdSelfWeak));

                        // regenerate children
                        if constexpr ((std::is_same_v<RenderInvokeResultType, std::string>))
                            parent->setTextContent(render(elementRenderer, observedValues));
                        else if constexpr ((std::is_same_v<RenderInvokeResultType, std::optional<std::string>>))
                        {
                            const auto result = render(elementRenderer, observedValues);
                            if (result)
                                parent->setTextContent(*result);
                        }
                        else
                            fragmentContext.push(render(elementRenderer, observedValues)(
                                *parent, Renderer{.type = RendererType::Fragment}));
                    };
                }
                else
                {
                    *childrenRefabricator = [observedValues,
                                             elementRenderer,
                                             render,
                                             createdSelfWeak = std::weak_ptr<ElementType>(createdSelf),
                                             childrenRefabricatorWeak = std::weak_ptr{childrenRefabricator}]() mutable {
                        auto childrenRefabricator = childrenRefabricatorWeak.lock();
                        auto parent = createdSelfWeak.lock();
                        if (!childrenRefabricator || !parent || observedValues.isAnyExpired())
                            return;

                        // clear children
                        parent->clearChildren();
                        parent->setChildrenEvent(
                            Detail::makeChildrenUpdateEvent(observedValues, childrenRefabricator, createdSelfWeak));

                        // regenerate children
                        if constexpr ((std::is_same_v<RenderInvokeResultType, std::string>))
                            parent->setTextContent(render(elementRenderer, observedValues));
                        else if constexpr ((std::is_same_v<RenderInvokeResultType, std::optional<std::string>>))
                        {
                            const auto result = render(elementRenderer, observedValues);
                            if (result)
                                parent->setTextContent(*result);
                        }
                        else
                            render(elementRenderer, observedValues)(*parent, Renderer{.type = RendererType::Append});
                    };
                }

                (*childrenRefabricator)();
                return createdSelf;
            };
        }

        template <typename RangeType, typename GeneratorT>
        // NOLINTNEXTLINE(cppcoreguidelines-missing-std-forward)
        auto rangeRender(RangeType&& valueRange, GeneratorT&& elementRenderer) &&
        {
            using RowRenderer = std::decay_t<GeneratorT>;
            return [self = std::move(*this),
                    rangeRenderer = std::make_shared<
                        Detail::RangeRenderer<std::decay_t<RangeType>, RowRenderer, RangeType::isRandomAccess>>(
                        std::forward<RangeType>(valueRange).underlying(),
                        std::forward<GeneratorT>(elementRenderer),
                        valueRange.ejectBefore(),
                        valueRange.ejectAfter())](auto& parentElement, Renderer const& gen) mutable {
                if (gen.type == RendererType::Inplace)
                    throw std::runtime_error("fragments are not supported for range generators");

                auto&& materialized = renderElement(gen, parentElement, self);
                (*rangeRenderer)(materialized);
                return materialized;
            };
        }

      public:
        // Children functions:
        template <typename... ElementT>
        requires requires(ElementT&&... elements) {
            std::vector<std::function<std::shared_ptr<Dom::Element>(Dom::Element&, Renderer const&)>>{
                std::forward<ElementT>(elements)...};
        }
        auto operator()(ElementT&&... elements) &&
        {
            return std::function<std::shared_ptr<Dom::Element>(Dom::Element&, Renderer const&)>{
                ChildrenRenderer<HtmlElement>{
                    std::move(*this),
                    Detail::makeVector<std::function<std::shared_ptr<Dom::Element>(Dom::Element&, Renderer const&)>>(
                        std::forward<ElementT>(elements)...)}};

            // Unknown Linkage BUG in wasm-ld :(
            // return
            //     [self = std::move(*this),
            //      children = std::vector<std::function<std::shared_ptr<Dom::Element>(Dom::Element&, Renderer
            //      const&)>>{
            //          std::forward<ElementT>(elements)...}](auto& parentElement, Renderer const& gen) {
            //         auto materialized = renderElement(gen, parentElement, self);
            //         materialized->appendElements(children);
            //         return materialized;
            //     };
        }

        // Trivial case:
        auto operator()() &&
        {
            return std::function<std::shared_ptr<Dom::Element>(Dom::Element&, Renderer const&)>{
                TrivialRenderer<HtmlElement>{std::move(*this)}};

            // Unknown Linkage BUG in wasm-ld :(
            // return [self = std::move(*this)](auto& parentElement, Renderer const& gen) {
            //     return renderElement(gen, parentElement, self);
            // };
        }

        // Text content functions:
        template <typename T>
        requires std::same_as<std::decay_t<T>, std::string>
        auto operator()(T&& text) &&
        {
            return [self = std::move(*this), text = std::forward<T>(text)](auto& parentElement, Renderer const& gen) {
                auto materialized = renderElement(gen, parentElement, self);
                materialized->setTextContent(text);
                return materialized;
            };
        }
        auto operator()(std::string_view view) &&
        {
            return [self = std::move(*this), view](auto& parentElement, Renderer const& gen) {
                auto materialized = renderElement(gen, parentElement, self);
                materialized->setTextContent(view);
                return materialized;
            };
        }
        auto operator()(char const* text) &&
        {
            return [self = std::move(*this), text](auto& parentElement, Renderer const& gen) {
                auto materialized = renderElement(gen, parentElement, self);
                materialized->setTextContent(text);
                return materialized;
            };
        }
        template <typename T>
        requires Fundamental<T>
        auto operator()(T fundamental) &&
        {
            return [self = std::move(*this), fundamental](auto& parentElement, Renderer const& gen) {
                auto materialized = renderElement(gen, parentElement, self);
                materialized->setTextContent(std::to_string(fundamental));
                return materialized;
            };
        }

        // Generator functions:
        template <typename GeneratorT>
        requires InvocableReturns<GeneratorT, std::string>
        auto operator()(GeneratorT&& textGenerator) &&
        {
            return [self = std::move(*this),
                    textGenerator = std::forward<GeneratorT>(textGenerator)](auto& parentElement, Renderer const& gen) {
                auto materialized = renderElement(gen, parentElement, self);
                materialized->setTextContent(textGenerator());
                return materialized;
            };
        }
        template <std::invocable GeneratorT>
        requires(!InvocableReturns<GeneratorT, std::string>)
        auto operator()(GeneratorT&& elementRenderer) &&
        {
            return [self = std::move(*this), elementRenderer = std::forward<GeneratorT>(elementRenderer)](
                       auto& parentElement, Renderer const& gen) {
                auto materialized = renderElement(gen, parentElement, self);
                elementRenderer()(*materialized, Renderer{.type = RendererType::Append});
                return materialized;
            };
        }
        template <typename T, std::invocable<T&, Renderer const&> GeneratorT>
        requires InvocableReturns<GeneratorT, std::string>
        auto operator()(GeneratorT&& elementRenderer) &&
        {
            return [self = std::move(*this), elementRenderer = std::forward<GeneratorT>(elementRenderer)](
                       auto& parentElement, Renderer const& gen) {
                auto materialized = renderElement(gen, parentElement, self);
                materialized->setTextContent(elementRenderer(*materialized, Renderer{.type = RendererType::Append}));
                return materialized;
            };
        }

        // Reactive functions:
        template <typename... ObservedValues, Traits::Callable GeneratorT>
        auto operator()(ObservedValueCombinatorWithGenerator<GeneratorT, ObservedValues...> combinator) &&
        {
            return std::move(*this).operator()(std::move(combinator).split(), std::move(combinator).generator());
        }
        template <typename... ObservedValues, Traits::Callable GeneratorT>
        auto operator()(ObservedValueCombinator<ObservedValues...> observedValues, GeneratorT&& elementRenderer) &&
        {
            return std::move(*this).reactiveRender(
                std::move(observedValues), std::forward<GeneratorT>(elementRenderer));
        }

        // Range functions:
        template <typename ObservedValue, typename GeneratorT>
        auto operator()(ObservedRange<ObservedValue> observedRange, GeneratorT&& elementRenderer) &&
        {
            return std::move(*this).rangeRender(std::move(observedRange), std::forward<GeneratorT>(elementRenderer));
        }
        template <typename ObservedValue, typename GeneratorT>
        auto operator()(std::pair<ObservedRange<ObservedValue>, GeneratorT>&& mapPair) &&
        {
            return std::move(*this).rangeRender(std::move(mapPair.first), std::move(mapPair.second));
        }
        template <typename IteratorT, typename GeneratorT, typename... ObservedT>
        // NOLINTNEXTLINE(cppcoreguidelines-missing-std-forward): false positive
        auto operator()(UnoptimizedRange<IteratorT, ObservedT...>&& unoptimizedRange, GeneratorT&& elementRenderer) &&
        {
            using RowRenderer = std::decay_t<GeneratorT>;
            return [self = std::move(*this),
                    rangeRenderer =
                        std::make_shared<Detail::UnoptimizedRangeRenderer<IteratorT, RowRenderer, ObservedT...>>(
                            std::move(unoptimizedRange), std::forward<GeneratorT>(elementRenderer))](
                       auto& parentElement, Renderer const& gen) {
                if (gen.type == RendererType::Inplace)
                    throw std::runtime_error("fragments are not supported for range generators");

                auto&& materialized = renderElement(gen, parentElement, self);
                (*rangeRenderer)(materialized);
                return materialized;
            };
        }

        // Observed text and number content functions:
        template <typename Tags>
        auto operator()(Observed<std::string, Tags> const& observedString) &&
        {
            return std::move(*this).operator()(observe(observedString), [&observedString]() -> std::string {
                return observedString.value();
            });
        }
        template <typename T, typename Tags>
        requires Fundamental<T>
        auto operator()(Observed<T, Tags> const& observedNumber) &&
        {
            return std::move(*this).operator()(observe(observedNumber), [&observedNumber]() -> std::string {
                return std::to_string(observedNumber.value());
            });
        }

        std::vector<Attribute> const& attributes() const
        {
            return attributes_;
        }

        char const* name() const
        {
            return name_;
        }

        HtmlElementBridge const* bridge() const
        {
            return bridge_;
        }

      private:
        char const* name_;
        HtmlElementBridge const* bridge_;
        std::vector<Attribute> attributes_;
    };
}