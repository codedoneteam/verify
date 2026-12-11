#pragma once

#include <chrono>
#include <functional>
#include <string>

#include "models/config.hpp"
#include "models/review_input.hpp"
#include "models/stage.hpp"
#include "services/deep_seek_stage.hpp"
#include "services/fable_stage.hpp"
#include "services/gemini_stage.hpp"
#include "services/http_post.hpp"
#include "services/open_ai_stage.hpp"
#include "services/post_request.hpp"

namespace verify::services {



class ReviewPipeline {
public:

    using StageObserver = std::function<void(models::Stage)>;

    using Clock = std::function<std::chrono::system_clock::time_point()>;

    explicit ReviewPipeline(
        models::Config config, PostFunction post = http_post, Clock clock = [] {
            return std::chrono::system_clock::now();
        });

    ReviewPipeline(const ReviewPipeline&) = delete;
    ReviewPipeline& operator=(const ReviewPipeline&) = delete;
    ReviewPipeline(ReviewPipeline&&) = delete;
    ReviewPipeline& operator=(ReviewPipeline&&) = delete;
    ~ReviewPipeline() = default;




    [[nodiscard]] std::string review(
        const models::ReviewInput& input, const StageObserver& on_stage) const;

private:
    models::Config config_;
    FableStage fable_;
    DeepSeekStage deepseek_;
    GeminiStage gemini_;
    OpenAiStage open_ai_;
    Clock clock_;
};

}
