namespace Nui::Detail
{
    enum RangeStillValid : bool
    {
        InvalidateRange = false,
        KeepRange = true,
    };

    template <typename ObservedType>
    struct HoldToken
    {
        // FIXME: Remove this, when getValueRange overload is not instantiated for non weak observed types
        std::shared_ptr<ObservedType> locked;
    };

    template <typename T>
    struct HoldToken<std::weak_ptr<T>>
    {
        std::shared_ptr<T> locked;
    };

    /// Only the element that was rendered last is updated. Right after rendering the previous one can still exist, when
    /// both are changed by the same update.
    inline void assertNotShownTwice(
        [[maybe_unused]] std::weak_ptr<Dom::Element> const& previous,
        [[maybe_unused]] std::shared_ptr<Dom::Element> const& current)
    {
#ifndef NDEBUG
        if (!previous.expired() && previous.lock() != current)
        {
            globalEventContext.delayToAfterProcessing([previous]() {
                NUI_ASSERT(previous.expired(), "A renderer with a range must not be shown in two places at once.");
            });
        }
#endif
    }

    template <typename T>
    using CommonHoldToken = ::Nui::Detail::HoldToken<ObservedAddMutableReference_raw<typename T::ObservedType>>;

    template <typename RangeT, typename GeneratorT>
    class BasicObservedRenderer
    {
      public:
        using ObservedType = typename RangeT::ObservedType;
        using HoldToken = CommonHoldToken<RangeT>;
        using RendererVector =
            std::vector<std::function<std::shared_ptr<Dom::Element>(Dom::Element&, Renderer const&)>>;

        template <typename Generator = GeneratorT>
        BasicObservedRenderer(
            ObservedAddMutableReference_t<ObservedType>&& observed,
            Generator&& elementRenderer,
            RendererVector&& before,
            RendererVector&& after)
            : elementRenderer_{std::forward<Generator>(elementRenderer)}
            , before_{std::move(before)}
            , after_{std::move(after)}
            , valueRange_{std::forward<ObservedAddMutableReference_t<ObservedType>>(observed)}
        {}
        virtual ~BasicObservedRenderer() = default;
        BasicObservedRenderer(BasicObservedRenderer const&) = delete;
        BasicObservedRenderer(BasicObservedRenderer&&) = delete;
        BasicObservedRenderer& operator=(BasicObservedRenderer const&) = delete;
        BasicObservedRenderer& operator=(BasicObservedRenderer&&) = delete;

        /**
         * @brief Handles getting the value range, taking care of weak observed types.
         *
         * @param holder A hold token that keeps locked weak pointers alive.
         * @return auto* A pointer to a Nui::Observed<T, Tags>.
         */
        auto* getValueRange(HoldToken& holder)
        {
            return Nui::overloaded{
                [](::Nui::IsObserved auto& valueRange) {
                    return &valueRange;
                },
                [&holder](::Nui::IsWeakObserved auto& valueRange) {
                    holder.locked = valueRange.lock();
                    // get() yields nullptr when the weak_ptr could not be locked; both
                    // overloads must return the same Observed* type for auto deduction.
                    return holder.locked.get();
                },
            }(valueRange_);
        }

        /**
         * @brief Conditionally renders the entire range anew. Returns whether a full range update was actually
         * performed
         *
         * @param parent The parent element that holds all children.
         * @param force Force a full range update in all cases.
         * @return true A full range update was performed
         * @return false Nothing was done.
         */
        bool fullRangeUpdate(auto& parent, bool force = false)
        {
            auto valueRangeHolder = HoldToken{};
            auto* valueRange = getValueRange(valueRangeHolder);
            if (valueRange == nullptr)
                return false;

            if (ownContext().isFullRangeUpdate() || force)
            {
                // Held until the new children are rendered.
                const auto stabilized = parent->clearChildren();
                if (!before_.empty())
                    parent->appendElements(before_, Renderer{.type = RendererType::Append, .isInRange = true});
                renderedBeforeCount_ = parent->childCount();

                long long counter = 0;
                for (auto& element : valueRange->value())
                    elementRenderer_(counter++, element)(
                        *parent, Renderer{.type = RendererType::Append, .isInRange = true});
                ownContext().onFullRangeUpdateDone();

                const auto childCountBeforeAfter = parent->childCount();
                if (!after_.empty())
                    parent->appendElements(after_, Renderer{.type = RendererType::Append, .isInRange = true});
                renderedAfterCount_ = parent->childCount() - childCountBeforeAfter;
                return true;
            }
            return false;
        }

        virtual bool updateChildren(bool initial) = 0;

      protected:
        RangeEventContext& ownContext()
        {
            return *ownContext_;
        }
        /// The same renderer can be rendered again. Attached twice, the context would track every change twice.
        void attachOwnContext(auto const& valueRange)
        {
            if (attachedTo_.expired())
                attachedTo_ = valueRange.attachReaderContext(ownContext_);
        }
        /// The children that render the rows, without the elements before and after them.
        long renderedRowCount(auto const& parent) const
        {
            return static_cast<long>(parent->childCount()) - static_cast<long>(renderedBeforeCount_) -
                static_cast<long>(renderedAfterCount_);
        }

      protected:
        GeneratorT elementRenderer_;
        std::weak_ptr<Nui::Dom::Element> weakMaterialized_;
        RenderedContext renderedContext_{};
        RendererVector before_;
        RendererVector after_;
        std::size_t renderedBeforeCount_{0};
        std::size_t renderedAfterCount_{0};
        std::shared_ptr<RangeEventContext> ownContext_{std::make_shared<RangeEventContext>()};
        /// Expires with the observed container that the context is attached to.
        std::weak_ptr<void> attachedTo_{};

      private:
        ObservedAddMutableReference_t<ObservedType> valueRange_;
    };

    template <typename RangeT, typename GeneratorT>
    class RangeRenderer<RangeT, GeneratorT, true>
        : public BasicObservedRenderer<RangeT, GeneratorT>
        , public std::enable_shared_from_this<RangeRenderer<RangeT, GeneratorT, true>>
    {
      public:
        using BasicObservedRenderer<RangeT, GeneratorT>::BasicObservedRenderer;
        using BasicObservedRenderer<RangeT, GeneratorT>::weakMaterialized_;
        using BasicObservedRenderer<RangeT, GeneratorT>::elementRenderer_;
        using BasicObservedRenderer<RangeT, GeneratorT>::fullRangeUpdate;
        using BasicObservedRenderer<RangeT, GeneratorT>::getValueRange;
        using BasicObservedRenderer<RangeT, GeneratorT>::attachedTo_;
        using BasicObservedRenderer<RangeT, GeneratorT>::ownContext;
        using BasicObservedRenderer<RangeT, GeneratorT>::before_;
        using BasicObservedRenderer<RangeT, GeneratorT>::after_;
        using BasicObservedRenderer<RangeT, GeneratorT>::renderedBeforeCount_;
        using BasicObservedRenderer<RangeT, GeneratorT>::renderedRowCount;

        /// @return false if a range is out of bounds, nothing is rendered from there on.
        bool insertions(auto& parent, auto const& ranges)
        {
            auto valueRangeHolder = CommonHoldToken<RangeT>{};
            auto* valueRange = getValueRange(valueRangeHolder);
            if (valueRange == nullptr)
                return true;

            const auto rowCount = static_cast<long>(valueRange->value().size());
            for (auto i = ranges.begin(), end = ranges.end(); i != end; ++i)
            {
                // Inserts are replayed from the front, each one starts at most right after the rows rendered so far.
                if (i->low() < 0 || i->high() >= rowCount || i->low() > renderedRowCount(parent))
                    return false;
                for (auto r = i->low(), high = i->high(); r <= high; ++r)
                {
                    elementRenderer_(r, valueRange->value()[static_cast<std::size_t>(r)])(
                        *parent,
                        Renderer{
                            .type = RendererType::Insert,
                            .metadata = static_cast<std::size_t>(r) + renderedBeforeCount_,
                            .isInRange = true});
                }
            }
            return true;
        }

        /// @return false if a range is out of bounds, nothing is rendered from there on.
        bool modifications(auto& parent, auto const& ranges)
        {
            auto valueRangeHolder = CommonHoldToken<RangeT>{};
            auto* valueRange = getValueRange(valueRangeHolder);
            if (valueRange == nullptr)
                return true;

            const auto rowCount = static_cast<long>(valueRange->value().size());
            for (auto const& range : ranges)
            {
                if (range.low() < 0 || range.high() >= rowCount || range.high() >= renderedRowCount(parent))
                    return false;
                for (auto r = range.low(), high = range.high(); r <= high; ++r)
                {
                    elementRenderer_(r, valueRange->value()[static_cast<std::size_t>(r)])(
                        *(*parent)[static_cast<std::size_t>(r) + renderedBeforeCount_],
                        Renderer{.type = RendererType::Replace, .isInRange = true});
                }
            }
            return true;
        }

        /// @return false if a range is out of bounds, nothing is erased from there on.
        bool erasures(auto& parent, auto const& ranges)
        {
            auto valueRangeHolder = CommonHoldToken<RangeT>{};
            auto* valueRange = getValueRange(valueRangeHolder);
            if (valueRange == nullptr)
                return true;

            for (auto const& eraseRange : reverse_view{ranges})
            {
                // An empty range, [low, low - 1], erases nothing.
                if (eraseRange.low() < 0 || eraseRange.high() < eraseRange.low() - 1 ||
                    eraseRange.high() >= renderedRowCount(parent))
                    return false;
                parent->erase(
                    begin(*parent) + eraseRange.low() + renderedBeforeCount_,
                    begin(*parent) + eraseRange.high() + 1 + renderedBeforeCount_);
            }
            return true;
        }

        /// @return false if a row is out of bounds, nothing is moved from there on.
        bool moves(auto& parent, auto const& trackedMoves)
        {
            for (auto const& [from, to] : trackedMoves)
            {
                const auto rowCount = renderedRowCount(parent);
                if (from < 0 || to < 0 || from >= rowCount || to >= rowCount)
                    return false;
                parent->moveChild(
                    static_cast<std::size_t>(from) + renderedBeforeCount_,
                    static_cast<std::size_t>(to) + renderedBeforeCount_);
            }
            return true;
        }

        bool updateChildren(bool initial) override
        {
            // The events of a moved container also belong to the one it was moved to, which can live longer.
            auto parent = weakMaterialized_.lock();
            if (!parent || attachedTo_.expired())
                return InvalidateRange;

            auto valueRangeHolder = CommonHoldToken<RangeT>{};
            auto* valueRange = getValueRange(valueRangeHolder);
            if (!valueRange)
                return InvalidateRange;

            if (ownContext().isErasing())
            {
                // A destructor of an erased row updates the page, the rows can not be read yet. Elements of erased and of
                // replaced rows leave, because what they show can be gone.
                const bool clear = initial || ownContext().isFullRangeUpdate();
                const auto modified = ownContext().takeModificationsAfterErase();
                const auto erased = ownContext().takeTrackedRanges();
                if (clear || !erasures(parent, erased) || !erasures(parent, modified))
                    parent->clearChildren();
                else if (modified.empty())
                    ownContext().reset();
                return KeepRange;
            }

            // Regenerate all elements if necessary:
            if (fullRangeUpdate(parent, initial))
                return KeepRange;

            bool inBounds = true;
            // Before the ranges, because taking those resets the context.
            const auto trackedMoves = ownContext().takeMoves();
            const auto modificationsAfterErase = ownContext().takeModificationsAfterErase();
            const auto operationType = ownContext().operationType();
            const auto ranges = ownContext().takeTrackedRanges();
            switch (operationType)
            {
                case RangeOperationType::Insert:
                    inBounds = insertions(parent, ranges);
                    break;
                case RangeOperationType::Modify:
                    inBounds = modifications(parent, ranges);
                    break;
                case RangeOperationType::Erase:
                    inBounds = erasures(parent, ranges) && modifications(parent, modificationsAfterErase);
                    break;
                case RangeOperationType::Move:
                    inBounds = moves(parent, trackedMoves);
                    break;
                default:
                    break;
            }
            // Tracked ranges that do not fit the rows or the children would corrupt memory when replayed. Rendering the
            // whole range anew is slower, but correct.
            if (!inBounds)
                fullRangeUpdate(parent, true);

            // The event of another element with the same renderer would render the changes again.
            ownContext().reset();
            return KeepRange;
        }

        void operator()(auto& materialized)
        {
            assertNotShownTwice(weakMaterialized_, materialized);
            weakMaterialized_ = materialized;
            this->renderedContext_ = renderedContext;

            auto valueRangeHolder = CommonHoldToken<RangeT>{};
            auto* valueRange = getValueRange(valueRangeHolder);
            if (valueRange)
            {
                this->attachOwnContext(*valueRange);
                auto& context = valueRange->eventContext();
                const auto eventId = context.registerEvent(
                    Event{
                        [self = this->shared_from_this()](int) -> bool {
                            const RenderedContextScope scope{self->renderedContext_};
                            return self->updateChildren(false);
                        },
                        [this /* fine because other function holds this */]() {
                            return !weakMaterialized_.expired();
                        },
                    });
                valueRange->attachEvent(eventId);
                this->ownContext().eventId(eventId);
                materialized->addChildrenEvent(context, eventId);
                updateChildren(true);
            }
        }
    };

    template <typename RangeT, typename GeneratorT>
    class RangeRenderer<RangeT, GeneratorT, false>
        : public BasicObservedRenderer<RangeT, GeneratorT>
        , public std::enable_shared_from_this<RangeRenderer<RangeT, GeneratorT, false>>
    {
      public:
        using BasicObservedRenderer<RangeT, GeneratorT>::BasicObservedRenderer;
        using BasicObservedRenderer<RangeT, GeneratorT>::weakMaterialized_;
        using BasicObservedRenderer<RangeT, GeneratorT>::elementRenderer_;
        using BasicObservedRenderer<RangeT, GeneratorT>::fullRangeUpdate;
        using BasicObservedRenderer<RangeT, GeneratorT>::getValueRange;
        using BasicObservedRenderer<RangeT, GeneratorT>::attachedTo_;

        bool updateChildren(bool) override
        {
            // The events of a moved container also belong to the one it was moved to, which can live longer.
            auto parent = weakMaterialized_.lock();
            if (!parent || attachedTo_.expired())
                return InvalidateRange;

            // The rows can not be read yet, a destructor of one of them updates the page.
            if (this->ownContext().isErasing())
                parent->clearChildren();
            else
                fullRangeUpdate(parent, true /* force always */);
            return KeepRange;
        }

        void operator()(auto& materialized)
        {
            assertNotShownTwice(weakMaterialized_, materialized);
            weakMaterialized_ = materialized;
            this->renderedContext_ = renderedContext;
            auto valueRangeHolder = CommonHoldToken<RangeT>{};
            auto* valueRange = getValueRange(valueRangeHolder);
            if (valueRange)
            {
                this->attachOwnContext(*valueRange);
                auto& context = valueRange->eventContext();
                const auto eventId = context.registerEvent(
                    Event{
                        [self = this->shared_from_this()](int) -> bool {
                            const RenderedContextScope scope{self->renderedContext_};
                            return self->updateChildren(true);
                        },
                        [this /* fine because other function holds this */]() {
                            return !weakMaterialized_.expired();
                        },
                    });
                valueRange->attachEvent(eventId);
                this->ownContext().eventId(eventId);
                materialized->addChildrenEvent(context, eventId);
                updateChildren(true);
            }
        }
    };

    template <typename RangeLike, typename GeneratorT, typename... ObservedT>
    class UnoptimizedRangeRenderer
        : public std::enable_shared_from_this<UnoptimizedRangeRenderer<RangeLike, GeneratorT, ObservedT...>>
    {
      public:
        using RendererVector =
            std::vector<std::function<std::shared_ptr<Dom::Element>(Dom::Element&, Renderer const&)>>;

        template <typename Generator = GeneratorT>
        UnoptimizedRangeRenderer(
            UnoptimizedRange<RangeLike, ObservedT...>&& unoptimizedRange,
            Generator&& elementRenderer)
            : unoptimizedRange_{std::move(unoptimizedRange)}
            , elementRenderer_{std::forward<Generator>(elementRenderer)}
        {}

        bool updateChildren(bool)
        {
            auto materialized = weakMaterialized_.lock();
            if (!materialized)
                return InvalidateRange;

            // Held until the new children are rendered.
            const auto stabilized = materialized->clearChildren();
            const auto renderer = Renderer{.type = RendererType::Append, .isInRange = true};
            materialized->appendElements(unoptimizedRange_.before(), renderer);

            long long counter = 0;
            for (auto&& element : unoptimizedRange_)
            {
                elementRenderer_(counter++, ContainerWrapUtility::unwrapReferenceWrapper(element))(
                    *materialized, renderer);
            }

            materialized->appendElements(unoptimizedRange_.after(), renderer);

            return KeepRange;
        }

        void operator()(auto& materialized)
        {
            assertNotShownTwice(weakMaterialized_, materialized);
            weakMaterialized_ = materialized;
            this->renderedContext_ = renderedContext;
            const auto registerIn = [&](EventContext& context) {
                const auto eventId = context.registerEvent(
                    Event{
                        [self = this->shared_from_this()](int) -> bool {
                            const RenderedContextScope scope{self->renderedContext_};
                            return self->updateChildren(true);
                        },
                        [this]() {
                            return !weakMaterialized_.expired();
                        },
                    });
                materialized->addChildrenEvent(context, eventId);
                return eventId;
            };
            // Without observed values the event never runs, but it keeps the container as long as the element.
            if constexpr (sizeof...(ObservedT) == 0)
                registerIn(globalEventContext);
            else
                unoptimizedRange_.underlying().attachEventInEachContext(registerIn);
            updateChildren(true);
        }

      protected:
        UnoptimizedRange<RangeLike, ObservedT...> unoptimizedRange_;
        GeneratorT elementRenderer_;
        std::weak_ptr<Nui::Dom::Element> weakMaterialized_;
        RenderedContext renderedContext_{};
    };
}