#include "web_panel_routes.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct {
    const char *path;
    const char *content_type;
    const unsigned char *start;
    const unsigned char *end;
} web_asset_t;

/* target_add_binary_data() emits these symbols from the named gzip files. */
#define DECLARE_ASSET(symbol) \
    extern const unsigned char _binary_##symbol##_start[]; \
    extern const unsigned char _binary_##symbol##_end[]
#define WEB_ASSET(path, type, symbol) \
    {path, type "; charset=utf-8", _binary_##symbol##_start, _binary_##symbol##_end}

DECLARE_ASSET(web_panel_index_html);
DECLARE_ASSET(web_panel_custom_css);
DECLARE_ASSET(web_panel_config_js);
DECLARE_ASSET(web_panel_api_js);
DECLARE_ASSET(web_panel_app_js);
DECLARE_ASSET(web_panel_tabler_css);
DECLARE_ASSET(web_panel_tabler_js);
DECLARE_ASSET(web_panel_tabler_license);

static const web_asset_t web_assets[] = {
    WEB_ASSET("/", "text/html", web_panel_index_html),
    WEB_ASSET("/assets/css/custom.css", "text/css", web_panel_custom_css),
    WEB_ASSET("/assets/js/config.js", "text/javascript", web_panel_config_js),
    WEB_ASSET("/assets/js/api.js", "text/javascript", web_panel_api_js),
    WEB_ASSET("/assets/js/app.js", "text/javascript", web_panel_app_js),
    WEB_ASSET("/assets/vendor/tabler/tabler.min.css", "text/css", web_panel_tabler_css),
    WEB_ASSET("/assets/vendor/tabler/tabler.min.js", "text/javascript", web_panel_tabler_js),
    WEB_ASSET("/assets/vendor/tabler/LICENSE", "text/plain", web_panel_tabler_license),
};

static const char *skip_ows(const char *cursor, const char *end)
{
    while (cursor < end && (*cursor == ' ' || *cursor == '\t')) {
        ++cursor;
    }
    return cursor;
}

/* The gzip representation is usable for an omitted weight or a valid q > 0. */
static bool positive_weight(const char *cursor, const char *end)
{
    cursor = skip_ows(cursor, end);
    if (cursor == end) {
        return true;
    }
    if (*cursor++ != ';') {
        return false;
    }
    cursor = skip_ows(cursor, end);
    if (end - cursor < 3 || strncasecmp(cursor, "q=", 2) != 0) {
        return false;
    }
    cursor += 2;
    if (*cursor != '0' && *cursor != '1') {
        return false;
    }
    const bool is_one = *cursor++ == '1';
    bool positive = is_one;
    if (cursor < end && *cursor == '.') {
        ++cursor;
        for (unsigned digits = 0; cursor < end && *cursor >= '0' && *cursor <= '9';
             ++digits, ++cursor) {
            if (digits == 3 || (is_one && *cursor != '0')) {
                return false;
            }
            positive = positive || *cursor != '0';
        }
    }
    return positive && skip_ows(cursor, end) == end;
}

static bool accepts_gzip(const char *header)
{
    bool gzip_listed = false;
    bool gzip_allowed = true;
    bool wildcard_listed = false;
    bool wildcard_allowed = true;

    while (*header != '\0') {
        const char *end = header + strcspn(header, ",");
        const char *coding = skip_ows(header, end);
        const char *coding_end = coding + strcspn(coding, " \t;,");
        const size_t length = (size_t)(coding_end - coding);
        if (length == 4 && strncasecmp(coding, "gzip", length) == 0) {
            gzip_listed = true;
            gzip_allowed = gzip_allowed && positive_weight(coding_end, end);
        } else if (length == 1 && *coding == '*') {
            wildcard_listed = true;
            wildcard_allowed = wildcard_allowed && positive_weight(coding_end, end);
        }
        header = *end == ',' ? end + 1 : end;
    }

    // An explicit gzip preference takes precedence over a wildcard.
    return gzip_listed ? gzip_allowed : wildcard_listed && wildcard_allowed;
}

static esp_err_t request_accepts_gzip(httpd_req_t *request, bool *allowed)
{
    const char *field = "Accept-Encoding";
    const size_t length = httpd_req_get_hdr_value_len(request, field);
    char empty_value[1];
    char *value = length == 0 ? empty_value : malloc(length + 1);
    if (value == NULL) {
        return ESP_ERR_NO_MEM;
    }

    esp_err_t err = httpd_req_get_hdr_value_str(request, field, value, length + 1);
    if (err == ESP_ERR_NOT_FOUND) {
        // An absent field allows any coding. An explicitly empty field does not.
        *allowed = true;
        err = ESP_OK;
    } else if (err == ESP_OK) {
        *allowed = accepts_gzip(value);
    }

    if (value != empty_value) {
        free(value);
    }
    return err;
}

static esp_err_t send_asset(httpd_req_t *request, const web_asset_t *asset)
{
    bool allowed;
    if (request_accepts_gzip(request, &allowed) != ESP_OK) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                                  "Could not read Accept-Encoding");
    }

    esp_err_t err = httpd_resp_set_hdr(request, "Vary", "Accept-Encoding");
    if (err == ESP_OK) {
        err = httpd_resp_set_hdr(request, "Cache-Control", "no-cache");
    }
    if (err != ESP_OK) {
        return err;
    }
    if (!allowed) {
        err = httpd_resp_set_status(request, "406 Not Acceptable");
        if (err == ESP_OK) {
            err = httpd_resp_set_type(request, "text/plain; charset=utf-8");
        }
        return err == ESP_OK ? httpd_resp_sendstr(request, "The Web Panel requires gzip.") : err;
    }

    // The linker symbols are addresses, not pointers into a C array object.
    const uintptr_t start = (uintptr_t)asset->start;
    const uintptr_t end = (uintptr_t)asset->end;
    if (end <= start || end - start > PTRDIFF_MAX) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                                  "Invalid embedded Web Panel resource");
    }

    err = httpd_resp_set_type(request, asset->content_type);
    if (err == ESP_OK) {
        err = httpd_resp_set_hdr(request, "Content-Encoding", "gzip");
    }
    if (err != ESP_OK) {
        return err;
    }
    return httpd_resp_send(request, (const char *)asset->start, (ssize_t)(end - start));
}

static esp_err_t web_panel_handler(httpd_req_t *request)
{
    const size_t length = strcspn(request->uri, "?");
    for (size_t i = 0; i < sizeof(web_assets) / sizeof(web_assets[0]); ++i) {
        const web_asset_t *asset = &web_assets[i];
        if (strlen(asset->path) == length && memcmp(asset->path, request->uri, length) == 0) {
            return send_asset(request, asset);
        }
    }
    return httpd_resp_send_err(request, HTTPD_404_NOT_FOUND, "Web Panel resource not found");
}

esp_err_t web_panel_routes_register(httpd_handle_t server)
{
    if (server == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    static const httpd_uri_t index_route = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = web_panel_handler,
    };
    static const httpd_uri_t assets_route = {
        .uri = "/assets/*",
        .method = HTTP_GET,
        .handler = web_panel_handler,
    };
    esp_err_t err = httpd_register_uri_handler(server, &index_route);
    return err == ESP_OK ? httpd_register_uri_handler(server, &assets_route) : err;
}
