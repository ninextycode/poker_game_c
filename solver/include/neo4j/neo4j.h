#pragma once

#include <curl/curl.h>
#include <string>
#include <nlohmann/json.hpp>

using json = nlohmann::json;
using namespace std;

class CurlConnector {
public:
    struct Response {
        long status = 0;      // HTTP status code (e.g., 200, 202, 401)
        string body;     // response payload
    };

    CurlConnector();
    ~CurlConnector();

    CurlConnector(const CurlConnector&) = delete;
    CurlConnector& operator=(const CurlConnector&) = delete;

    CurlConnector(CurlConnector&& other) noexcept;
    CurlConnector& operator=(CurlConnector&& other) noexcept;

    // ---- Configuration ----
    void set_url(string url);

    // Basic auth (libcurl generates Authorization header)
    void set_basic_auth(string user, string pass);
    void clear_auth();

    // TLS verification (recommended ON; for local self-signed you can turn off temporarily)
    void set_tls_verify(bool verify_peer, bool verify_host = true);
    void set_ca_bundle_path(string path);

    // 0 means no explicit timeout
    void set_timeout_ms(long timeout_ms);

    // Header list owned by this object
    void add_header(const string& header_line);
    void clear_headers();

    // ---- Request helpers ----
    // POST JSON to the configured URL and return response.
    Response post_json(const string& json_body);
    Response post_json(const json& json_body);

private:
    static size_t write_cb_(char* ptr, size_t size, size_t nmemb, void* userdata);

    void cleanup_() noexcept;
    void move_from_(CurlConnector&& other) noexcept;

    void setopt_long_(CURLoption opt, long v);
    void setopt_ptr_(CURLoption opt, const void* p);
    void setopt_cstr_(CURLoption opt, const char* s);

    CURL* curl_ = nullptr;
    curl_slist* headers_ = nullptr;

    string url_;

    // Auth (basic only, to keep this wrapper simple)
    string user_;
    string pass_;
    bool use_basic_auth_ = false;

    // TLS
    bool verify_peer_ = true;
    bool verify_host_ = true;
    string ca_bundle_path_;

    // Timeout
    long timeout_ms_ = 0;
};
