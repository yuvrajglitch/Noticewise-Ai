#pragma once

#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "noticewise/config.hpp"
#include "noticewise/models.hpp"

namespace noticewise {

class AiServiceError : public std::runtime_error {
public:
    AiServiceError(const std::string& message, int status_code)
        : std::runtime_error(message), status_code_(status_code) {}

    [[nodiscard]] int status_code() const noexcept { return status_code_; }

private:
    int status_code_;
};

struct HttpClientResponse {
    int status_code = 0;
    std::string body;
    bool timed_out = false;
    bool network_error = false;
};

/// Abstract HTTPS transport for dependency injection and deterministic unit testing.
class IHttpsTransport {
public:
    virtual ~IHttpsTransport() = default;
    [[nodiscard]] virtual HttpClientResponse post_json(
        const std::string& host,
        const std::string& path,
        const std::string& api_key,
        const std::string& json_body,
        int timeout_seconds
    ) = 0;
};

/// Create a reusable OpenSSL-backed HTTPS transport (shares SSL_CTX across calls).
[[nodiscard]] std::shared_ptr<IHttpsTransport> create_openssl_transport();

/// Build prompt pair (system_instruction, user_prompt) with <UNTRUSTED_NOTICE_TEXT> isolation.
[[nodiscard]] std::pair<std::string, std::string> build_analysis_prompts(
    std::string_view notice_text,
    std::string_view language
);

[[nodiscard]] std::pair<std::string, std::string> build_qa_prompts(
    std::string_view notice_text,
    std::string_view question,
    std::string_view language
);

class GeminiService {
public:
    GeminiService(Config config, std::shared_ptr<IHttpsTransport> transport);

    [[nodiscard]] NoticeAnalysis analyze_notice(
        std::string_view notice_text,
        std::string_view language,
        int page_count = 1
    ) const;

    [[nodiscard]] AskAnswer ask_question(
        std::string_view notice_text,
        std::string_view question,
        std::string_view language
    ) const;

private:
    [[nodiscard]] JsonValue invoke_json(
        const std::string& system_instruction,
        const std::string& user_prompt
    ) const;

    Config config_;
    std::shared_ptr<IHttpsTransport> transport_;
};

}  // namespace noticewise
