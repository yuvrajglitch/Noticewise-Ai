#include "noticewise/config.hpp"

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <unordered_map>

namespace noticewise {
namespace {

std::string trim(std::string_view sv) {
    std::size_t start = 0;
    while (start < sv.size() && (sv[start] == ' ' || sv[start] == '\t' || sv[start] == '\r')) {
        ++start;
    }
    std::size_t end = sv.size();
    while (end > start && (sv[end - 1] == ' ' || sv[end - 1] == '\t' || sv[end - 1] == '\r')) {
        --end;
    }
    return std::string(sv.substr(start, end - start));
}

std::unordered_map<std::string, std::string> read_dotenv(const std::string& path) {
    std::unordered_map<std::string, std::string> values;
    std::ifstream file(path);
    if (!file.is_open()) {
        return values;
    }
    std::string line;
    while (std::getline(file, line)) {
        const std::string cleaned = trim(line);
        if (cleaned.empty() || cleaned[0] == '#') {
            continue;
        }
        const auto eq = cleaned.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = trim(std::string_view(cleaned).substr(0, eq));
        std::string val = trim(std::string_view(cleaned).substr(eq + 1));
        if (val.size() >= 2 &&
            ((val.front() == '"' && val.back() == '"') ||
             (val.front() == '\'' && val.back() == '\''))) {
            val = val.substr(1, val.size() - 2);
        }
        if (!key.empty()) {
            values[key] = std::move(val);
        }
    }
    return values;
}

std::string get_setting(
    const char* name,
    const std::unordered_map<std::string, std::string>& dotenv,
    std::string_view fallback
) {
    if (const char* env_val = std::getenv(name); env_val != nullptr && env_val[0] != '\0') {
        return trim(env_val);
    }
    if (const auto it = dotenv.find(name); it != dotenv.end() && !it->second.empty()) {
        return it->second;
    }
    return std::string(fallback);
}

std::size_t parse_size(const std::string& text, std::size_t fallback) {
    try {
        return static_cast<std::size_t>(std::stoull(text));
    } catch (...) {
        return fallback;
    }
}

int parse_int(const std::string& text, int fallback) {
    try {
        return std::stoi(text);
    } catch (...) {
        return fallback;
    }
}

}  // namespace

Config load_config(const std::string& dotenv_path) {
    const auto dotenv = read_dotenv(dotenv_path);
    Config cfg{};
    cfg.gemini_api_key = get_setting("GEMINI_API_KEY", dotenv, "");
    cfg.gemini_model = get_setting("GEMINI_MODEL", dotenv, "gemini-2.5-flash");
    cfg.ai_timeout_seconds = parse_int(get_setting("AI_TIMEOUT_SECONDS", dotenv, "30"), 30);
    cfg.max_text_chars = parse_size(get_setting("MAX_TEXT_CHARS", dotenv, "40000"), 40000);
    cfg.max_pdf_bytes = parse_size(get_setting("MAX_PDF_BYTES", dotenv, "5242880"), 5 * 1024 * 1024);
    cfg.bind_host = get_setting("HOST", dotenv, "127.0.0.1");
    cfg.bind_port = static_cast<std::uint16_t>(
        parse_int(get_setting("PORT", dotenv, "8080"), 8080)
    );
    cfg.rate_limit_requests = parse_size(get_setting("RATE_LIMIT_REQUESTS", dotenv, "30"), 30);
    cfg.rate_limit_window_seconds =
        parse_int(get_setting("RATE_LIMIT_WINDOW_SECONDS", dotenv, "60"), 60);
    cfg.web_dir = get_setting("WEB_DIR", dotenv, "web");

    const std::string origins_raw =
        get_setting("ALLOWED_ORIGINS", dotenv, "http://127.0.0.1:8080,http://localhost:8080");
    cfg.allowed_origins.clear();
    std::stringstream ss(origins_raw);
    std::string item;
    while (std::getline(ss, item, ',')) {
        const std::string cleaned = trim(item);
        if (!cleaned.empty()) {
            cfg.allowed_origins.push_back(cleaned);
        }
    }
    return cfg;
}

}  // namespace noticewise
