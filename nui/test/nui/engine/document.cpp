#include "document.hpp"

#include "function.hpp"
#include "value.hpp"
#include "object.hpp"
#include "array.hpp"
#include "global_object.hpp"

#include <iostream>
#include <algorithm>

namespace Nui::Tests::Engine
{
    namespace
    {
        // inefficient but simple
        void cleanUndefinedDom(Nui::val v)
        {
            if (!v.isNull() && !v.isUndefined() && v.hasOwnProperty("children"))
            {
                auto& children = v["children"].template as<Array&>();
                auto& nodes = v["childNodes"].template as<Array&>();
                nodes.clearUndefinedAndNull();
                children.clearUndefinedAndNull();
                for (auto& child : children)
                    cleanUndefinedDom(Nui::val{child});
            }
        }

        Nui::val createBasicElement(Nui::val tag)
        {
            auto elem = Nui::val::object();
            elem.set("replaceWith", Function{[self = elem](Nui::val value) mutable -> Nui::val {
                         bool replacedInParent = false;
                         if (value.hasOwnProperty("parentNode"))
                         {
                             auto otherParent = value["parentNode"];
                             if (!otherParent.isUndefined() && !otherParent.isNull())
                                 otherParent.call<void>("removeChild", value);
                         }
                         if (self.hasOwnProperty("parentNode"))
                         {
                             auto parent = self["parentNode"];
                             if (!parent.isUndefined() && !parent.isNull() &&
                                 parent.hasOwnProperty("children"))
                             {
                                 auto replaceIn = [&](Array& container) {
                                     auto it = std::find(
                                         container.begin(), container.end(), self.handle());
                                     if (it != container.end())
                                     {
                                         const auto pos = std::distance(container.begin(), it);
                                         container.erase(it);
                                         container.insert(
                                             container.begin() + pos, value.handle());
                                         replacedInParent = true;
                                     }
                                 };
                                 replaceIn(parent["children"].template as<Array&>());
                                 replaceIn(parent["childNodes"].template as<Array&>());
                                 if (replacedInParent)
                                     value.set("parentNode", parent);
                             }
                         }
                         // Fallback for elements without a real parent in the mock DOM
                         // (e.g. document.body during initial setBody): redirect self's
                         // shared ReferenceType to value's underlying allValues entry so
                         // any global lookups (Nui::val::global("document")["body"]) see
                         // the replacement.
                         if (!replacedInParent)
                         {
                             // If self is currently document.body, also rebind that
                             // slot to value's shared_ptr. Otherwise a chain of body
                             // replaces (multiple render() calls in the same test)
                             // leaves document.body following a stale shared_ptr
                             // whose ReferenceType was redirected by an earlier
                             // replace but never updated again.
                             const bool isDocumentBody = globalObject.has("document") && [&] {
                                 auto doc = Nui::val::global("document");
                                 return doc.hasOwnProperty("body") &&
                                     *doc["body"].handle() == *self.handle();
                             }();
                             *self.handle() = *value.handle();
                             if (isDocumentBody)
                                 Nui::val::global("document").set("body", value);
                         }
                         return self;
                     }});
            elem.set("remove", Function{[self = elem]() -> Nui::val {
                         allValues[*self.handle()] = nullptr;
                         if (!globalObject.has("document"))
                             return Nui::val::undefined();
                         if (Nui::val::global("document").hasOwnProperty("body"))
                             cleanUndefinedDom(Nui::val::global("document")["body"]);
                         return Nui::val::undefined();
                     }});
            elem.set("before", Function{[self = elem](Nui::val value) -> Nui::val {
                         if (self.hasOwnProperty("parentNode") && !self["parentNode"].isNull())
                             self["parentNode"].call<Nui::val>("insertBefore", value, self);
                         return Nui::val::undefined();
                     }});
            elem.set("nodeValue", Nui::val::null());
            elem.set("namespaceURI", Nui::val::null());
            elem.set("childNodes", Nui::val::array());
            elem.set("children", Nui::val::array());
            elem.set("tagName", tag.template as<std::string>());
            elem.set("nodeType", int{-1});
            return elem;
        }

        Nui::val createElement(Nui::val tag)
        {
            auto elem = createBasicElement(tag);
            elem.set("nodeType", int{1});
            elem.set(
                "appendChild",
                Function{
                    [self = elem](Nui::val value) -> Nui::val {
                        if (value.hasOwnProperty("parentNode"))
                            value["parentNode"].call<void>("removeChild", value);
                        value.set("parentNode", self);
                        self["childNodes"].template as<Array&>().push_back(value.handle());
                        return self["children"].template as<Array&>().push_back(value.handle());
                    },
                });
            elem.set(
                "setAttribute",
                Function{
                    [self = elem](Nui::val name, Nui::val value) -> Nui::val {
                        if (!self.template as<Object&>().has("attributes"))
                            self.set("attributes", createValue(Object{}));

                        self["attributes"].set(name.template as<std::string>(), *value.handle());

                        return Nui::val::undefined();
                    },
                });
            elem.set(
                "removeAttribute",
                Function{
                    [self = elem](Nui::val name) -> Nui::val {
                        if (!self.template as<Object&>().has("attributes"))
                            return Nui::val::undefined();

                        self["attributes"].delete_(name.template as<std::string>());

                        return Nui::val::undefined();
                    },
                });
            elem.set(
                "removeChild",
                Function{
                    [self = elem](Nui::val value) -> Nui::val {
                        auto eraseIt = [&](auto& container) {
                            auto it = std::find(container.begin(), container.end(), value.handle());
                            if (it != container.end())
                                container.erase(it);
                        };
                        eraseIt(self["children"].template as<Array&>());
                        eraseIt(self["childNodes"].template as<Array&>());
                        return Nui::val::undefined();
                    },
                });
            elem.set(
                "insertBefore",
                Function{
                    [self = elem](Nui::val value, Nui::val referenceNode) -> Nui::val {
                        if (referenceNode.isNull())
                            return self.call<Nui::val>("appendChild", value);

                        if (value.hasOwnProperty("parentNode"))
                            value["parentNode"].call<void>("removeChild", value);

                        value.set("parentNode", self);
                        auto const insertInto = [&](Array& container) {
                            auto it = std::find(container.begin(), container.end(), referenceNode.handle());
                            if (it != container.end())
                                container.insert(it, value.handle());
                        };
                        insertInto(self["children"].template as<Array&>());
                        insertInto(self["childNodes"].template as<Array&>());
                        return Nui::val::undefined();
                    },
                });
            elem.set("replaceChildren", Function{[self = elem]() -> Nui::val {
                         auto& nodes = self["childNodes"].template as<Array&>();
                         for (auto const& node : nodes)
                             allValues[*node] = nullptr;
                         nodes.clearUndefinedAndNull();
                         self["children"].template as<Array&>().clearUndefinedAndNull();
                         return Nui::val::undefined();
                     }});
            return elem;
        }

        Nui::val createElementNs(Nui::val ns, Nui::val tag)
        {
            auto elem = createElement(tag);
            elem.set("namespaceURI", ns);
            return elem;
        }

        Nui::val createTextNode(Nui::val text)
        {
            auto elem = createBasicElement(Nui::val{std::string{}});
            elem.set("nodeType", int{3});
            elem.set("nodeValue", text);
            elem.set("appendChild", Function{[self = elem](Nui::val value) -> Nui::val {
                         value.set("parentNode", self);
                         return self["childNodes"].template as<Array&>().push_back(value.handle());
                     }});
            return elem;
        }

        Nui::val createComment(Nui::val text)
        {
            auto elem = createBasicElement(Nui::val{std::string{}});
            elem.set("nodeType", int{8});
            elem.set("nodeValue", text);
            return elem;
        }
    }

    Document::Document()
    {
        globalObject.emplace("document", Object{});
        Nui::val::global("document").set("createElement", createElement);
        Nui::val::global("document").set("createElementNS", createElementNs);
        Nui::val::global("document").set("createTextNode", createTextNode);
        Nui::val::global("document").set("createComment", createComment);
        Nui::val::global("document").set("body", createElement("body"));
    }

    Nui::val Document::document()
    {
        return Nui::val::global("document");
    }
}