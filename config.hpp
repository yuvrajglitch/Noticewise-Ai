#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace noticewise {

struct Config {
    std::string gemini_api_key;
    std::string gemini_model = "gemini-2.5-flash";
    int ai_timeout_seconds = 30;
    std::size_t max_text_chars = 40000;
    std::size_t max_pdf_bytes = 5 * 1024 * 1024;
    std::string bind_host = "127.0.0.1";
    std::uint16_t bind_port = 8080;
    std::vector<std::string> allowed_origins = {
        "http://127.0.0.1:8080",
        "http://localhost:8080",
    };
    std::size_t rate_limit_requests = 30;
    int rate_limit_window_seconds = 60;
    std::string web_dir = "web";
};

/// Load configuration once from environment variables (and optional .env file).
[[nodiscard]] Config load_config(const std::string& dotenv_path = ".env");

}  // namespace noticewise
