#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "noticewise/json.hpp"

namespace noticewise {

inline constexpr std::string_view kNotSpecifiedEn = "Not specified in the notice.";
inline constexpr std::string_view kNotSpecifiedHi = "नोटिस में निर्दिष्ट नहीं है।";

inline constexpr std::string_view kDisclaimerEn =
    "AI-generated interpretation may contain errors. Always verify critical dates, "
    "fees, and eligibility against the original official notice.";
inline constexpr std::string_view kDisclaimerHi =
    "AI द्वारा तैयार व्याख्या में त्रुटियां हो सकती हैं। कृपया महत्वपूर्ण तिथियां, "
    "शुल्क और पात्रता की पुष्टि मूल आधिकारिक नोटिस से अवश्य करें।";

struct DeadlineItem {
    std::string label;
    std::string date_text;
    std::optional<std::string> source_quote;
};

struct ActionItem {
    std::string id;
    std::string task;
    std::optional<std::string> source_quote;
};

struct NoticeAnalysis {
    std::string title;
    std::string summary;
    std::string category = "General";
    std::string language = "en";
    std::vector<DeadlineItem> deadlines;
    std::vector<ActionItem> actions;
    std::vector<std::string> required_documents;
    std::string eligibility;
    std::string fees;
    std::string contact_info;
    std::vector<std::string> warnings;
    std::vector<std::string> needs_verification;
    std::string source_text;
    int page_count = 1;
    std::string disclaimer;
};

struct AskAnswer {
    std::string answer;
    bool grounded = false;
    std::optional<std::string> source_quote;
    std::string disclaimer;
};

[[nodiscard]] bool is_valid_language(std::string_view lang) noexcept;
[[nodiscard]] JsonValue to_json(const NoticeAnalysis& analysis);
[[nodiscard]] JsonValue to_json(const AskAnswer& ans);

}  // namespace noticewise
