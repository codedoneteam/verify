#include "application.hpp"

#include <istream>
#include <memory>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

#include "server/stdio_server.hpp"
#include "services/http_post.hpp"
#include "services/provider_log.hpp"

namespace verify {
namespace {

/// The transport to use: the injected one, or else `http_post` that writes to the log file.
services::PostFunction transport(const models::Config& config, services::PostFunction injected) {
    if (injected) {
        return injected;
    }
    const auto log = std::make_shared<const services::ProviderLog>(
        config.log_file,
        std::vector<std::string>{config.anthropic_key, config.openai_key},
        config.rates);
    return [log](const services::PostRequest& request) {
        return services::http_post_with_log(request, *log);
    };
}

}  // namespace

Application::Application(const models::Config& config, services::PostFunction post)
    : pipeline_(config, transport(config, std::move(post))),
      jobs_(pipeline_, services::JobStore::kDefaultWait, config.poll_wait),
      review_answer_(jobs_),
      get_review_(jobs_),
      rpc_(review_answer_, get_review_) {}

void Application::run(std::istream& in, std::ostream& out) {
    server::StdioServer server(in, out, [this](const std::string& frame, bool oversized) {
        return rpc_.handle_frame(frame, oversized);
    });
    server.run();
}

}  // namespace verify
