#include "test_attributes.hpp"
#include "test_properties.hpp"
#include "test_ranges.hpp"
#include "test_range_tracking.hpp"
#include "test_range_moves.hpp"
#include "test_update_by_key.hpp"
#include "test_range_views.hpp"
#include "test_render.hpp"
#include "test_switch.hpp"
#include "test_auto_unregister.hpp"
#include "test_fragments.hpp"
#include "test_fragment_listener.hpp"
#include "test_async_file.hpp"
#include "test_events.hpp"
#include "test_event_contexts.hpp"
#include "test_observed.hpp"
#include "test_observed_map.hpp"
#include "test_elements.hpp"
#include "test_resize_observer.hpp"
#include "test_selectables_registry.hpp"
#include "components/test_table.hpp"
#include "components/test_dialog.hpp"
#include "components/test_select.hpp"
#include "components/test_text_input.hpp"
#include "test_delocalized.hpp"
#include "test_synchronized.hpp"
#include "test_base64.hpp"
#include "test_val_conversion.hpp"
#include "test_timer.hpp"

#include <gtest/gtest.h>

int main(int argc, char** argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}