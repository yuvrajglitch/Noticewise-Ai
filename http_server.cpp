#include "noticewise/http_server.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <openssl/sha.h>
#include <sys/socket.h>
#include <unistd.h>
#include <zlib.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <thread>

#include "noticewise/json.hpp"
#include "noticewise/models.hpp"
#include "noticewise/pdf_extractor.hpp"
#include "noticewise/thread_pool.hpp"

namespace noticewise {
namespace {

constexpr std::string_view kCspHeader =
    "default-src 'self'; script-src 'self'; style-src 'self'; "
    "img-src 'self' data:; connect-src 'self'; frame-ancestors 'none'; "
    "base-uri 'self'; form-action 'self'";

constexpr std::size_t kMaxWorkerQueue = 128;

std::string to_lower(std::string_view sv) {
    std::string out(sv);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

std::string trim_ws(std::string_view sv) {
    const auto a = sv.find_first_not_of(" \t\r\n");
    if (a == std::string_view::npos) return "";
    return std::string(sv.substr(a, sv.find_last_not_of(" \t\r\n") - a + 1));
}

std::string status_phrase(int code) {
    switch (code) {
        case 200: return "OK";
        case 204: return "No Content";
        case 304: return "Not Modified";
        case 400: return "Bad Request";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 413: return "Payload Too Large";
        case 422: return "Unprocessable Entity";
        case 429: return "Too Many Requests";
        case 502: return "Bad Gateway";
        case 503: return "Service Unavailable";
        case 504: return "Gateway Timeout";
        default: return "Internal Server Error";
    }
}

HttpResponse make_json_response(int code, const JsonValue& body) {
    HttpResponse resp{};
    resp.status_code = code;
    resp.status_text = status_phrase(code);
    resp.headers["Content-Type"] = "application/json; charset=utf-8";
    resp.body = body.dump();
    return resp;
}

HttpResponse make_error(int code, std::string_view detail) {
    JsonValue::Object obj;
    obj["detail"] = std::string(detail);
    return make_json_response(code, JsonValue(std::move(obj)));
}

std::string sha256_etag(std::string_view data) {
    unsigned char hash[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char*>(data.data()), data.size(), hash);
    std::ostringstream oss;
    oss << '"';
    for (int i = 0; i < 8; ++i) {
        oss << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(hash[i]);
    }
    oss << '"';
    return oss.str();
}

std::string gzip_compress(std::string_view raw) {
    z_stream zs{};
    if (deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        return {};
    }
    zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(raw.data()));
    zs.avail_in = static_cast<uInt>(raw.size());

    std::string out;
    char buf[8192];
    int ret = Z_OK;
    while (ret == Z_OK) {
        zs.next_out = reinterpret_cast<Bytef*>(buf);
        zs.avail_out = sizeof(buf);
        ret = deflate(&zs, Z_FINISH);
        out.append(buf, sizeof(buf) - zs.avail_out);
    }
    deflateEnd(&zs);
    return ret == Z_STREAM_END ? out : std::string{};
}

std::string guess_content_type(const std::filesystem::path& file) {
    const std::string ext = to_lower(file.extension().string());
    if (ext == ".html") return "text/html; charset=utf-8";
    if (ext == ".css") return "text/css; charset=utf-8";
    if (ext == ".js" || ext == ".mjs") return "application/javascript; charset=utf-8";
    if (ext == ".json") return "application/json; charset=utf-8";
    if (ext == ".svg") return "image/svg+xml";
    return "application/octet-stream";
}

struct MultipartPdf {
    std::string filename;
    std::string content_type;
    std::string file_bytes;
    std::string language = "en";
};

bool parse_multipart_pdf(
    std::string_view content_type_hdr,
    std::string_view body,
    MultipartPdf& out
) {
    const auto bpos = content_type_hdr.find("boundary=");
    if (bpos == std::string_view::npos) return false;
    std::string boundary = trim_ws(content_type_hdr.substr(bpos + 9));
    if (boundary.size() >= 2 && boundary.front() == '"' && boundary.back() == '"') {
        boundary = boundary.substr(1, boundary.size() - 2);
    }
    if (boundary.empty()) return false;

    const std::string delim = "--" + boundary;
    std::size_t pos = body.find(delim);
    bool found_file = false;

    while (pos != std::string_view::npos) {
        pos += delim.size();
        if (pos + 2 <= body.size() && body.substr(pos, 2) == "--") break;
        if (pos + 2 <= body.size() && body.substr(pos, 2) == "\r\n") pos += 2;

        const auto next = body.find(delim, pos);
        if (next == std::string_view::npos) break;
        std::string_view part = body.substr(pos, next - pos);
        if (part.size() >= 2 && part.substr(part.size() - 2) == "\r\n") part.remove_suffix(2);

        const auto hdr_end = part.find("\r\n\r\n");
        if (hdr_end != std::string_view::npos) {
            const std::string_view phdrs = part.substr(0, hdr_end);
            const std::string_view pbody = part.substr(hdr_end + 4);
            if (phdrs.find("name=\"file\"") != std::string_view::npos) {
                found_file = true;
                out.file_bytes = std::string(pbody);
                if (const auto fpos = phdrs.find("filename=\""); fpos != std::string_view::npos) {
                    if (const auto fend = phdrs.find('"', fpos + 10); fend != std::string_view::npos) {
                        out.filename = std::string(phdrs.substr(fpos + 10, fend - (fpos + 10)));
                    }
                }
                if (const auto ctpos = to_lower(phdrs).find("content-type:"); ctpos != std::string::npos) {
                    const auto ctend = phdrs.find("\r\n", ctpos);
                    out.content_type = trim_ws(phdrs.substr(ctpos + 13, ctend - (ctpos + 13)));
                }
            } else if (phdrs.find("name=\"language\"") != std::string_view::npos) {
                out.language = trim_ws(pbody);
            }
        }
        pos = next;
    }
    return found_file;
}

bool read_raw_http_request(int cfd, std::size_t max_wire_body, std::string& raw,
                           std::size_t& header_end, std::size_t& expected_body) {
    char buf[8192];
    header_end = std::string::npos;
    expected_body = 0;

    while (raw.size() < max_wire_body + 16384) {
        const ssize_t n = ::recv(cfd, buf, sizeof(buf), 0);
        if (n <= 0) break;
        raw.append(buf, static_cast<std::size_t>(n));
        if (header_end == std::string::npos) {
            header_end = raw.find("\r\n\r\n");
            if (header_end != std::string::npos) {
                const std::string low = to_lower(std::string_view(raw).substr(0, header_end));
                if (const auto cl = low.find("content-length:"); cl != std::string::npos) {
                    const auto eol = low.find("\r\n", cl);
                    try {
                        expected_body = std::stoull(trim_ws(low.substr(cl + 15, eol - cl - 15)));
                    } catch (...) {
                        expected_body = 0;
                    }
                }
            }
        }
        if (header_end != std::string::npos && raw.size() >= header_end + 4 + expected_body) {
            return true;
        }
    }
    return header_end != std::string::npos;
}

HttpRequest parse_wire_request(const std::string& raw, std::size_t header_end,
                               std::size_t expected_body, const std::string& client_ip) {
    HttpRequest req{};
    req.client_ip = client_ip;
    std::istringstream hs(raw.substr(0, header_end));
    std::string req_line;
    if (std::getline(hs, req_line)) {
        std::istringstream rls(req_line);
        rls >> req.method >> req.path;
        if (const auto qpos = req.path.find('?'); qpos != std::string::npos) {
            req.path.resize(qpos);
        }
    }
    std::string hline;
    while (std::getline(hs, hline)) {
        if (const auto colon = hline.find(':'); colon != std::string::npos) {
            req.headers[to_lower(trim_ws(hline.substr(0, colon)))] =
                trim_ws(hline.substr(colon + 1));
        }
    }
    req.body = raw.substr(header_end + 4, expected_body);
    return req;
}

void write_http_response(int cfd, const HttpResponse& resp) {
    std::ostringstream out;
    out << "HTTP/1.1 " << resp.status_code << ' ' << resp.status_text << "\r\n";
    for (const auto& [k, v] : resp.headers) {
        out << k << ": " << v << "\r\n";
    }
    out << "Connection: close\r\n\r\n" << resp.body;
    const std::string wire = out.str();
    std::size_t sent = 0;
    while (sent < wire.size()) {
        const ssize_t w = ::send(cfd, wire.data() + sent, wire.size() - sent, 0);
        if (w <= 0) break;
        sent += static_cast<std::size_t>(w);
    }
}

void handle_client_connection(int cfd, const std::string& client_ip,
                              NoticeWiseApp& app, std::size_t max_wire_body) {
    timeval tv{15, 0};
    ::setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    ::setsockopt(cfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    std::string raw;
    std::size_t header_end = 0;
    std::size_t expected_body = 0;
    if (read_raw_http_request(cfd, max_wire_body, raw, header_end, expected_body)) {
        const HttpRequest req = parse_wire_request(raw, header_end, expected_body, client_ip);
        write_http_response(cfd, app.handle_request(req));
    }
    ::close(cfd);
}

}  // namespace

NoticeWiseApp::NoticeWiseApp(Config config, std::shared_ptr<IHttpsTransport> transport)
    : config_(std::move(config)),
      gemini_(config_, std::move(transport)),
      rate_limiter_(config_.rate_limit_requests, config_.rate_limit_window_seconds) {}

bool NoticeWiseApp::check_rate_limit(const HttpRequest& req) const {
    std::string key = req.client_ip;
    if (const auto it = req.headers.find("x-forwarded-for");
        it != req.headers.end() && !it->second.empty()) {
        key = trim_ws(std::string_view(it->second).substr(0, it->second.find(',')));
    }
    return rate_limiter_.allow(key);
}

void NoticeWiseApp::apply_cors_and_security_headers(
    const HttpRequest& req,
    HttpResponse& resp,
    bool is_api
) const {
    resp.headers["X-Content-Type-Options"] = "nosniff";
    resp.headers["X-Frame-Options"] = "DENY";
    resp.headers["Referrer-Policy"] = "no-referrer";
    resp.headers["Permissions-Policy"] = "camera=(), microphone=(), geolocation=()";
    resp.headers["Content-Security-Policy"] = std::string(kCspHeader);

    if (is_api) resp.headers["Cache-Control"] = "no-store, max-age=0";
    if (const auto it = req.headers.find("origin"); it != req.headers.end()) {
        if (std::find(config_.allowed_origins.begin(), config_.allowed_origins.end(), it->second) !=
            config_.allowed_origins.end()) {
            resp.headers["Access-Control-Allow-Origin"] = it->second;
            resp.headers["Access-Control-Allow-Methods"] = "GET, POST, OPTIONS";
            resp.headers["Access-Control-Allow-Headers"] = "Content-Type";
        }
    }
}

HttpResponse NoticeWiseApp::handle_health() const {
    JsonValue::Object obj;
    obj["status"] = "ok";
    obj["service"] = "noticewise-ai-cpp";
    obj["version"] = "2.1.0";
    obj["ai_configured"] = !config_.gemini_api_key.empty();
    return make_json_response(200, JsonValue(std::move(obj)));
}

HttpResponse NoticeWiseApp::handle_analyze_text(const HttpRequest& req) {
    if (req.method != "POST") return make_error(405, "Method not allowed. Use POST.");
    if (!check_rate_limit(req)) return make_error(429, "Too many requests. Please wait and retry.");

    JsonValue parsed;
    try {
        parsed = parse_json(req.body);
    } catch (...) {
        return make_error(400, "Request body must be valid JSON.");
    }
    if (!parsed.is_object()) return make_error(400, "JSON body must be an object.");

    const std::string text = trim_ws(parsed.get_string("notice_text"));
    const std::string lang = parsed.get_string("language", "en");
    if (text.empty()) return make_error(422, "Notice text cannot be empty.");
    if (!is_valid_language(lang)) return make_error(422, "Language must be 'en' or 'hi'.");
    if (text.size() > config_.max_text_chars) {
        return make_error(413, "Notice text exceeds maximum allowed length.");
    }

    try {
        return make_json_response(200, to_json(gemini_.analyze_notice(text, lang, 1)));
    } catch (const AiServiceError& ex) {
        return make_error(ex.status_code(), ex.what());
    }
}

HttpResponse NoticeWiseApp::handle_analyze_pdf(const HttpRequest& req) {
    if (req.method != "POST") return make_error(405, "Method not allowed. Use POST.");
    if (!check_rate_limit(req)) return make_error(429, "Too many requests. Please wait and retry.");

    const auto ct_it = req.headers.find("content-type");
    if (ct_it == req.headers.end()) return make_error(400, "Missing Content-Type multipart header.");

    MultipartPdf part{};
    if (!parse_multipart_pdf(ct_it->second, req.body, part)) {
        return make_error(400, "Invalid multipart upload. Expected a 'file' field.");
    }
    if (!is_valid_language(part.language)) return make_error(422, "Language must be 'en' or 'hi'.");

    try {
        const ExtractedPdf pdf = extract_pdf_text(
            part.file_bytes, part.filename, part.content_type,
            config_.max_pdf_bytes, config_.max_text_chars
        );
        return make_json_response(
            200, to_json(gemini_.analyze_notice(pdf.text, part.language, pdf.page_count))
        );
    } catch (const PdfError& ex) {
        return make_error(ex.status_code(), ex.what());
    } catch (const AiServiceError& ex) {
        return make_error(ex.status_code(), ex.what());
    }
}

HttpResponse NoticeWiseApp::handle_ask(const HttpRequest& req) {
    if (req.method != "POST") return make_error(405, "Method not allowed. Use POST.");
    if (!check_rate_limit(req)) return make_error(429, "Too many requests. Please wait and retry.");

    JsonValue parsed;
    try {
        parsed = parse_json(req.body);
    } catch (...) {
        return make_error(400, "Request body must be valid JSON.");
    }
    if (!parsed.is_object()) return make_error(400, "JSON body must be an object.");

    const std::string text = trim_ws(parsed.get_string("notice_text"));
    const std::string question = trim_ws(parsed.get_string("question"));
    const std::string lang = parsed.get_string("language", "en");
    if (text.empty() || question.size() < 2) {
        return make_error(422, "Both notice_text and question are required.");
    }
    if (!is_valid_language(lang)) return make_error(422, "Language must be 'en' or 'hi'.");

    try {
        return make_json_response(200, to_json(gemini_.ask_question(text, question, lang)));
    } catch (const AiServiceError& ex) {
        return make_error(ex.status_code(), ex.what());
    }
}

const CachedAsset* NoticeWiseApp::load_static_asset(std::string_view request_path) {
    const std::string key = (request_path.empty() || request_path == "/")
                                ? "index.html"
                                : std::string(request_path.substr(1));
    std::lock_guard<std::mutex> lock(cache_mu_);
    if (const auto it = asset_cache_.find(key); it != asset_cache_.end()) return &it->second;

    std::error_code ec;
    const auto base = std::filesystem::weakly_canonical(config_.web_dir, ec);
    if (ec) return nullptr;
    const auto candidate = std::filesystem::weakly_canonical(base / key, ec);
    if (ec) return nullptr;

    if (candidate.string().rfind(base.string(), 0) != 0 ||
        !std::filesystem::is_regular_file(candidate, ec)) {
        return nullptr;
    }

    std::ifstream file(candidate, std::ios::binary);
    if (!file.is_open()) return nullptr;
    std::ostringstream ss;
    ss << file.rdbuf();
    std::string raw = ss.str();

    CachedAsset asset{};
    asset.content_type = guess_content_type(candidate);
    asset.etag = sha256_etag(raw);
    asset.gzip_bytes = gzip_compress(raw);
    asset.raw_bytes = std::move(raw);

    auto [inserted, _] = asset_cache_.emplace(key, std::move(asset));
    return &inserted->second;
}

HttpResponse NoticeWiseApp::handle_static(const HttpRequest& req) {
    if (req.method != "GET" && req.method != "HEAD") return make_error(405, "Method not allowed.");
    const CachedAsset* asset = load_static_asset(req.path);
    if (asset == nullptr) return make_error(404, "Not found.");

    HttpResponse resp{};
    resp.headers["ETag"] = asset->etag;
    resp.headers["Cache-Control"] = "public, max-age=3600, must-revalidate";
    resp.headers["Vary"] = "Accept-Encoding";

    if (const auto inm = req.headers.find("if-none-match");
        inm != req.headers.end() && trim_ws(inm->second) == asset->etag) {
        resp.status_code = 304;
        resp.status_text = "Not Modified";
        return resp;
    }

    bool use_gzip = false;
    if (const auto ae = req.headers.find("accept-encoding"); ae != req.headers.end()) {
        use_gzip = to_lower(ae->second).find("gzip") != std::string::npos &&
                   !asset->gzip_bytes.empty() && asset->gzip_bytes.size() < asset->raw_bytes.size();
    }

    resp.status_code = 200;
    resp.status_text = "OK";
    resp.headers["Content-Type"] = asset->content_type;
    const std::string& payload = use_gzip ? asset->gzip_bytes : asset->raw_bytes;
    if (use_gzip) resp.headers["Content-Encoding"] = "gzip";
    resp.body = (req.method == "HEAD") ? "" : payload;
    resp.headers["Content-Length"] = std::to_string(payload.size());
    return resp;
}

HttpResponse NoticeWiseApp::handle_request(const HttpRequest& req) {
    const bool is_api = (req.path == "/health" || req.path.rfind("/api/", 0) == 0);
    HttpResponse resp{};

    if (req.method == "OPTIONS" && is_api) {
        resp.status_code = 204;
        resp.status_text = "No Content";
    } else if (req.path == "/health") {
        resp = (req.method == "GET") ? handle_health() : make_error(405, "Method not allowed.");
    } else if (req.path == "/api/v1/notices/analyze") {
        resp = handle_analyze_text(req);
    } else if (req.path == "/api/v1/notices/analyze-pdf") {
        resp = handle_analyze_pdf(req);
    } else if (req.path == "/api/v1/notices/ask") {
        resp = handle_ask(req);
    } else if (is_api) {
        resp = make_error(404, "Endpoint not found.");
    } else {
        resp = handle_static(req);
    }

    apply_cors_and_security_headers(req, resp, is_api);
    if (resp.headers.find("Content-Length") == resp.headers.end()) {
        resp.headers["Content-Length"] = std::to_string(resp.body.size());
    }
    return resp;
}

int run_http_server(NoticeWiseApp& app, const Config& config) {
    const int srv = ::socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) return 1;
    int opt = 1;
    ::setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(config.bind_port);
    if (::inet_pton(AF_INET, config.bind_host.c_str(), &addr.sin_addr) != 1) {
        addr.sin_addr.s_addr = INADDR_ANY;
    }
    if (::bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0 || ::listen(srv, 64) < 0) {
        ::close(srv);
        return 1;
    }

    const std::size_t workers = std::max<std::size_t>(4, std::thread::hardware_concurrency());
    ThreadPool pool(workers, kMaxWorkerQueue);
    const std::size_t max_wire_body = config.max_pdf_bytes + 65536;

    std::cout << "NoticeWise AI (C++20) listening on http://" << config.bind_host << ':'
              << config.bind_port << " (" << workers << " worker threads)\n";

    while (true) {
        sockaddr_in client_addr{};
        socklen_t client_len = sizeof(client_addr);
        const int cfd = ::accept(srv, reinterpret_cast<sockaddr*>(&client_addr), &client_len);
        if (cfd < 0) continue;

        char ip_buf[INET_ADDRSTRLEN] = "127.0.0.1";
        ::inet_ntop(AF_INET, &client_addr.sin_addr, ip_buf, sizeof(ip_buf));
        std::string client_ip(ip_buf);

        const bool accepted = pool.try_enqueue([cfd, ip = std::move(client_ip), &app, max_wire_body]() {
            handle_client_connection(cfd, ip, app, max_wire_body);
        });
        if (!accepted) {
            write_http_response(cfd, make_error(503, "Server busy. Please retry shortly."));
            ::close(cfd);
        }
    }
    ::close(srv);
    return 0;
}

}  // namespace noticewise
