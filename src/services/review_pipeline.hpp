#pragma once

#include <chrono>
#include <functional>
#include <string>

#include "models/config.hpp"
#include "models/review_input.hpp"
#include "models/stage.hpp"
#include "services/astra_stage.hpp"
#include "services/fable_stage.hpp"
#include "services/http_post.hpp"
#include "services/post_request.hpp"

namespace verify::services {

/// The review of one answer, in three stages:
///
///  1. Claude critiques the answer: it searches the web for the facts of the question, reads the
///     sources and checks every claim of the answer against them;
///  2. OpenAI arbitrates between the answer and the critique, and writes the final answer;
///  3. every link of that answer is checked against the sources that were actually seen.
///
/// Any failure ends the review: nothing is retried, no other model takes over, and a partial
/// result is never presented as a checked one.
class ReviewPipeline {
public:
    /// Called with each stage as it starts.
    using StageObserver = std::function<void(models::Stage)>;
    /// Source of the time that the models are told as `as_of`.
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

    /// Runs the review on the calling thread and returns the final answer.
    ///
    /// @throws models::Failure naming the stage and the code that ended the review.
    [[nodiscard]] std::string review(
        const models::ReviewInput& input, const StageObserver& on_stage) const;

private:
    models::Config config_;
    FableStage fable_;
    AstraStage astra_;
    Clock clock_;
};

}  // namespace verify::services
