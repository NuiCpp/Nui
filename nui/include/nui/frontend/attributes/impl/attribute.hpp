#pragma once

#include <nui/frontend/dom/element_fwd.hpp>
#include <nui/event_system/event_context.hpp>

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <variant>

namespace Nui
{
    class Attribute
    {
      public:
        struct RegularAttribute
        {
            std::function<void(Dom::ChildlessElement&)> setter;
        };
        struct StringDataAttribute
        {
            std::string data;
        };

        /// Registers the event that updates the attribute and returns the function that removes it again. The returned
        /// function is empty if there is no event.
        using CreateEventFunction =
            std::function<std::function<void()>(std::weak_ptr<Dom::ChildlessElement>&& element)>;

        Attribute() = default;
        explicit Attribute(std::function<void(Dom::ChildlessElement&)> setter, CreateEventFunction createEvent = {})
            : attributeImpl_{RegularAttribute{.setter = std::move(setter)}}
            , createEvent_{std::move(createEvent)}
        {}
        Attribute(std::string data, CreateEventFunction createEvent)
            : attributeImpl_{StringDataAttribute{
                  .data = std::move(data),
              }}
            , createEvent_{std::move(createEvent)}
        {}
        Attribute(std::string_view data, CreateEventFunction createEvent)
            : attributeImpl_{StringDataAttribute{
                  .data = std::string{data},
              }}
            , createEvent_{std::move(createEvent)}
        {}

        Attribute(Attribute const&) = default;
        Attribute(Attribute&&) = default;
        Attribute& operator=(Attribute const&) = default;
        Attribute& operator=(Attribute&&) = default;
        ~Attribute() = default;

        void setOn(Dom::ChildlessElement& element) const;
        std::function<void()> createEvent(std::weak_ptr<Dom::ChildlessElement>&& element) const;

        std::string stringData() const;

        bool isRegular() const;
        bool isStringData() const;
        bool defer() const;
        void defer(bool doDefer) &;
        Attribute&& defer(bool doDefer) &&
        {
            defer(doDefer);
            return std::move(*this);
        }

      private:
        std::variant<std::monostate, RegularAttribute, StringDataAttribute> attributeImpl_{};
        CreateEventFunction createEvent_{};
        bool defer_{false};
    };

    inline Attribute&& operator!(Attribute&& attribute)
    {
        attribute.defer(!attribute.defer());
        return std::move(attribute);
    }
}
