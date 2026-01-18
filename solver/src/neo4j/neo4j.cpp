// CurlConnector.cpp
#include "neo4j/neo4j.h"
#include <stdexcept>

// keep curl_global_init and curl_global_cleanup in a single namespace in cpp file
// to avoid multiple initialization and cleanup
namespace {
struct CurlGlobalGuard {
    CurlGlobalGuard() {
        CURLcode rc = curl_global_init(CURL_GLOBAL_DEFAULT);
        if (rc != CURLE_OK) {
            throw std::runtime_error("curl_global_init failed");
        }
    }
    ~CurlGlobalGuard() { curl_global_cleanup(); }
};

static void ensure_curl_global_init() {
    static CurlGlobalGuard guard;
    (void)guard;
}
}


CurlConnector::CurlConnector() {
    ensure_curl_global_init();

    curl_ = curl_easy_init();
    if (!curl_) {
        throw runtime_error("curl_easy_init failed");
    }

    // Reasonable defaults for JSON APIs
    add_header("Content-Type: application/json");
    add_header("Accept: application/json");
}

CurlConnector::~CurlConnector() {
    cleanup_();
}

CurlConnector::CurlConnector(CurlConnector&& other) noexcept {
    move_from_(std::move(other));
}

CurlConnector& CurlConnector::operator=(CurlConnector&& other) noexcept {
    if (this != &other) {
        cleanup_();
        move_from_(std::move(other));
    }
    return *this;
}

void CurlConnector::cleanup_() noexcept {
    if (headers_) {
        curl_slist_free_all(headers_);
        headers_ = nullptr;
    }
    if (curl_) {
        curl_easy_cleanup(curl_);
        curl_ = nullptr;
    }
}

void CurlConnector::move_from_(CurlConnector&& other) noexcept {
    curl_ = other.curl_;
    headers_ = other.headers_;
    url_ = std::move(other.url_);
    user_ = std::move(other.user_);
    pass_ = std::move(other.pass_);
    use_basic_auth_ = other.use_basic_auth_;
    verify_peer_ = other.verify_peer_;
    verify_host_ = other.verify_host_;
    ca_bundle_path_ = std::move(other.ca_bundle_path_);
    timeout_ms_ = other.timeout_ms_;

    other.curl_ = nullptr;
    other.headers_ = nullptr;
    other.use_basic_auth_ = false;
}

void CurlConnector::set_url(string url) {
    url_ = std::move(url);
}

void CurlConnector::set_basic_auth(string user, string pass) {
    user_ = std::move(user);
    pass_ = std::move(pass);
    use_basic_auth_ = true;
}

void CurlConnector::clear_auth() {
    user_.clear();
    pass_.clear();
    use_basic_auth_ = false;
}

void CurlConnector::set_tls_verify(bool verify_peer, bool verify_host) {
    verify_peer_ = verify_peer;
    verify_host_ = verify_host;
}

void CurlConnector::set_ca_bundle_path(string path) {
    ca_bundle_path_ = std::move(path);
}

void CurlConnector::set_timeout_ms(long timeout_ms) {
    timeout_ms_ = timeout_ms;
}

void CurlConnector::add_header(const string& header_line) {
    headers_ = curl_slist_append(headers_, header_line.c_str());
    if (!headers_) {
        throw runtime_error("curl_slist_append failed");
    }
}

void CurlConnector::clear_headers() {
    if (headers_) {
        curl_slist_free_all(headers_);
        headers_ = nullptr;
    }
}

size_t CurlConnector::write_cb_(char* ptr, size_t size, size_t nmemb, void* userdata) {
    const size_t n = size * nmemb;
    auto* out = static_cast<string*>(userdata);
    out->append(ptr, n);
    return n;
}

void CurlConnector::setopt_long_(CURLoption opt, long v) {
    CURLcode rc = curl_easy_setopt(curl_, opt, v);
    if (rc != CURLE_OK) {
        throw runtime_error(string("curl_easy_setopt failed: ") + curl_easy_strerror(rc));
    }
}

void CurlConnector::setopt_ptr_(CURLoption opt, const void* p) {
    CURLcode rc = curl_easy_setopt(curl_, opt, p);
    if (rc != CURLE_OK) {
        throw runtime_error(string("curl_easy_setopt failed: ") + curl_easy_strerror(rc));
    }
}

void CurlConnector::setopt_cstr_(CURLoption opt, const char* s) {
    CURLcode rc = curl_easy_setopt(curl_, opt, s);
    if (rc != CURLE_OK) {
        throw runtime_error(string("curl_easy_setopt failed: ") + curl_easy_strerror(rc));
    }
}

CurlConnector::Response CurlConnector::post_json(const json& json_body) {
    return post_json(json_body.dump());
}

CurlConnector::Response CurlConnector::post_json(const string& json_body) {
    if (!curl_) throw runtime_error("CURL handle not initialized");
    if (url_.empty()) throw runtime_error("URL not set");

    // Reset per-request state, but keep our stored config in member variables
    curl_easy_reset(curl_);

    // URL
    setopt_cstr_(CURLOPT_URL, url_.c_str());

    // Method/body
    setopt_long_(CURLOPT_POST, 1L);
    setopt_ptr_(CURLOPT_POSTFIELDS, json_body.c_str());
    setopt_long_(CURLOPT_POSTFIELDSIZE, static_cast<long>(json_body.size()));

    // Headers
    if (headers_) setopt_ptr_(CURLOPT_HTTPHEADER, headers_);

    // Auth
    if (use_basic_auth_) {
        setopt_long_(CURLOPT_HTTPAUTH, CURLAUTH_BASIC);
        setopt_cstr_(CURLOPT_USERNAME, user_.c_str());
        setopt_cstr_(CURLOPT_PASSWORD, pass_.c_str());
    }

    // TLS verification
    setopt_long_(CURLOPT_SSL_VERIFYPEER, verify_peer_ ? 1L : 0L);
    setopt_long_(CURLOPT_SSL_VERIFYHOST, verify_host_ ? 2L : 0L);
    if (!ca_bundle_path_.empty()) {
        setopt_cstr_(CURLOPT_CAINFO, ca_bundle_path_.c_str());
    }

    // Timeout
    if (timeout_ms_ > 0) {
        setopt_long_(CURLOPT_TIMEOUT_MS, timeout_ms_);
    }

    // Capture response
    string response_body;
    setopt_ptr_(CURLOPT_WRITEFUNCTION, reinterpret_cast<const void*>(&CurlConnector::write_cb_));
    setopt_ptr_(CURLOPT_WRITEDATA, &response_body);

    // Perform
    CURLcode rc = curl_easy_perform(curl_);
    if (rc != CURLE_OK) {
        throw runtime_error(string("curl_easy_perform: ") + curl_easy_strerror(rc));
    }

    long http_status = 0;
    curl_easy_getinfo(curl_, CURLINFO_RESPONSE_CODE, &http_status);

    return Response{http_status, std::move(response_body)};
}
