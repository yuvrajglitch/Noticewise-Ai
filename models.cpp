#include "noticewise/models.hpp"

namespace noticewise {

bool is_valid_language(std::string_view lang) noexcept {
    return lang == "en" || lang == "hi";
}

JsonValue to_json(const NoticeAnalysis& analysis) {
    JsonValue::Array deadlines;
    for (const auto& d : analysis.deadlines) {
        JsonValue::Object item;
        item["label"] = d.label;
        item["date_text"] = d.date_text;
        item["source_quote"] = d.source_quote ? JsonValue(*d.source_quote) : JsonValue(nullptr);
        deadlines.emplace_back(std::move(item));
    }

    JsonValue::Array actions;
    for (const auto& a : analysis.actions) {
        JsonValue::Object item;
        item["id"] = a.id;
        item["task"] = a.task;
        item["source_quote"] = a.source_quote ? JsonValue(*a.source_quote) : JsonValue(nullptr);
        actions.emplace_back(std::move(item));
    }

    auto to_str_array = [](const std::vector<std::string>& items) {
        JsonValue::Array arr;
        for (const auto& s : items) arr.emplace_back(s);
        return arr;
    };

    JsonValue::Object obj;
    obj["title"] = analysis.title;
    obj["summary"] = analysis.summary;
    obj["category"] = analysis.category;
    obj["language"] = analysis.language;
    obj["deadlines"] = std::move(deadlines);
    obj["actions"] = std::move(actions);
    obj["required_documents"] = to_str_array(analysis.required_documents);
    obj["eligibility"] = analysis.eligibility;
    obj["fees"] = analysis.fees;
    obj["contact_info"] = analysis.contact_info;
    obj["warnings"] = to_str_array(analysis.warnings);
    obj["needs_verification"] = to_str_array(analysis.needs_verification);
    obj["source_text"] = analysis.source_text;
    obj["page_count"] = analysis.page_count;
    obj["disclaimer"] = analysis.disclaimer;
    return JsonValue(std::move(obj));
}

JsonValue to_json(const AskAnswer& ans) {
    JsonValue::Object obj;
    obj["answer"] = ans.answer;
    obj["grounded"] = ans.grounded;
    obj["source_quote"] = ans.source_quote ? JsonValue(*ans.source_quote) : JsonValue(nullptr);
    obj["disclaimer"] = ans.disclaimer;
    return JsonValue(std::move(obj));
}

}  // namespace noticewise
