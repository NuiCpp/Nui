---
name: nui-cpp
description: >
  Expert guidance for writing frontend code using NuiCpp -- a C++ WebAssembly (WASM) frontend
  library compiled via Emscripten. Conceptually similar to JSX but expressed entirely in C++.
  Use this skill whenever the user asks to build UI components, pages, or applications using
  NuiCpp, Nui, or "C++ frontend/WASM UI". Also trigger when the user mentions Nui::Observed,
  Nui::range, ElementRenderer, Nui::Elements, Nui::Attributes, StateTransformer, ChangePolicy,
  ValWrapper, convertToVal, convertFromVal, or any other Nui:: namespace identifiers. Trigger
  even for partial tasks like "add a button to my Nui component", "how do I handle events in
  Nui", or "write a function component". This skill covers element syntax, reactive state,
  range rendering, class components (functor + pimpl), function components, StateTransformer,
  nil/fragment, WebAPI event wrappers, val conversion, JS interop via emscripten::val, and
  reactive side-effects via listen/smartListen/ListenRemover.
---

# NuiCpp Frontend Skill

NuiCpp is a C++ WASM frontend library (Emscripten). Think of it as JSX-in-C++: you build
DOM trees using a C++ DSEL (domain-specific embedded language). Always apply the patterns
below precisely -- the syntax is strict and deviations cause compile errors.

---

## Element Syntax

```cpp
div{
    class_ = "my-class",
    id = "my-id",
    onClick = [](Nui::val event) { std::cout << "clicked\n"; },
    "change"_event = [](Nui::val event) { /* custom event */ },
    "data-foo"_attr = "bar",          // custom data attributes
    "value"_prop = "something",       // DOM properties
}(
    /* children - parentheses are NEVER omitted */
    span{}("child text"),
    text{"plain text content"}()      // use text{} for mixed text+children
)
```

**Key rules:**
- Children go inside `()` after the `{}` attribute block. Always include `()` even if empty.
- Mix text with other children using `text{"..."}()`, not raw string literals alongside elements.
- An `Observed` is not a child either: next to other children write `text{myObserved}()`. Only as the
  single child can it be passed directly, as in `div{}(myObserved)`.
- Supported named event wrappers: `Nui::WebApi::MouseEvent`, `Nui::WebApi::Event`,
  `Nui::WebApi::KeyboardEvent`, `Nui::WebApi::DragEvent`.
- `onClick = ...` sets the `onclick` property of the element, so there is one such handler per element.
  `"click"_event = ...` uses `addEventListener`.

---

## Reactive State -- `Nui::Observed`

```cpp
#include <nui/event_system/observed_value.hpp>

Nui::Observed<std::string> label{"Hello"};
Nui::Observed<std::vector<std::string>> items;
```

### Mutation semantics

| Intent | Syntax | Effect |
|---|---|---|
| Mutate + track change | `items.push_back("x")` | Queues UI update |
| Change one element | `items[0] = "x"` | Queues an update of that row |
| Reorder | `items.swap(1, 4)`, `items.move(5, 0)` | Queues moving the rendered rows, they are not rendered again |
| Add or subtract | `count += 2`, `count -= 1`, `++count` | Queues UI update |
| Assign only if different | `count.assignChecked(5)` | Queues UI update if the value changed |
| Mutate silently | `items.value().push_back("x")` | No UI update |
| Full invalidation, no sync | `items.modify()` | Queues full range redraw |
| Full invalidation + sync | `items.modifyNow()` | Queues full range redraw AND calls `executeActiveEventsImmediately()` |

Use `.modify()` when changing 50% or more of a vector's elements. Use `.modifyNow()` only when you
specifically need the re-render to happen *right here*. Otherwise prefer `.modify()` and let the
caller batch.

Both return a proxy that commits when it is destroyed, so changes can be made through it:
```cpp
items.modify()->push_back("x");   // one statement

{
    auto proxy = items.modify();  // several changes, committed at the end of the scope
    proxy->clear();
    proxy->push_back("y");
}
```

After silent changes through `.value()` call `.modify()`. Later tracked changes only render the rows
they touch, so the silent ones can stay invisible.

To read elements use `items.value()[0]`. On a non-const `Observed` container, `*items[0]`,
`items[0].get()` and `items.front()->member` mark the row as changed, even when they only read.

`Observed<std::map>` and `Observed<std::unordered_map>` have no container functions of their own. Change
them with `.modify()`, for example `map.modify()->emplace("a", 1)`. `Nui::ObservedMap` has them, see "Maps" under "Range Rendering".

### Flushing updates

Changes are **queued**, not applied immediately.
- **Inside event handlers** set on elements (`onClick = ...`, `"change"_event = ...`) -- flushed
  automatically at handler end. A part of the page with its own event context says which contexts are updated, see
  "Parts with their own event context".
- **Everywhere else** (timers, RPC and fetch callbacks, functions passed to JS with `Nui::bind`,
  `smartListen` callbacks) -- call manually:
  ```cpp
  Nui::globalEventContext.executeActiveEventsImmediately();   // sync() is a shorter alias
  ```

A container can also update the page **earlier**. When different kinds of changes are mixed, for example
`rows[0] = x; rows.push_back(y);`, the first one can be applied before the second is made. When that
happens is undefined, so do not rely on it, nor on the changes waiting for each other. Such an update can
remove elements and destroy the components they own, so do not pass a change something that only the
current page content keeps alive.

### Lifetime and ownership

An `Observed` cannot be copied. Elements, attributes, ranges and listeners refer to the object they were
made for, so it has to outlive them.

**Do not move an `Observed` that is already in use.** Only the contained value is moved. Elements and
listeners stay with the old object and do not follow the new one. When the owner has to change, use
`std::shared_ptr<Nui::Observed<T>>` and pass that:

```cpp
auto shared = std::make_shared<Nui::Observed<std::string>>("hello");

div{class_ = shared}(text{shared}());
div{}(Nui::observe(shared), [](std::string const& value) -> Nui::ElementRenderer {
    return span{}(value);
});
```

Elements only hold it weakly, so something else has to keep the `shared_ptr`. `div{}(shared)` does not
compile, use `text{shared}()` or `Nui::observe(shared)`.

### Setter sync policy

Who updates depends on the event context of the values that a setter changes.

**Values in the global context (the normal case): the caller updates.** Setters (`void Foo::bar(T value)`) must
NOT call `Nui::globalEventContext.executeActiveEventsImmediately()` themselves, and must NOT use
`.modifyNow()` just to force a sync. Assign the `Observed` (or call `.modify()` if you need a
full-range invalidation) and return. This lets callers batch several setters and pay the
re-render cost once at the end, instead of per-field.

**Values in a context of the component: the component updates.** Callers do not know that context, and an update of
the global one does not include it. Keep the values private, and end every public function that changes them with an
update of that context. Offer one function for what changes together, so that it is paid once:
```cpp
void setTitle(std::string title) {
    title_ = std::move(title);
    context_.sync();
}
void open(Options options) {   // dialog.open({.title = "Delete?", .text = name});
    title_ = std::move(options.title);
    text_ = std::move(options.text);
    isOpen_ = true;
    context_.sync();           // once for all three
}
```

### Parts with their own event context

A component can have its own `Nui::EventContext`. Updates of the page then do not touch it, and its own updates do
not touch the page. Use it where that matters, for example for a large list whose mixed changes update early, or for
a dialog. Everything else stays in the global context.

```cpp
#include <nui/frontend/utility/with_event_context.hpp>

struct Dialog::Implementation {
    Nui::EventContext context{};                           // first, the values refer to it
    Nui::Observed<bool> isOpen{context, false};            // every kind of Observed takes the context first
    Nui::Observed<std::vector<std::string>> files{context};
};

Nui::ElementRenderer Dialog::operator()() {
    return Nui::withEventContext({impl_->context, Nui::globalEventContext}, div{}(
        Nui::observe(impl_->isOpen),
        [impl = impl_.get()](bool isOpen) -> Nui::ElementRenderer { /* ... */ }));
}
```

- **Event handlers in the part update exactly the contexts that are given, in their order.** This includes handlers of
  components that are used inside of it. The context of the part comes first.
- **Give the `globalEventContext` as well when a handler can change values of the page.** That is the case for every
  component that calls functions of its user, such as `onConfirm`. Without it the change is shown late, whenever
  something else updates the page, and nothing reports that.
- Give only the context of the part, `Nui::withEventContext(impl_->context, content)`, when its handlers change nothing
  else and clicks in it must not show other waiting changes of the page.
- A component does not know other contexts of its user. A function of the user that changes values of another part
  updates that context itself.
- The part can show its own values and global ones. Values of a third context are an error, debug builds report most
  of them. Pass them as plain values instead.
- A value that decides whether the part is shown, such as `isOpen`, belongs into the context of the part. Otherwise a
  handler inside can only close it when it also updates the page.
- **Content can be rendered once more after it should be gone**, when a value of another context decides that, because
  the contexts are updated one after the other. Inside of `Nui::observe(selected)` use the value that the renderer was
  called with, and do not read `selected` again:
  ```cpp
  // selected belongs to the page, status to the part. A click sets selected to nullptr.
  Nui::observe(selected), [this](std::shared_ptr<Item> const& item) -> Nui::ElementRenderer {
      if (!item)
          return Nui::nil();
      return Nui::withEventContext({context, Nui::globalEventContext}, div{}(
          Nui::observe(status), [item](std::string const& text) -> Nui::ElementRenderer {
              return span{}(item->name + text);   // not selected.value()->name, which can be null here
          }));
  }
  ```
- Parts can contain other parts. The contexts of the innermost one replace those of the outer one.
- Content that a component takes from its caller belongs to the caller. Wrap it with the context of the caller,
  `Nui::withEventContext(Nui::globalEventContext, content)` for the page.
- The content of `Nui::BodyPortal`, `Nui::Delocalized` and standalone elements belongs to the global context, also
  when they are made inside of a part. Wrap it where it is made. A `Nui::StableElement` belongs to the part that
  rendered it first.
- The `EventContext` has to outlive its `Observed` values and must not be moved, so keep it in the implementation of
  a component, not in a class that is moved.
- The same holds for rows: the page can update an element once more after its row was erased from a list of the part.
  Let renderers of rows capture what they use by value or by `std::shared_ptr`.

---

## Listening to Observed Changes -- `listen` / `smartListen`

```cpp
#include <nui/event_system/listen.hpp>
```

Use `listen` / `smartListen` to run **imperative side-effects** whenever an `Observed` value
changes (logging, fetching, cascading state updates, etc.). This is separate from the
declarative UI bindings in the section below.

### `listen` -- raw event registration

Returns an `EventRegistry::EventIdType`. You are responsible for removing the event manually.

```cpp
// Basic: callback receives the new value by const-ref
Nui::listen(myObserved, [](std::string const& newValue) {
    Nui::WebApi::Console::log("changed to: " + newValue);
});

// Early-out: return false to automatically deregister after first fire
Nui::listen(myObserved, [](int val) -> bool {
    if (val == 42) return false;  // unregistered after this call
    return true;                  // keep listening
});

// Removing it manually:
auto const id = Nui::listen(myObserved, [](std::string const&) { /* ... */ });
myObserved.detachEvent(id);
myObserved.eventContext().removeEvent(id);

// shared_ptr overload: does not keep the Observed alive, and does nothing once it is destroyed
auto sharedObs = std::make_shared<Nui::Observed<int>>(0);
Nui::listen(sharedObs, [](int val) { /* ... */ });
```

**Warning:** Do **not** mutate any `Observed` from inside a `listen` callback. It can recurse endlessly,
stop other updates for good, or use freed memory. Use `smartListen` instead.

---

### `smartListen` -- RAII + safe side-effects

Returns a `ListenRemover` that **automatically deregisters** the listener on destruction.
The callback is delayed until after all currently-active events have finished, so it is safe
to mutate other `Observed` values inside the callback. It receives a copy of the value, and runs once per
update, not once per assignment.

```cpp
// Must store the remover -- discarding it immediately removes the listener!
auto remover = Nui::smartListen(myObserved, [&otherObs](std::string const& newValue) {
    // Safe to modify other Observed values here:
    otherObs = "derived: " + newValue;
    // Always needed here: the callback runs after the update that caused it, also in event handlers.
    Nui::globalEventContext.executeActiveEventsImmediately();
});
```

**What the callback may change:** other `Observed` values, and also the plain value it listens to, as long
as it stops at some point. It must **not** change the *container* it listens to. Inserting or erasing can
apply earlier changes first, which calls the callback before the insertion or erasure is done. Changing the
same container there invalidates the position that the caller is still using.

Returning `false` has no effect in `smartListen`, only `listen` deregisters that way.

`ListenRemover` is **move-only** (no copy). Store it as a member in the component that owns
the side-effect, declared **after** the `Observed`, which has to outlive it:

```cpp
struct MyWidget::Implementation {
    Nui::Observed<std::string> query{};
    Nui::Observed<std::vector<std::string>> results{};
    Nui::ListenRemover<Nui::Observed<std::string>> queryListener;

    Implementation()
        : queryListener{Nui::smartListen(query, [this](std::string const& q) {
              // Kick off a fetch, update results, etc.
              results.assign({});
              Nui::globalEventContext.executeActiveEventsImmediately();
          })}
    {}
};
```

### `smartListen` with `shared_ptr<Observed>`

When the observed value is shared and its other owners may let go of it first:

```cpp
auto sharedObs = std::make_shared<Nui::Observed<int>>(0);
Nui::ListenRemover<std::shared_ptr<Nui::Observed<int>>> remover =
    Nui::smartListen(sharedObs, [](int val) { /* ... */ });
```

The `ListenRemover` shares the ownership. It keeps the `Observed` alive until it is destroyed, moved from or
disarmed. `removeEvent()` alone does not release it.

### Manual cleanup with `ListenRemover`

```cpp
remover.removeEvent();   // detach now (also called by destructor)
remover.disarm();        // never remove it: the listener stays registered
```

### Quick reference

| API | Returns | Safe to mutate Observed? | Lifetime managed by |
|---|---|---|---|
| `Nui::listen(obs, fn)` | `EventIdType` | ❌ never | caller |
| `Nui::smartListen(obs, fn)` | `ListenRemover` (nodiscard) | ✅ delayed execution, but not the container listened to | `ListenRemover` RAII |

---

## Using Observed in the UI

### Reactive attribute
```cpp
div{
    class_ = Nui::observe(label).generate([](std::string const& txt) {
        return fmt::format("active {}", txt);
    })
}()
```

### Reactive style
```cpp
div{
    style = Nui::observe(visible).generate([](bool v) {
        return fmt::format("display: {};", v ? "flex" : "none");
    })
}()
```

### Reactive text content
```cpp
div{}(label)   // renders label's value as text, auto-updates
```

### Reactive subtree (`Nui::observe` + renderer)
Must be the **only logical child** of its parent:
```cpp
div{}(
    Nui::observe(label),
    [](std::string const& txt) -> Nui::ElementRenderer {
        return span{}(txt);
    }
)
```

### Renderers only read

Functions that render must not change **any** `Observed`, also not an unrelated one, and must not call
`executeActiveEventsImmediately()`. This applies to the functions after `Nui::range` and `Nui::observe` and
to those given to `.generate`. Breaking it shows wrong content or uses freed memory.
```cpp
div{}(
    Nui::range(items),
    [&](long long, auto const& item) -> Nui::ElementRenderer {
        // items.erase(items.begin());   // forbidden
        // count = items.size();         // forbidden, use Nui::observe(items) where the count is shown
        return button{
            onClick = [&](Nui::val) { items.clear(); }   // fine, runs later as an event handler
        }(item);
    }
)
```
Creating new `Observed` values in a renderer, for example as members of a component, is fine.

---

## Range Rendering

`Nui::range` must be the **first (and only) logical child** of its parent element,
paired immediately with its renderer lambda.

### Simple range
```cpp
div{}(
    Nui::range(items),
    [](long long /*index*/, auto const& item) -> Nui::ElementRenderer {
        return span{}(item);
    }
)
```

A named renderer is copied into the range. One that cannot be copied has to be moved in:
```cpp
auto row = [cache = std::make_unique<Cache>()](long long, auto const& item) -> Nui::ElementRenderer {
    return span{}(item);
};
div{}(Nui::range(items), std::move(row))
```

### What can be ranged over

| Argument | Reacts to |
|---|---|
| `Nui::range(observedContainer)` | Changes of the container. `std::vector`, `std::deque` and `std::string` only render changed rows, `std::list`, `std::set` and maps render all rows again |
| `Nui::range(sharedPtrToObserved)` | Same. Held weakly, so keep the `shared_ptr` alive while the range is shown |
| `Nui::range(container, observedA, ...)` | Changes of the given `Observed` values, which render all rows again. The container has to outlive the range |
| `Nui::range(container)` | Nothing. A temporary is moved into the range, anything else has to outlive it |

### Moving rows

`swap(i, j)` and `move(from, to)` of an observed `std::vector`, `std::deque` or `std::string` move the rendered
rows along, so they keep what was typed into them. Focus and scroll position are only kept where the browser has
`moveBefore`, which WebKitGTK does not. `to` is the index after the move.
```cpp
items.swap(1, 4);
items.move(5, 0);   // to the front, the others shift by one
```
The renderer is not called for moved rows. An index it got as an argument keeps its old value, as after `insert`
and `erase`, so use an id of the row in event handlers. `std::sort` and `std::swap` do not work on the rows of an
observed container. Sort with `move`, or sort in `.modify()`, which renders all rows again.

### Showing a whole new list

A list that is loaded again is a new container, and assigning it renders every row again. `Nui::updateByKey` compares
the keys of both lists and only erases, moves, inserts and changes what differs. All other rows keep their element.
```cpp
#include <nui/event_system/update_by_key.hpp>

// Rows that are plain values are compared with ==. Different ones are rendered again.
Nui::Observed<std::vector<Item>> items;
Nui::updateByKey(items, std::move(loaded), &Item::id);

// Rows with Observed members are never rendered again, they show the new values by themselves.
Nui::Observed<std::vector<std::unique_ptr<Row>>> rows;
Nui::updateByKey(
    rows,
    loaded,
    [](auto const& row) { return row->id; },     // key of a row
    &Item::id,                                   // key of a loaded item
    [](Item const& item) { return std::make_unique<Row>(item); },
    [](auto& row, Item const& item) { row->name.assignChecked(item.name); });
```
Each key should be there once. Use it only when nothing but the new list is known. For single changes use
`push_back`, `erase`, `move` and so on, they need no comparison.

### Maps

An observed map renders all rows again for every change. `Nui::ObservedMap` only renders the rows of entries that
change. It keeps the order of the page next to the map, as a list of pointers to the entries:
```cpp
#include <nui/event_system/observed_map.hpp>

struct Operation {
    std::string name;
    Nui::Observed<int> progress{0};   // by value is fine, a map never moves its entries
};
Nui::ObservedMap<std::unordered_map<std::string, Operation>> operations;

div{}(Nui::range(operations.rows()), [](long long, auto* entry) -> Nui::ElementRenderer {
    return div{}(span{}(entry->second.name), span{}(entry->second.progress));
})

operations.tryEmplace(id, "Download");   // false if the key is there already
operations.erase(id);
operations.update(id, [](auto& operation) { operation.progress = 50; });    // Observed members, renders no row
operations.modify(id, [](auto& operation) { operation.name = "Upload"; });  // anything else, renders its row again
```
- New entries are shown last. A `std::map` is shown in the order of its keys.
- The second template argument is another order, a type that is called with two entries:
  `struct ByName { bool operator()(auto const& a, auto const& b) const { return a.second.name < b.second.name; } };`.
  Entries move when `update` or `modify` changes their place. Change what the order depends on only with functions of
  the map.
- `assign` takes over a whole new map. Values are compared with `==`, and only different ones are rendered again:
  ```cpp
  Nui::ObservedMap<std::map<std::string, int>> prices;
  prices.assign(std::move(loaded));
  ```
  Values with `Observed` members need a function that takes over the new value. No row is rendered again then, so
  only what is `Observed` can change:
  ```cpp
  operations.assign(std::move(loaded), [](auto& value, auto& newValue) { value.progress = newValue.progress.value(); });
  ```
- `sortBy(order)` changes the order without rendering. The second template argument has to be a `std::function` for
  that, and the constructor needs the first order.
- `operations.value()` is the map, to read it. Keep `entry` only as long as the entry is in the map, and in event
  handlers use a copy of the key.

### Rows that contain `Observed` members

Elements refer to the `Observed` members of a row by address. If the rows are stored by value, that address
changes when a `std::vector` grows, when a row before it is erased or when rows are moved. The page then shows
the wrong values or uses freed memory. Hold such rows by `std::shared_ptr`:
```cpp
struct Row { Nui::Observed<std::string> name; };

Nui::Observed<std::vector<Row>> bad;                    // unsafe if `name` is shown
Nui::Observed<std::vector<std::shared_ptr<Row>>> good;  // safe
```

### One element per renderer

An `Nui::ElementRenderer` that contains a range can be rendered again, but not be shown twice at the same
time. Only the element rendered last is updated:
```cpp
Nui::ElementRenderer list = div{}(Nui::range(items), row);
body{}(list, list);   // wrong: the first one never updates
```
Build one renderer per place. Two separate `Nui::range(items)` over the same container are fine.

### Range with before/after siblings
Use `.before()` / `.after()` instead of placing elements outside the range:
```cpp
div{}(
    Nui::range(items)
        .before(
            div{}("Header"),
            div{}("Subheader")
        )
        .after(
            div{}("Footer")
        ),
    [](long long i, auto const& item) -> Nui::ElementRenderer {
        return div{}(std::to_string(item));
    }
)
```

---

## nil -- Rendering Nothing

`Nui::nil()` produces an `ElementRenderer` that inserts nothing into the DOM. Use it to
conditionally render nothing in places that syntactically require a child expression.

```cpp
#include <nui/frontend/elements/nil.hpp>

div{}(
    Nui::observe(showBanner),
    [](bool show) -> Nui::ElementRenderer {
        if (!show)
            return Nui::nil();
        return div{class_ = "banner"}("Hello!");
    }
)
```

---

## fragment -- Wrapper-free Multi-child Rendering

`Nui::Elements::fragment(...)` renders multiple children into a parent without adding an
enclosing DOM node, similar to React fragments.

```cpp
#include <nui/frontend/elements/fragment.hpp>

div{}(
    fragment(
        span{}("First"),
        span{}("Second"),
        span{}("Third")
    )
)
```

A fragment can also show observed values. It is rendered again on its own, in its place, and the
function can return a fragment too:

```cpp
div{}(
    span{}("User: "),
    fragment(
        observe(loggedIn),
        [&loggedIn]() -> Nui::ElementRenderer {
            if (!loggedIn.value())
                return button{}("Log in");
            return fragment(span{}("Name"), button{}("Log out"));
        }
    )
)
```

**Important limitation:** A fragment must not be a row of a range (the function of a range must not return
one) and must not be placed in `.before(...)` or `.after(...)` of a range, debug builds throw. The same goes
for `switch_`, which is a fragment. `Nui::range` cannot be used directly in a fragment either, that does not
compile. Give the fragment or the range an element of its own.

---

## WebAPI Event Wrappers

All typed event classes (MouseEvent, KeyboardEvent, etc.) extend `Nui::ValWrapper`, which
is a lightweight wrapper around a `Nui::val`. Construction is cheap -- no data is
copied; all property accessors read directly from the underlying JS object.

```cpp
#include <nui/frontend/val_wrapper.hpp>   // Nui::ValWrapper base
#include <nui/frontend/api/mouse_event.hpp>
```

### Using MouseEvent
```cpp
div{
    onClick = [](Nui::WebApi::MouseEvent event) {
        double x = event.clientX();
        double y = event.clientY();
        bool shifted = event.shiftKey();
        bool ctrl = event.ctrlKey();
        int btn = event.button();   // 0=left, 1=middle, 2=right
        // event.val() gives the raw Nui::val back if needed
    }
}()
```

### Available MouseEvent properties
`clientX/Y`, `x/y`, `screenX/Y`, `pageX/Y`, `offsetX/Y`, `movementX/Y`,
`button`, `buttons`, `altKey`, `ctrlKey`, `shiftKey`, `metaKey`, `relatedTarget`.

### Other event types
| Header | Type | Typical use |
|---|---|---|
| `nui/frontend/api/event.hpp` | `Nui::WebApi::Event` | `onChange`, `onInput`, generic |
| `nui/frontend/api/keyboard_event.hpp` | `Nui::WebApi::KeyboardEvent` | `onKeyDown/Up/Press` |
| `nui/frontend/api/drag_event.hpp` | `Nui::WebApi::DragEvent` | `onDrag`, `onDrop`, etc. |
| `nui/frontend/api/ui_event.hpp` | `Nui::WebApi::UiEvent` | base of mouse/keyboard events |

`DragEvent` extends `UiEvent`, not `MouseEvent`. It only adds `dataTransfer()`, so read coordinates and
modifier keys through `event.val()["clientX"]` and so on.

All wrappers have a `.val()` accessor returning the raw `Nui::val` for any property not
directly exposed.

Using `Nui::val` directly is always valid too, for cases where the typed wrapper isn't
available or you need a property not yet wrapped:
```cpp
onClick = [](Nui::val event) {
    auto target = event["target"];
    std::string value = target["value"].as<std::string>();
}
```

---

## `convertToVal` / `convertFromVal` -- C++ to JS Conversion

```cpp
#include <nui/frontend/utility/val_conversion.hpp>
```

These are rarely needed directly -- prefer `Nui::val` member access for JS interop -- but
they are useful when passing structured C++ data to a JS function or when receiving
structured data back.

### `convertToVal` -- C++ to JS

Handles: fundamental types, `std::string`, `std::string_view`, `std::filesystem::path`,
`std::vector`, `std::map/unordered_map<std::string, T>`, `std::pair`, `std::optional`,
`std::variant`, `std::unique_ptr`, `std::shared_ptr`, `Nui::Observed<T>`, `Nui::val`,
and any boost-described struct/class.

```cpp
// Fundamental and string types
Nui::val n = Nui::convertToVal(42);
Nui::val s = Nui::convertToVal(std::string{"hello"});

// Vector becomes a JS array
std::vector<int> nums = {1, 2, 3};
Nui::val arr = Nui::convertToVal(nums);

// Map becomes a JS object
std::map<std::string, int> m = {{"x", 1}, {"y", 2}};
Nui::val obj = Nui::convertToVal(m);

// Boost-described struct becomes a JS object with matching property names.
// The macro goes after the struct, in the same namespace.
struct MyPoint { double x; double y; };
BOOST_DESCRIBE_STRUCT(MyPoint, (), (x, y))
Nui::val pt = Nui::convertToVal(MyPoint{1.0, 2.0}); // {x: 1.0, y: 2.0}

// Pass to JS function
Nui::val::global("someJsFunction").call<void>("call",
    Nui::val::global("window"), Nui::convertToVal(pt));

// std::monostate converts to JS undefined
Nui::val undef = Nui::convertToVal(std::monostate{});
```

**64-bit integers** (`long long`, `std::int64_t`, `std::uint64_t`) become an object
`{_u64_hi, _u64_lo}`, not a JS number. That is meant for `convertFromVal` and RPC. When other JS code reads
the value, cast it to `double` or `int` first.

### `convertFromVal` -- JS to C++

Writes into an existing object by reference. Handles: fundamental types including 64-bit integers (as a
number or in the form above), `std::string`, `std::filesystem::path`, `std::vector`,
`std::unordered_map<std::string, T>`, `std::pair`, `std::optional`, `Nui::Observed<T>`, `Nui::val`, and
boost-described types. There is no overload for `std::map`, `std::variant` or smart pointers.

```cpp
Nui::val jsObj = /* ... from event or fetch response ... */;

std::string str;
Nui::convertFromVal(jsObj["name"], str);

std::vector<int> vec;
Nui::convertFromVal(jsObj["items"], vec);

// Boost-described struct: missing required members throw std::invalid_argument,
// optional members become std::nullopt if absent.
MyPoint pt;
Nui::convertFromVal(jsObj, pt);
```

### Custom ADL hooks

For types you own but cannot boost-describe, provide free functions found by ADL:
```cpp
void to_val(Nui::val& out, MyType const& t) {
    out = Nui::val::object();
    out.set("field", t.field);
}
void from_val(Nui::val const& v, MyType& t) {
    t.field = v["field"].as<decltype(t.field)>();
}
```

---

## Component Patterns

There are two component patterns. Choose based on whether the component owns private state.

| | **Class component** | **Function component** |
|---|---|---|
| Owns private `Nui::Observed` state | Yes | No |
| Keeps sub-components alive across renders | Yes | No |
| All state comes from caller | Overkill | Yes |
| Small, mostly structural/presentational | Overkill | Yes |

---

### Class Component (Functor + Pimpl)

Use when the component has its own private reactive state or owns long-lived child components.
Split into header and source; hide all heavy includes in the source.

**Header (`MyWidget.hpp`)**
```cpp
#pragma once
#include <nui/frontend/element_renderer.hpp>
#include <memory>

class MyWidget {
public:
    MyWidget();
    ~MyWidget();
    MyWidget(MyWidget const&) = delete;
    MyWidget(MyWidget&&);
    MyWidget& operator=(MyWidget const&) = delete;
    MyWidget& operator=(MyWidget&&);

    Nui::ElementRenderer operator()();

private:
    struct Implementation;
    std::unique_ptr<Implementation> impl_;
};
```

**Source (`MyWidget.cpp`)**
```cpp
#include "MyWidget.hpp"
#include <nui/frontend/elements.hpp>
#include <nui/frontend/attributes.hpp>
#include <nui/event_system/observed_value.hpp>

struct MyWidget::Implementation {
    Nui::Observed<std::string> status{"idle"};
    // Other sub-components or state here
};

MyWidget::MyWidget()
    : impl_{std::make_unique<Implementation>()}
{}
MyWidget::~MyWidget() = default;
MyWidget::MyWidget(MyWidget&&) = default;
MyWidget& MyWidget::operator=(MyWidget&&) = default;

Nui::ElementRenderer MyWidget::operator()()
{
    using namespace Nui::Elements;
    using namespace Nui::Attributes;
    using Nui::Elements::div;   // needed: conflicts with global div
    // using Nui::Elements::span;  // add if needed
    // using Nui::Elements::label; // add if needed

    return div{}(
        button{
            // Not [this]: the component can be moved, its implementation stays where it is.
            onClick = [impl = impl_.get()](Nui::val) {
                impl->status = "clicked!";
            }
        }("Click me"),
        text{impl_->status}()
    );
}
```

---

### Function Component

Use for small, stateless (or externally-stateful) components. A function component is a free
function that takes an options struct and returns a `Nui::ElementRenderer`. All reactive state
it needs is passed in by the caller. Idiomatic style: split header/source, keep heavy includes
in the source.

**Header (`MyButton.hpp`)**
```cpp
#pragma once
#include <nui/frontend/element_renderer.hpp>
#include <nui/frontend/state_transformer.hpp>
#include <nui/frontend/attributes/impl/attribute.hpp>  // Nui::Attribute
#include <nui/frontend/elements/span.hpp>
#include <functional>
#include <vector>

namespace MyComponents
{
    // Reification strategies are defined in the header: the StateTransformer needs the complete type,
    // and the code that makes the options instantiates reify.
    namespace Detail
    {
        struct LabelReify {
            using type = Nui::ElementRenderer;

            // Plain value, Observed<T> or combinator: span{}(...) accepts all of them.
            static type reify(Nui::StateTransformerBase const&, auto& state) {
                return Nui::Elements::span{}(state);
            }
        };
    }

    struct MyButtonOptions {
        // StateTransformer lets the caller pass a plain value, Observed<T>, or combinator.
        Nui::StateTransformer<Detail::LabelReify> label;
        std::vector<Nui::Attribute> attributes = {};
        std::function<void()> onClick = {};
    };

    Nui::ElementRenderer myButton(MyButtonOptions options);
}
```

**Source (`MyButton.cpp`)**
```cpp
#include "MyButton.hpp"
#include <nui/frontend/elements.hpp>
#include <nui/frontend/attributes.hpp>

namespace MyComponents
{
    Nui::ElementRenderer myButton(MyButtonOptions options)
    {
        using namespace Nui::Elements;
        using namespace Nui::Attributes;

        auto [labelElement] = options.label.reify();

        // An element takes either single attributes or one vector, not both.
        options.attributes.push_back(onClick = [cb = std::move(options.onClick)](Nui::val) {
            if (cb) cb();
        });

        return button{std::move(options.attributes)}(std::move(labelElement));
    }
}
```

**Calling a function component:**
```cpp
myButton({ .label = std::string{"Click me"} });          // plain value
myButton({ .label = myObserved });                       // Observed<T>& -- must outlive component
myButton({ .label = sharedObserved });                   // shared_ptr<Observed<T>> -- keep a copy, see below
myButton({ .label = weakObserved });                     // weak_ptr<Observed<T>>
myButton({ .label = Nui::observe(a, b).generate(...)});  // combinator
```

---

## `StateTransformer` in Depth

`#include <nui/frontend/state_transformer.hpp>`

`StateTransformer` erases the difference between a plain value, an `Observed<T>` ref, a
`shared_ptr<Observed<T>>`, a `weak_ptr<Observed<T>>`, and a combinator. It is parameterized
by one or more **reification strategies** -- each one describes how to turn the state into
one output (an attribute, a child element, a text node, etc.).

### Reification strategy shape
```cpp
struct ColorReify {
    using type = Nui::Attribute;  // or Nui::ElementRenderer, std::string, etc.

    static type reify(Nui::StateTransformerBase const&, auto& state) {
        using Nui::Attributes::style;
        auto const toStyle = [](std::string const& color) { return fmt::format("color: {};", color); };

        if constexpr (Nui::IsObserved<decltype(state)>)
            return style = Nui::observe(state).generate(toStyle);
        else if constexpr (Nui::IsObservedValueCombinatorWithGenerator<decltype(state)>)
            return style = state.regenerate(toStyle);   // applied to the output of the generator
        else
            return style = toStyle(state);              // plain value
    }
};
```

Tell the cases apart with `if constexpr`, not with a second overload for `std::string const&`. A plain value
is passed as a non-const reference, so `auto&` is the better match and the other overload is never called.
Shared and weak pointers arrive as the `Observed` they point to.

**Lifetime:** what `reify` returns refers to the `Observed` directly, also when the transformer was made from
a `shared_ptr`. The caller has to keep the `Observed` alive for as long as the element is shown.

### Calling `.reify()` -- structured bindings
```cpp
// One binding per strategy, in declaration order:
auto [styleAttr] = options.color.reify();
auto [bgAttr, inputElement] = options.value.reify(); // two strategies
```

### Assigning back (two-way binding)
```cpp
options.value.assign(newValue, Nui::ChangePolicy::Tracked);   // triggers UI update
options.value.assign(newValue, Nui::ChangePolicy::Untracked); // silent, no UI update
```
The type of `newValue` must be exactly the type of the state, it is not converted. For a combinator `assign`
does nothing.

### Reading the current value
```cpp
auto current = options.value.value<std::string>();   // throws std::bad_any_cast for another type
```

---

## DOM Element References

To get a handle to a rendered DOM element (e.g. to call `.click()` programmatically):

```cpp
#include <nui/frontend/dom/reference.hpp>

auto ref = std::make_shared<std::weak_ptr<Nui::Dom::BasicElement>>();

input{
    reference = [ref](std::weak_ptr<Nui::Dom::BasicElement> element) {
        *ref = std::move(element);
    }
}()

// Later:
if (auto el = ref->lock(); el)
    el->val().call<void>("click");
```

---

## JavaScript Interop

### Inline JS via `emscripten::val`
```cpp
#include <nui/frontend/val.hpp>
// Nui::val is a typedef for emscripten::val

auto window = Nui::val::global("window");
window.call<void>("alert", std::string{"Hello from C++"});

auto doc = Nui::val::global("document");
auto el = doc.call<Nui::val>("getElementById", std::string{"my-id"});
```

### Passing C++ callbacks to JS -- `Nui::bind`
```cpp
#include <nui/frontend/utility/functions.hpp>

Nui::val::global("window").call<void>(
    "requestAnimationFrame",
    Nui::bind([](Nui::val timestamp) {
        /* animation frame callback */
    }, std::placeholders::_1)
);
```

For larger JS needs, put the code in a separate `.js` file loaded at startup.

---

## Conditional Attributes

**`bool`** already does this: `true` sets the attribute, `false` **omits it entirely**. The same goes for an
`Nui::Observed<bool>` and for a generator that returns `bool`.

```cpp
input{
    type = "checkbox",
    disabled = locked,                                            // plain bool
}()

button{
    disabled = Nui::observe(name).generate([](std::string const& value) {
        return value.empty();
    }),
}("Save")
```

Attributes that need the words `true` and `false`, such as the `aria-*` ones, need a string, because `false`
would remove them.

**`std::optional<T>`** is for any other attribute that is only sometimes present. `std::nullopt` omits it,
an engaged optional sets it to the contained value. It also works inside an `Observed` or a generator.

```cpp
// aria-expanded present on directories, absent on leaves.
const std::optional<std::string> aria =
    isDir ? std::optional<std::string>{expanded ? "true" : "false"} : std::nullopt;

div{ "aria-expanded"_attr = aria, role = "treeitem" }(...)
```

An **empty string** omits the attribute as well.

Prefer this over two render branches when only one attribute differs.

---

## Typed Event Wrappers on Handlers

Event attributes (`onClick`, `onMouseDown`, `"click"_event`, etc.) accept a callback that takes a `Nui::val`,
one of the typed event wrappers (`Nui::WebApi::MouseEvent`, `Nui::WebApi::Event`, ...), or nothing. The typed
form works for any single-parameter callable whose argument is explicitly constructible from `Nui::val`, so
also for your own classes derived from `Nui::ValWrapper`.

```cpp
// All compile:
onClick = []()                                { /* ... */ }
onClick = [](Nui::val event)                  { /* ... */ }
onClick = [](Nui::WebApi::MouseEvent event)   { event.stopPropagation(); /* ... */ }
```

A generic lambda (`[](auto event)`) receives a plain `Nui::val`.

**Required include:** include the header for the wrapper type you use (e.g.
`<nui/frontend/api/mouse_event.hpp>`), the attribute headers do not bring it along.

---

## Styling

- **Prefer a separate CSS file** for static styles.
- **Only use inline `style =`** when the value must react to an `Observed`:
  ```cpp
  div{
      style = Nui::observe(obs).generate([](auto const& v) {
          return fmt::format("color: {};", v);
      })
  }()
  ```

---

## Key Headers Reference

```cpp
// Core reactive state
#include <nui/event_system/observed_value.hpp>             // Nui::Observed<T>
#include <nui/event_system/observed_value_combinator.hpp>  // Nui::observe(a,b).generate(...)
#include <nui/event_system/listen.hpp>                     // Nui::listen, Nui::smartListen, Nui::ListenRemover

// Elements and attributes (granular includes in headers; bulk in sources)
#include <nui/frontend/elements.hpp>                       // All HTML elements
#include <nui/frontend/elements/div.hpp>                   // Single element
#include <nui/frontend/elements/nil.hpp>                   // Nui::nil()
#include <nui/frontend/elements/fragment.hpp>              // Nui::Elements::fragment()
#include <nui/frontend/attributes.hpp>                     // All attributes
#include <nui/frontend/attributes/class.hpp>               // Single attribute

// Component building blocks
#include <nui/frontend/element_renderer.hpp>               // Nui::ElementRenderer
#include <nui/frontend/state_transformer.hpp>              // Nui::StateTransformer, Nui::ChangePolicy

// WebAPI event types
#include <nui/frontend/api/event.hpp>                      // Nui::WebApi::Event
#include <nui/frontend/api/mouse_event.hpp>                // Nui::WebApi::MouseEvent
#include <nui/frontend/api/keyboard_event.hpp>             // Nui::WebApi::KeyboardEvent
#include <nui/frontend/api/drag_event.hpp>                 // Nui::WebApi::DragEvent
#include <nui/frontend/api/timer.hpp>                      // Nui::setInterval/setTimeout, run by the backend
#include <nui/frontend/api/throttle.hpp>                   // Nui::throttle, run by the backend
#include <nui/frontend/api/fetch.hpp>                      // Nui::WebApi::fetch, done by the backend
#include <nui/frontend/api/console.hpp>                    // Nui::WebApi::Console::log/error

// Utilities
#include <nui/frontend/utility/functions.hpp>              // Nui::bind
#include <nui/frontend/utility/val_conversion.hpp>         // convertToVal / convertFromVal
#include <nui/frontend/utility/stabilize.hpp>              // Nui::stabilize: keep an element across rerenders
#include <nui/frontend/utility/delocalized.hpp>            // Nui::Delocalized: move an element between slots
#include <nui/frontend/utility/body_portal.hpp>            // Nui::BodyPortal: render into document.body
#include <nui/frontend/utility/with_event_context.hpp>     // Nui::withEventContext: a part with its own event context
#include <nui/frontend/dom/reference.hpp>                  // Nui::Dom::BasicElement
#include <nui/frontend/val.hpp>                            // Nui::val (= emscripten::val)
#include <nui/frontend/val_wrapper.hpp>                    // Nui::ValWrapper (base of event types)

// Built-in higher-level components
#include <nui/frontend/components/dialog.hpp>
#include <nui/frontend/components/select.hpp>
#include <nui/frontend/components/table.hpp>
#include <nui/frontend/components/text_input.hpp>

// SVG
#include <nui/frontend/svg.hpp>
#include <nui/frontend/svg_elements.hpp>
#include <nui/frontend/svg_attributes.hpp>
```

---

## Common Pitfalls

1. **Forgetting `()`** -- every element needs a child list, even if empty: `div{}()` not `div{}`.
2. **`long long` index in range** -- declare the index parameter as `long long`. `int` narrows it, and with `auto` its type differs between calls.
3. **Elements before/after `Nui::range`** -- not allowed; use `.before()` / `.after()`.
4. **`Nui::observe(...)` not alone** -- the observe+renderer pair must be the sole logical child.
5. **Forgetting `executeActiveEventsImmediately()`** -- in async/timer code and in `smartListen` callbacks, UI won't update without it.
6. **Global name conflicts** -- `div`, `span`, `label` clash with global names; add explicit `using Nui::Elements::div;` etc.
7. **Moving an `Observed` that is in use** -- elements and listeners stay with the old object. Use `std::shared_ptr<Observed<T>>` when the owner has to change.
8. **Dangling ref in `StateTransformer(Observed<T>&)`** -- the observed must outlive the transformer.
9. **Heavy includes in headers** -- keep `elements.hpp` / `attributes.hpp` out of component headers; put them in sources.
10. **Fragments in ranges** -- never return a fragment from the function of a range or pass one to `.before()` / `.after()`; wrap it in an element.
11. **Discarding `ListenRemover`** -- `smartListen` is marked `[[nodiscard]]`. Discarding the returned `ListenRemover` immediately removes the listener. Always store it as a member or local that outlives the subscription.
12. **Rows with `Observed` members stored by value** -- hold them by `std::shared_ptr`, otherwise growing, erasing or moving rows separates them from their elements.
13. **Showing one range renderer twice** -- only the last element updates. Build a renderer per place.
14. **Changing a container in its own `smartListen`** -- invalidates the position the caller is still using. Change something else instead.
15. **Changing an `Observed` in a renderer** -- renderers only read. Change values in event handlers.
16. **Giving a part only its own context when its handlers can change global values** -- the page shows the change late. Give `{context, Nui::globalEventContext}`, always when the component calls functions of its user.
