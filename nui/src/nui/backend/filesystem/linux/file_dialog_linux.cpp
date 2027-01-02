#include "../file_dialog_platform.hpp"
#include "portal_request.hpp"

#include <optional>
#include <utility>

namespace Nui::Detail
{
    // #####################################################################################################################
    using FileDialog::DialogResult;
    using FileDialog::DialogStatus;
    //---------------------------------------------------------------------------------------------------------------------
    DialogResult runPlatformDialog(DialogRequest const& request)
    {
        // A context of its own, so it neither needs the UI loop nor runs anything else of the application.
        auto* context = g_main_context_new();
        g_main_context_push_thread_default(context);
        std::optional<DialogResult> result;
        {
            const auto portal = PortalRequest::start(
                request,
                {},
                {
                    .onDone =
                        [&result](DialogResult outcome) {
                            result = std::move(outcome);
                        },
                    .onUnavailable =
                        [&result](std::string const& reason) {
                            result = DialogResult{
                                .status = DialogStatus::Failed,
                                .error = "the desktop portal cannot show the dialog: " + reason,
                            };
                        },
                });
            while (!result)
                g_main_context_iteration(context, TRUE);
        }
        // Lets GDBus release what it still holds for this context.
        while (g_main_context_iteration(context, FALSE))
        {}
        g_main_context_pop_thread_default(context);
        g_main_context_unref(context);
        return *std::move(result);
    }
    // #####################################################################################################################
}
