#include "chrono_pie_data_provider.h"

const char *chrono_pie_data_provider_get_json(void)
{
    static const char chrono_pies_json[] =
        "{\"success\":true,\"data\":{\"chrono_pies\":["
        "{\"id\":\"laboratory_default\","
        "\"timezone\":\"America/Sao_Paulo\","
        "\"periods\":[{\"id\":\"weekday\","
        "\"days\":[\"monday\",\"tuesday\",\"wednesday\",\"thursday\",\"friday\"],"
        "\"start\":\"08:00\",\"end\":\"18:00\","
        "\"permissions\":[\"open\"]}]},"
        "{\"id\":\"gaming_default\","
        "\"timezone\":\"America/Sao_Paulo\","
        "\"periods\":[{\"id\":\"daily\","
        "\"days\":[\"monday\",\"tuesday\",\"wednesday\",\"thursday\",\"friday\","
        "\"saturday\",\"sunday\"],"
        "\"start\":\"10:00\",\"end\":\"22:00\","
        "\"permissions\":[\"open\"]}]},"
        "{\"id\":\"administration_default\","
        "\"timezone\":\"America/Sao_Paulo\","
        "\"periods\":[{\"id\":\"daily\","
        "\"days\":[\"monday\",\"tuesday\",\"wednesday\",\"thursday\",\"friday\","
        "\"saturday\",\"sunday\"],"
        "\"start\":\"07:00\",\"end\":\"23:00\","
        "\"permissions\":[\"open\",\"lock\"]}]}"
        "]},\"error\":null}";

    return chrono_pies_json;
}
