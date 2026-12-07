#pragma once

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

#include "noticewise/config.hpp"
#include "noticewise/gemini_service.hpp"
#include "noticewise/rate_limiter.hpp"

namespace noticewise {

struct HttpRequest {
    std::string method = "GET";
    std::string path = "/";
    std::map<std::string, std::string> headers = {};  // lowercased header names
    std::string body = {};
    std::string client_ip = "127.0.0.1";
};

struct HttpResponse {
    int status_code = 200;
    std::string status_text = "OK";
    std::map<std::string, std::string> headers;
    std::string body;
};

struct CachedAsset {
    std::string content_type;
    std::string etag;
    std::string raw_bytes;
    std::string gzip_bytes;
};

/// Core HTTP router + in-memory static asset cache (testable without sockets and runnable over TCP).
class NoticeWiseApp {
public:
    NoticeWiseApp(Config config, std::shared_ptr<IHttpsTransport> transport);

    [[nodiscard]] HttpResponse handle_request(const HttpRequest& req);
    void reset_rate_limits() { rate_limiter_.reset(); }

private:
    [[nodiscard]] HttpResponse handle_health() const;
    [[nodiscard]] HttpResponse handle_analyze_text(const HttpRequest& req);
    [[nodiscard]] HttpResponse handle_analyze_pdf(const HttpRequest& req);
    [[nodiscard]] HttpResponse handle_ask(const HttpRequest& req);
    [[nodiscard]] HttpResponse handle_static(const HttpRequest& req);
    [[nodiscard]] const CachedAsset* load_static_asset(std::string_view request_path);
    [[nodiscard]] bool check_rate_limit(const HttpRequest& req) const;
    void apply_cors_and_security_headers(const HttpRequest& req, HttpResponse& resp, bool is_api) const;

    Config config_;
    GeminiService gemini_;
    mutable RateLimiter rate_limiter_;
    std::mutex cache_mu_;
    std::unordered_map<std::string, CachedAsset> asset_cache_;
};

/// Run a multi-threaded POSIX TCP HTTP/1.1 server serving NoticeWiseApp.
int run_http_server(NoticeWiseApp& app, const Config& config);

}  // namespace noticewise
