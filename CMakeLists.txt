cmake_minimum_required(VERSION 3.20)
project(verify VERSION 3.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
find_package(Boost 1.81 CONFIG REQUIRED)
find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(CURL REQUIRED IMPORTED_TARGET libcurl>=7.85)

add_library(verify_warnings INTERFACE)
target_compile_options(verify_warnings INTERFACE
    -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wold-style-cast
    -Wnon-virtual-dtor -Woverloaded-virtual)

add_library(verify_core
    src/application.cpp
    src/json/access.cpp
    src/json/boost_json_impl.cpp
    src/text/log_text.cpp
    src/models/evidence_entry.cpp
    src/models/evidence_origin.cpp
    src/models/provider.cpp
    src/models/rates.cpp
    src/models/review_input.cpp
    src/models/role.cpp
    src/models/stage.cpp
    src/dto/discover_result.cpp
    src/dto/get_review_request.cpp
    src/dto/initialize_request.cpp
    src/dto/initialize_result.cpp
    src/dto/job_status_result.cpp
    src/dto/json_rpc_reply.cpp
    src/dto/json_rpc_request.cpp
    src/dto/protocol_version.cpp
    src/dto/review_answer_request.cpp
    src/dto/server_info.cpp
    src/dto/tool_call_request.cpp
    src/dto/tool_result.cpp
    src/dto/tools_list_result.cpp
    src/endpoints/discover_endpoint.cpp
    src/endpoints/get_review_endpoint.cpp
    src/endpoints/initialize_endpoint.cpp
    src/endpoints/json_rpc_endpoint.cpp
    src/endpoints/ping_endpoint.cpp
    src/endpoints/review_answer_endpoint.cpp
    src/endpoints/tools_list_endpoint.cpp
    src/services/open_ai_stage.cpp
    src/services/claude_stream_assembler.cpp
    src/services/config_loader.cpp
    src/services/deep_seek_stage.cpp
    src/services/gemini_stage.cpp
    src/services/gemini_stream_assembler.cpp
    src/services/curl_global.cpp
    src/services/evidence_registry.cpp
    src/services/fable_response_reader.cpp
    src/services/fable_stage.cpp
    src/services/final_url_check.cpp
    src/services/http_error.cpp
    src/services/http_post.cpp
    src/services/job_store.cpp
    src/services/open_ai_stream_assembler.cpp
    src/services/provider_log.cpp
    src/services/provider_records.cpp
    src/services/read_usage.cpp
    src/services/request_id.cpp
    src/services/responses_answer.cpp
    src/services/review_pipeline.cpp
    src/services/sse_decoder.cpp
    src/services/url_validator.cpp
    src/server/stdio_server.cpp)
target_include_directories(verify_core PUBLIC src)
target_link_libraries(verify_core PUBLIC Boost::headers PkgConfig::CURL Threads::Threads
    PRIVATE verify_warnings)

add_executable(verify src/main.cpp)
target_link_libraries(verify PRIVATE verify_core verify_warnings)

enable_testing()
add_executable(verify-tests
    tests/support/main.cpp
    tests/support/await_job.cpp
    tests/support/cerr_capture.cpp
    tests/support/endpoint_stand.cpp
    tests/support/fake_post.cpp
    tests/support/file_lines.cpp
    tests/support/gate.cpp
    tests/support/gated_post.cpp
    tests/support/json_builders.cpp
    tests/support/loader_environment.cpp
    tests/support/messages.cpp
    tests/support/provider_replies.cpp
    tests/support/request_inspection.cpp
    tests/support/review_script.cpp
    tests/support/scoped_current_path.cpp
    tests/support/scoped_env.cpp
    tests/support/temp_dir.cpp
    tests/support/test_config.cpp
    tests/support/thrown.cpp
    tests/support/tool_results.cpp
    tests/application_test.cpp
    tests/text/blank_test.cpp
    tests/text/identifier_test.cpp
    tests/text/log_text_test.cpp
    tests/json/access_test.cpp
    tests/models/evidence_entry_test.cpp
    tests/models/evidence_origin_test.cpp
    tests/models/provider_test.cpp
    tests/models/rate_card_test.cpp
    tests/models/rates_test.cpp
    tests/models/review_input_test.cpp
    tests/models/role_test.cpp
    tests/models/stage_test.cpp
    tests/models/usage_test.cpp
    tests/dto/discover_result_test.cpp
    tests/dto/get_review_request_test.cpp
    tests/dto/initialize_request_test.cpp
    tests/dto/initialize_result_test.cpp
    tests/dto/job_status_result_test.cpp
    tests/dto/json_rpc_reply_test.cpp
    tests/dto/json_rpc_request_test.cpp
    tests/dto/protocol_version_test.cpp
    tests/dto/review_answer_request_test.cpp
    tests/dto/server_info_test.cpp
    tests/dto/tool_call_request_test.cpp
    tests/dto/tool_result_test.cpp
    tests/dto/tools_list_result_test.cpp
    tests/endpoints/get_review_endpoint_test.cpp
    tests/endpoints/initialize_endpoint_test.cpp
    tests/endpoints/json_rpc_endpoint_test.cpp
    tests/endpoints/review_answer_endpoint_test.cpp
    tests/services/open_ai_stage_test.cpp
    tests/services/claude_stream_assembler_test.cpp
    tests/services/config_loader_test.cpp
    tests/services/deep_seek_stage_test.cpp
    tests/services/gemini_stage_test.cpp
    tests/services/gemini_stream_assembler_test.cpp
    tests/services/evidence_registry_test.cpp
    tests/services/fable_response_reader_test.cpp
    tests/services/fable_stage_test.cpp
    tests/services/final_url_check_test.cpp
    tests/services/http_error_test.cpp
    tests/services/http_post_test.cpp
    tests/services/job_store_test.cpp
    tests/services/open_ai_stream_assembler_test.cpp
    tests/services/provider_log_test.cpp
    tests/services/provider_records_test.cpp
    tests/services/read_usage_test.cpp
    tests/services/request_id_test.cpp
    tests/services/review_pipeline_test.cpp
    tests/services/sse_decoder_test.cpp
    tests/services/url_validator_test.cpp
    tests/server/stdio_server_test.cpp)
target_include_directories(verify-tests PRIVATE tests)
target_link_libraries(verify-tests PRIVATE verify_core verify_warnings)
add_test(NAME verify-tests COMMAND verify-tests)
set_tests_properties(verify-tests PROPERTIES TIMEOUT 120)
