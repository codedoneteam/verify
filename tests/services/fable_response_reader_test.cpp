#include "services/fable_response_reader.hpp"

#include <stdexcept>
#include <string>
#include <string_view>

#include <boost/json.hpp>

#include "models/stage.hpp"
#include "services/evidence_registry.hpp"
#include "support/json_builders.hpp"
#include "support/provider_replies.hpp"
#include "support/test.hpp"
#include "support/thrown.hpp"

namespace {

using mini_test::expect_eq;
using verify::json::items;
using verify::json::member;
using verify::json::text_member;
using verify::json::Value;
using verify::models::Stage;
using verify::services::EvidenceRegistry;
using verify::services::FableResponseReader;
using verify::test_support::document_citation_block;
using verify::test_support::fable_reply;
using verify::test_support::fable_reply_without_hits;
using verify::test_support::failure_of;
using verify::test_support::fetch_result_block;
using verify::test_support::kFactsUrl;
using verify::test_support::parse;
using verify::test_support::with_block;

/// The registry entry of `url`; a source that is not there is a defect of the test or the reader.
Value entry_of(const EvidenceRegistry& registry, std::string_view url) {
    const Value entries = registry.to_json();
    for (const Value& entry : items(entries)) {
        if (text_member(entry, "url") == url) {
            return entry;
        }
    }
    throw std::logic_error("no evidence entry for " + std::string(url));
}

/// A response whose content is `blocks`, and which reports no usage.
Value response_with(std::string_view blocks) {
    return parse(
        std::string(R"({"stop_reason":"end_turn","content":)") + std::string(blocks) + "}");
}

/// A response whose only content is a web search that came back with the error `code`.
Value search_error_response(std::string_view code) {
    return response_with(
        R"([{"type":"web_search_tool_result","tool_use_id":"s","content":{"type":"web_search_tool_result_error","error_code":)" +
        boost::json::serialize(boost::json::string(code)) + "}}]");
}

/// A response whose only content is a web fetch that came back with the error `code`.
Value fetch_error_response(std::string_view code) {
    return response_with(
        R"([{"type":"web_fetch_tool_result","content":{"type":"web_fetch_tool_result_error","error_code":)" +
        boost::json::serialize(boost::json::string(code)) + "}}]");
}

TEST_CASE("FableResponseReader: read appends the text of every text block to the report") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);

    reader.read(
        response_with(R"([{"type":"text","text":"first"},{"type":"text","text":"second"}])"));
    reader.read(response_with(R"([{"type":"text","text":"third"}])"));

    expect_eq(reader.report(), "first\nsecond\nthird\n", "report");
}

TEST_CASE("FableResponseReader: read sums the usage of all responses") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);
    const Value response = parse(
        R"({"content":[],"usage":{"server_tool_use":{"web_search_requests":2},"input_tokens":100,"output_tokens":50}})");

    reader.read(response);
    reader.read(response);

    expect_eq(reader.usage().web_searches, 4U, "searches");
    expect_eq(reader.usage().input_tokens, 200U, "input tokens");
    expect_eq(reader.usage().output_tokens, 100U, "output tokens");
}

TEST_CASE("FableResponseReader: read refuses a response without a content array") {
    const char* const responses[] = {
        "{}", R"({"content":"x"})", R"({"content":null})", R"({"content":{}})"};

    for (const char* text : responses) {
        EvidenceRegistry registry;
        FableResponseReader reader(Stage::Critique, registry);

        const auto failure = failure_of([&] { reader.read(parse(text)); });

        expect_eq(failure.code, "INVALID_RESPONSE", text);
    }
}

TEST_CASE("FableResponseReader: read reports a failure with the stage it was made for") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);

    const auto failure = failure_of([&] { reader.read(parse("{}")); });

    expect_eq(static_cast<int>(failure.stage), static_cast<int>(Stage::Critique), "stage");
}

TEST_CASE("FableResponseReader: read records the hits of a search with their snippet and age") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);

    reader.read(response_with(
        R"([{"type":"web_search_tool_result","tool_use_id":"s1","content":[
            {"type":"web_search_result","url":"https://example.org/a","title":"A","snippet":"about a","page_age":"2 days"}]}])"));

    const Value entry = entry_of(registry, "https://example.org/a");
    expect_eq(text_member(entry, "title"), "A", "title");
    expect_eq(text_member(entry, "page_age_reported_by_search"), "2 days", "page age");
    expect_eq(member(entry, "observed_via"), parse(R"(["web_search_result"])"), "observed via");
    expect_eq(
        member(items(member(entry, "excerpts")).at(0), "text"),
        Value("about a"),
        "snippet as excerpt");
}

TEST_CASE("FableResponseReader: read counts a search that found nothing as successful") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);

    reader.read(fable_reply_without_hits());

    expect_eq(reader.successful_searches(), 1U, "successful searches");
    expect_eq(registry.to_json().size(), 0U, "no sources");
}

TEST_CASE("FableResponseReader: read counts searches by their id") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);

    reader.read(fable_reply("one", "s1"));
    reader.read(fable_reply("two", "s1"));
    expect_eq(reader.successful_searches(), 1U, "the same id twice");
    reader.read(fable_reply("three", "s2"));

    expect_eq(reader.successful_searches(), 2U, "a second id");
}

TEST_CASE("FableResponseReader: read refuses a web search that returned an error") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);

    const auto failure = failure_of([&] {
        reader.read(response_with(
            R"([{"type":"web_search_tool_result","tool_use_id":"s","content":{"type":"web_search_tool_result_error","error_code":"unavailable"}}])"));
    });

    expect_eq(failure.code, "WEB_SEARCH_FAILED", "code");
    expect_eq(reader.successful_searches(), 0U, "no successful search");
}

TEST_CASE("FableResponseReader: read refuses every other error of a web search, naming its code") {
    const char* const codes[] = {
        "too_many_requests",
        "invalid_tool_input",
        "query_too_long",
        "request_too_large",
        "unavailable",
    };

    for (const char* code : codes) {
        EvidenceRegistry registry;
        FableResponseReader reader(Stage::Critique, registry);

        const auto failure = failure_of([&] { reader.read(search_error_response(code)); });

        expect_eq(failure.code, "WEB_SEARCH_FAILED", code);
        expect_eq(
            std::string(failure.what()),
            std::string("Native Web Search returned an error: ") + code,
            code);
    }
}

TEST_CASE(
    "FableResponseReader: read repeats the error code of a search only when it is an identifier") {
    const std::string codes[] = {
        "",
        "Too Many Requests",
        "UNAVAILABLE",
        "with\nnewline",
        "sentence, with punctuation",
        std::string(41, 'a')};

    for (const std::string& code : codes) {
        EvidenceRegistry registry;
        FableResponseReader reader(Stage::Critique, registry);

        const auto failure = failure_of([&] { reader.read(search_error_response(code)); });

        expect_eq(
            std::string(failure.what()), "Native Web Search returned an error", code);
    }
}

TEST_CASE("FableResponseReader: read counts a search that the cap refused and goes on") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);

    reader.read(with_block(
        fable_reply(),
        parse(
            R"({"type":"web_search_tool_result","tool_use_id":"s2","content":{"type":"web_search_tool_result_error","error_code":"max_uses_exceeded"}})")));

    expect_eq(reader.refused_searches(), 1U, "refused");
    expect_eq(reader.successful_searches(), 1U, "the search before the refusal still counts");
}

TEST_CASE("FableResponseReader: read does not count a refused search as a successful one") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);

    reader.read(search_error_response("max_uses_exceeded"));
    reader.read(search_error_response("max_uses_exceeded"));

    expect_eq(reader.refused_searches(), 2U, "refused");
    expect_eq(reader.successful_searches(), 0U, "successful");
}

TEST_CASE("FableResponseReader: read refuses a search hit of an unexpected kind") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);

    const auto failure = failure_of([&] {
        reader.read(response_with(
            R"([{"type":"web_search_tool_result","tool_use_id":"s","content":[{"type":"surprise"}]}])"));
    });

    expect_eq(failure.code, "WEB_SEARCH_FAILED", "code");
}

TEST_CASE("FableResponseReader: read refuses a search result that cannot be told from another") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);

    const auto failure = failure_of(
        [&] { reader.read(response_with(R"([{"type":"web_search_tool_result","content":[]}])")); });

    expect_eq(failure.code, "INVALID_RESPONSE", "code");
}

TEST_CASE("FableResponseReader: read records fetched text with the time it was retrieved") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);

    reader.read(with_block(
        parse(R"({"content":[]})"),
        fetch_result_block("https://example.org/doc", "Doc", "Document text")));

    const Value entry = entry_of(registry, "https://example.org/doc");
    expect_eq(text_member(entry, "title"), "Doc", "title");
    expect_eq(text_member(entry, "retrieved_at"), "2026-12-03T00:00:00Z", "retrieved at");
    expect_eq(text_member(entry, "access_level"), "fetched_text_excerpt", "access level");
    expect_eq(
        text_member(items(member(entry, "excerpts")).at(0), "text"), "Document text", "excerpt");
}

TEST_CASE("FableResponseReader: read records a fetched document without text as a document") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);

    reader.read(response_with(
        R"([{"type":"web_fetch_tool_result","content":{"type":"web_fetch_result","url":"https://example.org/doc.pdf",
            "content":{"type":"document","title":"PDF","source":{"type":"base64","data":"AAAA"}}}}])"));

    const Value entry = entry_of(registry, "https://example.org/doc.pdf");
    expect_eq(text_member(entry, "access_level"), "fetched_document", "access level");
    expect_eq(items(member(entry, "excerpts")).size(), 0U, "no excerpt");
}

TEST_CASE("FableResponseReader: read notes a page that could not be fetched and goes on") {
    const char* const codes[] = {
        "url_not_accessible",
        "url_not_allowed",
        "unsupported_content_type",
        "content_too_large",
        "url_too_long",
        "url_not_in_prior_context",
        "invalid_tool_input",
        "max_uses_exceeded",
    };

    for (const char* code : codes) {
        EvidenceRegistry registry;
        FableResponseReader reader(Stage::Critique, registry);

        reader.read(response_with((
            std::string(
                R"([{"type":"web_fetch_tool_result","content":{"type":"web_fetch_tool_result_error","error_code":")") +
            code + R"("}}])")));

        expect_eq(reader.unavailable_documents().size(), 1U, code);
        expect_eq(reader.unavailable_documents().at(0).as_string(), code, code);
    }
}

TEST_CASE("FableResponseReader: read refuses a fetch error that is not about one page") {
    const char* const codes[] = {"unavailable", "too_many_requests", "", "URL_NOT_ACCESSIBLE"};

    for (const char* code : codes) {
        EvidenceRegistry registry;
        FableResponseReader reader(Stage::Critique, registry);

        const auto failure = failure_of([&] {
            reader.read(response_with((
                std::string(
                    R"([{"type":"web_fetch_tool_result","content":{"type":"web_fetch_tool_result_error","error_code":")") +
                code + R"("}}])")));
        });

        expect_eq(failure.code, "WEB_FETCH_FAILED", code);
    }
}

TEST_CASE("FableResponseReader: read names the code of a fetch error that it refuses") {
    struct Case {
        const char* code;
        const char* message;
    };
    const Case cases[] = {
        {"too_many_requests",
         "Native Web Fetch returned a service or protocol error: too_many_requests"},
        {"unavailable", "Native Web Fetch returned a service or protocol error: unavailable"},
        {"", "Native Web Fetch returned a service or protocol error"},
        {"URL_NOT_ACCESSIBLE", "Native Web Fetch returned a service or protocol error"},
    };

    for (const Case& test : cases) {
        EvidenceRegistry registry;
        FableResponseReader reader(Stage::Critique, registry);

        const auto failure = failure_of([&] { reader.read(fetch_error_response(test.code)); });

        expect_eq(std::string(failure.what()), test.message, test.code);
    }
}

TEST_CASE("FableResponseReader: read refuses a fetch result of an unexpected kind") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);

    const auto failure = failure_of([&] {
        reader.read(
            response_with(R"([{"type":"web_fetch_tool_result","content":{"type":"surprise"}}])"));
    });

    expect_eq(failure.code, "WEB_FETCH_FAILED", "code");
}

TEST_CASE("FableResponseReader: read refuses an explicit error of any other server tool") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);

    const auto failure = failure_of([&] {
        reader.read(response_with(
            R"([{"type":"code_execution_tool_result","content":{"type":"code_execution_tool_result_error"}}])"));
    });

    expect_eq(failure.code, "SERVER_TOOL_FAILED", "code");
}

TEST_CASE(
    "FableResponseReader: read ignores tool results without an error and blocks of other kinds") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);

    reader.read(response_with(
        R"([{"type":"code_execution_tool_result","content":{"type":"code_execution_result"}},
            {"type":"thinking","thinking":"..."},
            {"type":"server_tool_use","id":"x","name":"web_search","input":{}},
            {"type":"tool_use","id":"y","name":"z","input":{}}])"));

    expect_eq(reader.report(), "", "report");
    expect_eq(registry.to_json().size(), 0U, "no sources");
}

TEST_CASE("FableResponseReader: read records a web citation as a source with its cited text") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);

    reader.read(fable_reply());

    const Value entry = entry_of(registry, kFactsUrl);
    expect_eq(
        member(entry, "observed_via"),
        parse(R"(["web_search_result","native_citation"])"),
        "observed via");
    expect_eq(
        text_member(items(member(entry, "excerpts")).at(0), "text"), "Eight planets", "cited text");
}

TEST_CASE("FableResponseReader: read ignores a web citation that names no URL") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);

    reader.read(response_with(
        R"([{"type":"text","text":"t","citations":[{"type":"web_search_result_location","title":"T","cited_text":"c"}]}])"));

    expect_eq(registry.to_json().size(), 0U, "no sources");
}

TEST_CASE("FableResponseReader: read puts a deduplicated native citation after its text block") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);

    reader.read(response_with(
        R"([{"type":"text","text":"Первая проверка.","citations":[)"
        R"({"type":"web_search_result_location","url":"https://example.org/facts"},)"
        R"({"type":"web_search_result_location","url":"https://example.org/facts"},)"
        R"({"type":"other","url":"https://example.org/unknown"}]},)"
        R"({"type":"text","text":"Вторая проверка."}])"));

    expect_eq(
        reader.report(),
        "Первая проверка.\nNative source: https://example.org/facts\nВторая проверка.\n",
        "citation follows its own block");
    expect_eq(registry.to_json().size(), 1U, "one native source");
}

TEST_CASE("FableResponseReader: read resolves a document citation through the fetched document") {
    const char* const kinds[] = {"char_location", "page_location", "content_block_location"};

    for (const char* kind : kinds) {
        EvidenceRegistry registry;
        FableResponseReader reader(Stage::Critique, registry);
        reader.read(with_block(
            parse(R"({"content":[]})"),
            fetch_result_block("https://example.org/doc", "Doc", "Document text")));

        reader.read(response_with(
            (std::string(R"([{"type":"text","text":"t","citations":[{"type":")") + kind +
             R"(","document_index":0,"document_title":"Doc","cited_text":"text"}]}])")));

        const Value entry = entry_of(registry, "https://example.org/doc");
        expect_eq(items(member(entry, "excerpts")).size(), 2U, kind);
        expect_eq(text_member(entry, "access_level"), "fetched_text_excerpt", kind);
    }
}

TEST_CASE("FableResponseReader: read ignores a document citation that does not match a document") {
    struct Case {
        const char* label;
        const char* citation;
    };
    const Case cases[] = {
        {"other title",
         R"({"type":"char_location","document_index":0,"document_title":"Other","cited_text":"x"})"},
        {"no title", R"({"type":"char_location","document_index":0,"cited_text":"x"})"},
        {"index past the documents",
         R"({"type":"char_location","document_index":1,"document_title":"Doc","cited_text":"x"})"},
        {"negative index",
         R"({"type":"char_location","document_index":-1,"document_title":"Doc","cited_text":"x"})"},
        {"index not a number",
         R"({"type":"char_location","document_index":"0","document_title":"Doc","cited_text":"x"})"},
    };

    for (const Case& test : cases) {
        EvidenceRegistry registry;
        FableResponseReader reader(Stage::Critique, registry);
        reader.read(with_block(
            parse(R"({"content":[]})"),
            fetch_result_block("https://example.org/doc", "Doc", "Document text")));

        reader.read(response_with(
            (std::string(R"([{"type":"text","text":"t","citations":[)") + test.citation + "]}]")));

        expect_eq(
            items(member(entry_of(registry, "https://example.org/doc"), "excerpts")).size(),
            1U,
            test.label);
    }
}

TEST_CASE("FableResponseReader: read does not resolve a document citation before any fetch") {
    EvidenceRegistry registry;
    FableResponseReader reader(Stage::Critique, registry);

    reader.read(with_block(parse(R"({"content":[]})"), document_citation_block(0, "Doc", "text")));

    expect_eq(registry.to_json().size(), 0U, "no sources");
}

}  // namespace
