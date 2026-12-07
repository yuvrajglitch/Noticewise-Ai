#include <csignal>
#include <iostream>

#include "noticewise/config.hpp"
#include "noticewise/gemini_service.hpp"
#include "noticewise/http_server.hpp"

int main() {
    std::signal(SIGPIPE, SIG_IGN);
    const noticewise::Config config = noticewise::load_config(".env");
    auto transport = noticewise::create_openssl_transport();
    noticewise::NoticeWiseApp app(config, std::move(transport));
    return noticewise::run_http_server(app, config);
}
