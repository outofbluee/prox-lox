#include "group_data_provider.h"

const char *group_data_provider_get_groups_json(void)
{
    static const char groups_json[] =
        "{\"success\":true,\"data\":{\"groups\":["
        "{\"id\":\"660e8400-e29b-41d4-a716-446655440001\","
        "\"name\":\"Laboratory\",\"rank\":2,"
        "\"chrono_pie\":\"laboratory_default\","
        "\"roles\":{"
        "\"manager\":{\"rank\":0,\"chrono_pie\":\"default\","
        "\"permissions\":[\"open\",\"lock\",\"configure\",\"register\"]},"
        "\"member\":{\"rank\":2,\"chrono_pie\":\"default\","
        "\"permissions\":[\"open\"]}}},"
        "{\"id\":\"660e8400-e29b-41d4-a716-446655440002\","
        "\"name\":\"Gaming\",\"rank\":3,"
        "\"chrono_pie\":\"gaming_default\","
        "\"roles\":{"
        "\"manager\":{\"rank\":0,\"chrono_pie\":\"default\","
        "\"permissions\":[\"open\",\"lock\",\"configure\"]},"
        "\"member\":{\"rank\":2,\"chrono_pie\":\"default\","
        "\"permissions\":[\"open\"]}}},"
        "{\"id\":\"660e8400-e29b-41d4-a716-446655440003\","
        "\"name\":\"Administration\",\"rank\":0,"
        "\"chrono_pie\":\"administration_default\","
        "\"roles\":{"
        "\"manager\":{\"rank\":0,\"chrono_pie\":\"default\","
        "\"permissions\":[\"open\",\"lock\",\"configure\",\"register\"]},"
        "\"member\":{\"rank\":2,\"chrono_pie\":\"default\","
        "\"permissions\":[\"open\",\"lock\"]}}}"
        "]},\"error\":null}";

    return groups_json;
}
