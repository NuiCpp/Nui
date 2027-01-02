#include "rpc_message.hpp"

#include <fmt/format.h>

#include <exception>
#include <string>
#include <string_view>

namespace Nui::Detail
{
    std::string bindScript(std::string const& name)
    {
        return fmt::format(
            R"(
                (() => {{
                    const name = "{}";
                    const id = "{}";
                    // Random start, so that late answers for a previous document do not find a function of this one.
                    globalThis.nui_rpc = (globalThis.nui_rpc || {{
                        frontend: {{}}, backend: {{}}, tempId: Math.floor(Math.random() * 2 ** 31), initialized: false
                    }});
                    globalThis.nui_rpc.engine = globalThis.nui_rpc.engine || "native";
                    globalThis.nui_rpc.backend[name] = (...args) => {{
                        globalThis.__webview__.post(JSON.stringify({{
                            type: "rpc",
                            name: name,
                            id: id,
                            args: [...args]
                        }}));
                    }};
                }})();
            )",
            name,
            name);
    }
    //---------------------------------------------------------------------------------------------------------------------
    std::string unbindScript(std::string const& name)
    {
        return fmt::format(
            R"(
                (() => {{
                    const name = "{}";
                    delete globalThis.nui_rpc.backend[name];
                }})();
            )",
            name);
    }
    //---------------------------------------------------------------------------------------------------------------------
    std::string callFrontendScript(std::string const& name, std::string const& jsonArgument)
    {
        // Runs for every call of a frontend function, appending is faster than a format call here.
        using namespace std::string_view_literals;
        constexpr auto head = R"(
            (function() {
                if (globalThis.nui_rpc.frontend.hasOwnProperty(")"sv;
        constexpr auto call = R"(")) {
                    globalThis.nui_rpc.frontend[")"sv;
        constexpr auto argument = R"("]()"sv;
        constexpr auto missing = R"();
                    return;
                }

                globalThis.nui_rpc.errors = globalThis.nui_rpc.errors || [];
                globalThis.nui_rpc.errors.push("Function )"sv;
        constexpr auto tail = R"( does not exist.");
                if (globalThis.nui_rpc.errors.length > 100) {
                    globalThis.nui_rpc.errors.shift();
                }
            })();
        )"sv;
        const auto json = jsonArgument.empty() ? "undefined"sv : std::string_view{jsonArgument};

        std::string script;
        script.reserve(
            head.size() + call.size() + argument.size() + missing.size() + tail.size() + 3 * name.size() + json.size());
        script.append(head).append(name).append(call).append(name).append(argument).append(json);
        script.append(missing).append(name).append(tail);
        return script;
    }
    //---------------------------------------------------------------------------------------------------------------------
    void dispatchRpcMessage(std::string_view message, RpcMessageHandlers const& handlers)
    {
        try
        {
            const auto object = nlohmann::json::parse(message);
            const auto type = object.find("type");
            if (type != object.end() && type->is_string() && type->get<std::string>() == "rpc_alive")
            {
                if (handlers.onRpcAlive)
                    handlers.onRpcAlive();
                return;
            }

            if (!object.contains("id"))
                return handlers.onRpcError("Message does not contain a callback id!");

            const auto id = object["id"].get<std::string>();
            const auto callback = handlers.findCallback(id);
            if (!callback)
                return handlers.onRpcError("Callback with id " + id + " does not exist!");

            if (!object.contains("args"))
                callback(nlohmann::json{});
            else
                callback(object["args"]);
        }
        catch (std::exception const& exception)
        {
            handlers.onRpcError(
                fmt::format(
                    "Exception in webview message handler for message: {}\nException: {}", message, exception.what()));
        }
    }
}
