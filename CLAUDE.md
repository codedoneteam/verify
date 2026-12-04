# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

Verify 3.1.0 is a native C++20 MCP server that independently re-checks a ChatGPT answer. When the user sends exactly `???` in ChatGPT Business, ChatGPT calls the `review_answer` tool, which runs **Claude Fable (research, blind to the answer) → Claude Fable (critique) → OpenAI Astra (arbitration) → URL validation** and returns one short, sourced answer. Transport is newline-delimited JSON-RPC over STDIO: OpenAI's official `tunnel-client` (Secure MCP Tunnel) spawns `run-verify.sh` as a child process. No Docker, database or HTTP listener.

`README.md` (install, tunnel, ChatGPT setup, MCP contract, limits, troubleshooting) and `TECHNICAL_SPEC_RU.md` (the approved requirements) are the source of truth for intended behaviour. `TEST-RESULTS.txt` is a dated report of an earlier run (Linux, GCC) and says that nothing has been run against the real APIs, tunnel or ChatGPT; that is still true.

## Commands

Needs CMake ≥ 3.20, **Ninja** (`build.sh` hardcodes `-G Ninja`), pkg-config, Boost ≥ 1.81 (headers only) and libcurl ≥ 7.85. On this Mac `ninja` is not on PATH, so `./build.sh` fails at configure ("unable to find a build program corresponding to Ninja"): `brew install ninja`, or prefix `PATH=/Applications/CLion.app/Contents/bin/ninja/mac/aarch64:$PATH`. Builds and passes on macOS arm64 (AppleClang 17, Homebrew Boost 1.90, system libcurl 8.7.1) and with Homebrew GCC 16 (`-DCMAKE_CXX_COMPILER=/opt/homebrew/bin/g++-16`), without a warning from either; README/TEST-RESULTS list macOS/ARM64 as untested, and the README's Debian GCC 14 has not been tried. GCC warns about every member a designated initializer leaves out unless it has a default of its own, hence the `{}` in `EvidenceRegistry::Observation`.

```bash
./build.sh                                  # Release build in ./build, ctest, then the STDIO smoke test
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
./build/verify-tests --filter ReviewInput   # one unit; also --list, --shuffle[=SEED], -v
python3 tests/stdio_smoke.py build/verify   # run from the repo root so prompts/ resolves
./build/verify --version                    # "Verify 3.1.0"

# Free manual probe (discovery never calls a model); dummy keys are fine:
printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"tools/list"}' | ANTHROPIC_API_KEY=x OPENAI_API_KEY=x ./build/verify
```

- Tests are one executable, `verify-tests`, on the vendored runner `tests/support/test.hpp` (a byte-for-byte copy of the skill's `mini_test.hpp`; do not edit it). Names read `<unit>: <behavior>`, so `--filter <unit>` selects a unit; a filter that matches nothing exits 2. CTest sees the whole suite as one test with a 120 s timeout.
- Style and lint follow the skills in `.claude/skills/` (`cpp-code-style`, `cpp-testing`): `.clang-format` and `.clang-tidy` are in the root, warnings are `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wold-style-cast -Wnon-virtual-dtor -Woverloaded-virtual`. Neither clang tool is installed; `pip install clang-format clang-tidy` into a venv works (use `xargs`, not an unquoted shell variable, to pass the file list in zsh). Pip's clang-tidy needs the macOS SDK spelled out: `--extra-arg-before=-isysroot$(xcrun --show-sdk-path) --extra-arg-before=-isystem$(xcrun --show-sdk-path)/usr/include/c++/v1`, with `-p` pointing at a build dir (`CMAKE_EXPORT_COMPILE_COMMANDS` is on).
- The suite is clean under ASan+UBSan and TSan (Debug build with `-DCMAKE_CXX_FLAGS=-fsanitize=...` and `-DCMAKE_EXE_LINKER_FLAGS=-fsanitize=...`).
- No formatter/linter/CI config runs automatically. Two directories are CLion's, not the project's: `cmake-build-debug/` and `.idea/`; the scripts need `build/verify`.
- Real runs: copy `verify.env.example` → `verify.env` and `tunnel.env.example` → `tunnel.env` (Bash-sourced, so assignments only), then `./tunnel.sh init|doctor|run`. The tunnel client launches `run-verify.sh`, which sources `verify.env`, sets `VERIFY_PROMPTS_DIR` and execs `build/verify`; don't start it by hand alongside the tunnel. `tunnel.sh` also requires a repo path with no spaces or shell-special characters.
- **A real `review_answer` is paid** (two max-effort Fable passes with web search, plus Astra, up to 128k output tokens each). Don't make real calls unless asked; the tests use a scripted fake instead of the network.

## Architecture

Every directory under `src/` is a package with a namespace of the same name (`verify::<package>`); headers directly in `src/` are in `verify`. Dependencies run one way, and the greps in the skill's "Структура проекта" section must print nothing:

- `models/`: domain types, no JSON or HTTP. `ReviewInput` is a class whose constructor enforces every size limit and the independence rule, so an invalid one cannot exist. `Failure` (stage + code) and `InvalidInput` are the domain errors.
- `dto/`: the MCP/JSON-RPC boundary, each type with `from_json`/`to_json`: the JSON-RPC envelope, the tool arguments and results, the tool schema (`tools_list_result.cpp`), protocol versions.
- `endpoints/`: one handler per method or tool. `JsonRpcEndpoint` validates the envelope and the protocol version and routes; `ReviewAnswerEndpoint` and `GetReviewEndpoint` call the job store and turn its answer into a tool result.
- `services/`: everything with logic or I/O: `ReviewPipeline`, `FableStage` (+ `FableResponseReader`), `AstraStage`, `EvidenceRegistry`, `require_known_urls`, `JobStore`, `load_config`, `http_post` (libcurl), `decode_sse` (+ one assembler per provider).
- `server/`: `StdioServer`, the transport; it knows nothing about JSON.
- `json/` and `text/`: leaf helpers. `json/access.hpp` has the forgiving accessors `member/text/text_member/items/unsigned_number` (missing or wrong-typed gives an empty value); `json/boost_json_impl.cpp` is only `#include <boost/json/src.hpp>`, which is why CMake needs just the Boost headers.
- `application.cpp` wires it all and is the only place that does; `main.cpp` holds only `main`.

**Request flow.** `StdioServer` reads one line (2 MiB cap) → `JsonRpcEndpoint::handle_frame` → endpoint. `review_answer` → `JobStore::start` (dedupe by content or `request_id`, `std::async` a `ReviewPipeline::review`, wait up to 10 s) returns `completed`, `failed` or `pending{job_id, stage, retry_after_seconds}`; `get_review` → `JobStore::poll`, which never calls a model. The wait-then-poll design exists because the tunnel has a documented 120 s per-request deadline. Jobs are in memory only: at most 8 kept, 24 h expiry, one running review at a time, lost on restart. `JobStore` has no locking: only the stdin-loop thread touches it; only the review runs on a worker thread (progress via an `atomic<Stage>`).

**Pipeline** (`ReviewPipeline::review`), sharing one `EvidenceRegistry` keyed by exact URL string:
1. `FableStage` research: input is `question`, `context`, `context_complete`, `as_of` and **no `answer`**.
2. `FableStage` critique: adds `answer`, `independent_report` and the registry so far.
3. `AstraStage` via the OpenAI Responses API, no tools: gets everything plus the final registry.
4. `require_known_urls`: every http(s) URL in Astra's text must be an exact registry key, else `UNVERIFIED_URL` and nothing is returned.

`FableStage` streams the Anthropic Messages API with native `web_search` and `web_fetch`. On `pause_turn` it re-posts the assistant blocks verbatim plus the container id (≤ 64 API responses per stage, one per-stage deadline). A stage only succeeds if a real search happened (`usage.server_tool_use.web_search_requests > 0` *and* at least one `web_search_tool_result`); a successful search with zero hits is allowed.

**MCP surface.** Two protocol generations: legacy (2025-03-26 / 06-18 / 11-25, with `initialize`) and 2026-07-28, where the version arrives in each request's `params._meta["io.modelcontextprotocol/protocolVersion"]`, `server/discover` replaces `initialize`, and results carry `resultType:"complete"`. Tool-level problems are results with `isError:true`; only an unknown tool name is a JSON-RPC error. Notifications get no reply.

## Deliberate constraints (don't "fix" these)

- Fail fast: any error becomes `Failure{stage, code}` and the job `failed`. No retries, no fallback model, no partial results, no silent truncation of oversized input.
- The research stage must never see ChatGPT's answer: `ReviewInput` rejects assistant context that echoes it, and the shared input of `ReviewPipeline` has no `answer`.
- Request parameters are fixed by the spec and asserted in the tests: `effort=max`, 128000 max output tokens, `stream=true`, no `max_uses` on the tools, Astra `store=false` and no tools.
- stdout is for MCP replies only. stderr gets stage, timing, token counts and error codes, never question text, keys or provider error bodies (a test checks this). The smoke test asserts empty stderr.
- `http_post` is HTTPS-only with TLS verification, no redirects and no proxy. Endpoints are hardcoded in the stage classes, so the only seam for faking providers is the `PostFunction` handed to `ReviewPipeline`/`Application`; time has seams too (`ReviewPipeline::Clock`, `JobStore::Clock`). Not covered by the unit tests, because they need a real TLS server: the redirect, TLS-verification and timeout settings of `http_post`.
- `run-verify.sh` unsets the tunnel credentials and `tunnel.sh` unsets the model keys; keep that separation.

## Edits that must change together

- Version `3.1.0`: `src/version.hpp`, `CMakeLists.txt`, `tests/stdio_smoke.py`, plus the three docs. CMake's version is not injected into the code.
- Tool names/schema: `dto/tools_list_result.cpp` + the argument parsing in `dto/review_answer_request.cpp` / `get_review_request.cpp` + the routing in `endpoints/json_rpc_endpoint.cpp` + README §8 + `prompts/chatgpt.txt` and its byte-identical copy `chatgpt-instructions.txt` + the smoke test. ChatGPT caches tool schemas, so a changed schema means re-adding the plugin.
- Evidence and URL rules (`evidence_registry.cpp`, `final_url_check.cpp`) ↔ `prompts/astra.txt` (which tells Astra to link only exact registry URLs as plain Markdown links).
- Model and tool-type defaults: `services/config_loader.cpp`, `verify.env.example`, README §4, and `models/config.hpp`/`tests/support/test_config.cpp`. `FableStage` adds `response_inclusion:"full"` by lexicographic comparison of the tool-type string (`>= "web_search_20260318"`).
- Limits are named constants next to their code (`models/review_input.hpp`, `services/*_stage.cpp`, `job_store.cpp`, `evidence_registry.cpp`, `server/stdio_server.hpp`) and are documented in README §4 and §8.
- Prompts are read once at startup by `load_config`: restart the tunnel client after editing them, once no job is running.

## Code style

The code follows `.claude/skills/cpp-code-style` and the tests follow `.claude/skills/cpp-testing`: 4 spaces, 100 columns, one class per file named after it (`OpenAiStreamAssembler` → `open_ai_stream_assembler.hpp`), `snake_case` functions, `kPascalCase` constants, `///` on every public declaration, no out-parameters, `[[nodiscard]]` on values that matter. Run `clang-format` over what you touch (never over `tests/support/test.hpp`); the skill's structure checks and `clang-tidy` are clean, and `.clang-tidy` documents the three checks it turns off. Raw JSON literals in tests may exceed 100 columns, since the formatter cannot split them. New tests mirror the source tree (`tests/<package>/<unit>_test.cpp`), use fakes from `tests/support/` (`FakePost`, `Gate`, `ManualClock`, `EndpointStand`, `ScopedEnv`, `TempDir`, `CerrCapture`), never sleep, and expect literals, not values computed by the code under test. Identifiers and comments are English; README, the spec and the prompts are Russian.
