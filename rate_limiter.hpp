#pragma once

#include <chrono>
#include <cstddef>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>

namespace noticewise {

/// Thread-safe sliding-window per-client rate limiter.
class RateLimiter {
public:
    RateLimiter(std::size_t max_requests, int window_seconds)
        : max_requests_(max_requests), window_seconds_(window_seconds) {}

    [[nodiscard]] bool allow(const std::string& client_key) {
        std::lock_guard<std::mutex> lock(mu_);
        const auto now = std::chrono::steady_clock::now();
        const auto cutoff = now - std::chrono::seconds(window_seconds_);
        auto& bucket = buckets_[client_key];
        while (!bucket.empty() && bucket.front() <= cutoff) {
            bucket.pop_front();
        }
        if (bucket.size() >= max_requests_) {
            return false;
        }
        bucket.push_back(now);
        return true;
    }

    void reset() {
        std::lock_guard<std::mutex> lock(mu_);
        buckets_.clear();
    }

private:
    std::size_t max_requests_;
    int window_seconds_;
    std::mutex mu_;
    std::unordered_map<std::string, std::deque<std::chrono::steady_clock::time_point>> buckets_;
};

}  // namespace noticewise
