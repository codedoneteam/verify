#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "support/scoped_env.hpp"

namespace verify::test_support {

/// The environment the configuration loader reads, in a known state: both API keys set to fixed
/// fake values, the prompts directory set, and every optional variable removed. Whatever a test
/// changes is restored, and the variables of the developer's shell never leak in.
class LoaderEnvironment {
public:
    explicit LoaderEnvironment(const std::filesystem::path& prompts_directory);
    ~LoaderEnvironment();

    LoaderEnvironment(const LoaderEnvironment&) = delete;
    LoaderEnvironment& operator=(const LoaderEnvironment&) = delete;
    LoaderEnvironment(LoaderEnvironment&&) = delete;
    LoaderEnvironment& operator=(LoaderEnvironment&&) = delete;

    /// Sets a variable until the environment is destroyed; std::nullopt removes it.
    void set(const std::string& name, std::optional<std::string> value);

private:
    std::vector<std::unique_ptr<ScopedEnv>> scoped_;
};

}  // namespace verify::test_support
