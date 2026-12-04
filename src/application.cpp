#include "application.hpp"

#include <istream>
#include <ostream>
#include <string>
#include <utility>

#include "server/stdio_server.hpp"

namespace verify {

Application::Application(models::Config config, services::PostFunction post)
    : pipeline_(std::move(config), std::move(post)),
      jobs_(pipeline_),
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
