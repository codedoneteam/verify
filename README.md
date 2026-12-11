# Verify 3.1.0

**DeepSeek, Gemini and Claude Fable independently critique a ChatGPT answer. Astra checks the facts and writes the final answer, taking the available critiques into account.**

Verify is a native MCP server written in C++20. It connects to ChatGPT Business. The tunnel client starts Verify as a child process and passes JSON-RPC to it over STDIO. The official tunnel client is installed separately.

## 1. How it works

```text
ChatGPT: question → answer → ?
                 ↓
Verify:  DeepSeek, Gemini and Claude critique the original answer in parallel
                 ↓
         Astra takes the available critiques into account and writes the final answer
                 ↓
ChatGPT: the available critiques from DeepSeek, Gemini and Claude, and Astra's final answer (final_answer)
```

DeepSeek, Gemini and Claude receive the same question, answer, context and date. Claude Fable uses its own web search and effort `low` (standard speed). DeepSeek uses its built-in web search. Gemini builds a query, receives the results of DeepSeek's external search and uses them in its critique; Gemini 3.5 Flash-Lite works without built-in search. Astra runs its own search, takes the available critiques into account and answers the original question. Verify outputs the critiques unchanged in separate sections, followed by Astra's answer. Verify does not check the links in the texts against source registries; the models are expected to verify facts and cite sources.

On the first failure of DeepSeek, Gemini, Claude or Astra, Verify automatically retries that stage once within the same job; Gemini repeats the whole stage, including the search. A retry may incur an extra charge. After the second failure the critique is left out of the result; if Astra is unavailable, the available critiques are returned without a final answer. If all critiques are unavailable, the error `ALL_CRITIQUES_FAILED` is returned. Parallel calls finish before the work continues.

## 2. System requirements

- Linux (Debian 13 or Ubuntu 24.04 recommended) or macOS with compatible libraries and Bash. A real local build has been verified only on Debian x86-64 with GCC 14.2. Windows is not supported natively; a Linux environment can be used on it, but WSL has not been tested.
- C++20, CMake >= 3.20, Ninja, pkg-config, Boost.JSON >= 1.81, libcurl >= 7.85 with TLS, a POSIX environment.
- Python 3 is needed only for the additional STDIO test, not to run Verify.
- Outbound HTTPS access to the internet and to the Anthropic, DeepSeek, Google and OpenAI APIs.
- ChatGPT Business Standard, permission to add your own MCP servers, and access to Secure MCP Tunnel in the relevant workspace.
- The official OpenAI `tunnel-client`, installed. A custom MCP server needs no domain, TLS certificates, public IP or inbound ports.

The models require the corresponding API access and quotas. Requests to the DeepSeek and OpenAI APIs are billed separately from ChatGPT Business. The availability of the model, its tools and the tunnel must be checked in your own accounts.

## 3. Building

On Debian/Ubuntu:

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build pkg-config \
  libboost-dev libboost-json-dev libcurl4-openssl-dev ca-certificates unzip
```

On macOS (untested): install Xcode Command Line Tools and Homebrew, then:

```bash
brew install cmake ninja pkg-config boost curl
export PKG_CONFIG_PATH="$(brew --prefix curl)/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
```

Unpack the archive into a directory without spaces or special characters (a limitation of the tunnel launch script):

```bash
unzip Verify-3.1.0.zip
cd verify-final
chmod +x build.sh run-verify.sh tunnel.sh
./build.sh
./build/verify --version
```

The expected version is `Verify 3.1.0`. `build.sh` compiles the executable, runs CTest and, if Python is available, the STDIO smoke test. In the tests the API requests are replaced by a simulation; no keys and no paid requests are needed. If necessary, you can build by hand:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
```

## 4. Keys and configuration

Create the local files:

```bash
cp verify.env.example verify.env
cp tunnel.env.example tunnel.env
chmod 600 verify.env tunnel.env
```

Open `verify.env` in a local editor and fill in the keys:

```bash
ANTHROPIC_API_KEY='YOUR_ANTHROPIC_KEY'
CLAUDE_MODEL='claude-fable-5-2'
OPENAI_API_KEY='YOUR_OPENAI_KEY'
DEEPSEEK_API_KEY='YOUR_DEEPSEEK_KEY'
GEMINI_API_KEY='YOUR_GEMINI_KEY'
GEMINI_MODEL='gemini-3.5-flash-lite'
DEEPSEEK_MODEL='deepseek-v4-pro'
DEEPSEEK_WEB_SEARCH=true
OPENAI_LUNA_MODEL='gpt-6.2-astra'
VERIFY_STAGE_TIMEOUT_SECONDS=1800
VERIFY_LOG_FILE='verify.log'
# VERIFY_POLL_WAIT_SECONDS=100
```

Keys are created on the providers' platforms. [OpenAI Platform](https://platform.openai.com/api-keys) · [DeepSeek Platform](https://platform.deepseek.com/api_keys)

- `CLAUDE_MODEL` selects the Claude model (default `claude-fable-5-2`); search and effort `low` are enabled.
- `GEMINI_MODEL` and `DEEPSEEK_MODEL` select the critics. The defaults are `gemini-3.5-flash-lite` and `deepseek-v4-pro`.
- `DEEPSEEK_WEB_SEARCH` must be `true`. External search for Gemini uses the DeepSeek Search API and may be billed separately.
- `OPENAI_LUNA_MODEL` selects the synthesis model. The default is `gpt-6.2-astra` (Astra assembles the result) in standard mode with `reasoning.effort=low`. The `LUNA_*_USD_PER_MTOK` pairs set its price; by default this is Astra's standard rate, $8 and $40. For compatibility the setting name `OPENAI_LUNA_MODEL` and the stage code `luna` have been kept.
- `VERIFY_STAGE_TIMEOUT_SECONDS` sets a separate limit for each model call (60–86400 seconds, default 1800). The first MCP call waits up to 30 seconds. `VERIFY_POLL_WAIT_SECONDS` sets the wait time inside `get_review` (1–100 seconds, default 100).
- The input size is limited to 200,000 UTF-8 bytes each for the question and the answer, and to 100 context messages with a total of up to 400,000 bytes. The MCP line limit is 2 MiB.
- `VERIFY_LOG_FILE` sets the path of the log. Astra's cost is estimated at the standard rate; check the DeepSeek and Gemini rates in the provider's billing.

The `.env` files contain trusted Bash assignments: do not put executable commands in them and do not obtain them from untrusted sources. Do not publish secrets or copy them into a chat. `run-verify.sh` reads `verify.env`, removes the tunnel control key variables and starts Verify; `tunnel.sh` reads only `tunnel.env` and keeps the model keys out of the parent process.

## 5. Installing Secure MCP Tunnel

1. Download a supported official `tunnel-client` for your OS and architecture: <https://github.com/openai/tunnel-client/releases/latest>. On macOS you can use `brew install openai/tools/tunnel-client` (check in the documentation that the formula is available).
2. Put the executable on your PATH and check `tunnel-client --version` and `tunnel-client help quickstart`.
3. Open the tunnel settings of OpenAI Platform: <https://platform.openai.com/settings/organization/tunnels>. Select the organization, create a private tunnel named `Verify` and link it to the right ChatGPT Business workspace. If the workspace is not shown, check that it is linked to the organization and check the administrator's permissions.
4. Creating or changing a tunnel requires Tunnels Read + Manage; using one requires Tunnels Read + Use. Create a restricted runtime API key with Tunnels Read + Use. Do not use a permanent OpenAI administrative key for the client.
5. In `tunnel.env`, enter the runtime key you were given and the tunnel ID:

```bash
CONTROL_PLANE_API_KEY='YOUR_RUNTIME_API_KEY'
CONTROL_PLANE_TUNNEL_ID='tunnel_...'
```

The tunnel key is used separately from the model keys. Verify needs no OAuth Client Secret, REVIEW_TOKEN or database passwords. Set up access only for a trusted workspace and its users. The tunnel does not provide separate authentication of each end user inside Verify itself.

## 6. Running the tunnel

In the project directory (both configuration files filled in, Verify built):

```bash
./tunnel.sh init
./tunnel.sh doctor
./tunnel.sh run
```

`init` creates a profile `verify` with `sample_mcp_stdio_local` and the absolute `run-verify.sh` command. If a profile with that name already exists, first inspect it and update or create the profile following the hints from `tunnel-client` (do not delete other people's profiles). The equivalent manual commands:

```bash
# The key must already be in the local environment; do not pass it in command arguments.
tunnel-client init --sample sample_mcp_stdio_local --profile verify \
  --tunnel-id "$CONTROL_PLANE_TUNNEL_ID" --mcp-command "$PWD/run-verify.sh"
tunnel-client doctor --profile verify --explain
tunnel-client run --profile verify --health.listen-addr 127.0.0.1:8080
```

Do not start `run-verify.sh` by hand in another terminal: the client starts the MCP process itself. Leave `./tunnel.sh run` running. The client's local diagnostics, if enabled: `http://127.0.0.1:8080/ui`, `/healthz`, `/readyz`. This is the tunnel-client's own local service port, not an inbound public port of Verify. If the port is taken, set another loopback port as described in the tunnel-client help. Press Ctrl+C to stop. Do not run several clients with the same tunnel ID: the STDIO job state is not shared between processes. The script sets `MCP_STDIO_FAILURE_POLICY=exit`, so that an unexpected death of the process is visible instead of being masked by a restart.

### Autostart and restart on a Linux server (systemd)

Verify is not started by systemd; the tunnel is: `tunnel-client` itself starts `run-verify.sh` as a child process (STDIO). So one service is needed, `verify-tunnel.service`: it brings up the tunnel, and the tunnel brings up Verify. A ready-made hardened unit is in `.agents/skills/server-deploy/assets/verify-tunnel.service`: it runs `./tunnel.sh run` as the user `verify` and creates the state and log directories itself.

Installation on the server (as root; the tunnel profile has already been created by `./tunnel.sh init` as the service user):

```bash
cp verify-tunnel.service /etc/systemd/system/
systemctl daemon-reload
systemctl enable --now verify-tunnel
```

`enable` turns on autostart. The service starts when the VM boots, once the network is up (`After=network-online.target`), and restarts after any exit, 15 seconds later, with no limit on the number of attempts: after a VM reboot or a network outage it comes back by itself, and ChatGPT gets the same tunnel, so the plugin does not have to be added again. The other things the VM has to bring up: swap from `/etc/fstab` (on a 1 GB VM the project cannot be built without it), `logrotate.timer` (rotation of `verify.log`) and time synchronization (TLS needs an accurate clock).

**How to restart Verify** (after editing `verify.env` or the prompts, after a new binary or a new unit: all of these are read only at start), on the server as root:

```bash
ss -Htnp state established | grep '"verify"' | grep ':443'      # empty: no review is running
systemctl restart verify-tunnel                                  # restarts both the tunnel and Verify
systemctl is-active verify-tunnel; curl -s 127.0.0.1:8080/readyz # after 15-20 seconds: active and ready
journalctl -u verify-tunnel -n 30 --no-pager                     # if not
```

Verify's jobs live only in memory, so a restart or a reboot interrupts a running review: do them when the first command prints nothing. Do not kill the `verify` process and do not start `run-verify.sh` by hand. `systemctl stop verify-tunnel` stops the service for good, `systemctl start verify-tunnel` brings it back. If the service does not come up (`systemctl status` shows `activating (auto-restart)`), the cause is in `journalctl -u verify-tunnel -n 50`: most often `Verify startup error` naming the wrong variable in `verify.env`. While you fix the file, stop the service, otherwise it will try every 15 seconds; it has no `failed` state.

**How to reboot the VM:** `reboot` on the server. Nothing has to be started afterwards: in a minute or two `systemctl is-active verify-tunnel` will show `active` and `/readyz` will answer `ready`. In Codex the same is done by the commands of the skill `.agents/skills/server-deploy`: `deploy.sh restart`, `deploy.sh reboot` (both check by themselves that no review is running) and `deploy.sh autostart` (checks what comes up at boot).

## 7. Adding Verify to ChatGPT Business Standard

1. Make sure `tunnel.sh run` is running and the client's diagnostics show it is ready. Sign in to the right **ChatGPT Business** workspace that is allowed to add custom MCP servers. If necessary, the owner/administrator must enable the relevant capability.
2. Open <https://chatgpt.com/plugins>, click `+` and **Add custom MCP server**. The names of the items may differ in the interface.
3. Enter the settings:

   | Field | Value |
   |---|---|
   | Name | Verify |
   | Description | Parallel critiques by DeepSeek, Gemini and Claude and a final answer by Astra |
   | Connection | Tunnel |
   | Tunnel | ID of the tunnel you created, `tunnel_...` |
   | Authentication | No authentication — only for a trusted private tunnel |

4. Confirm the risk warning and click **Create as a plugin**. If the tunnel does not appear in the list, make sure that the current ChatGPT workspace is the one that is linked, and that the plugin's creator has Tunnels Read + Use. If the Tunnel mode is missing altogether, check that the feature is available and that your account has the rights.
5. Check that the two tools are discovered: `review_answer` and `get_review`. When moving from Verify 3.0, update the description/list of tools if ChatGPT has cached the old schema; reinstall your own plugin if necessary. In the workspace, allow its use only to the users who need it.
6. Open Settings → Personalization → Custom Instructions (in the right workspace, if the settings allow it). Copy the text of `prompts/chatgpt.txt` in full. If global instructions are unavailable, use the instructions of a suitable workspace or add them in the chat itself. If necessary, select/mention `@Verify` in the chat.
7. Ask an ordinary question, wait for the answer and send exactly `?`. ChatGPT should call `review_answer` once; on `pending` it should use `get_review`. On `completed` it should show the available individual critiques and Astra's answer, if one was received in `final_answer`. On `failed` it should show the stage and the reason. An example test question: "How many planets are there in the Solar System?" This is a paid check.

The `?` command is a convention of the ChatGPT custom instructions, not a system-wide keyboard hook. The model must have access to the plugin and may ask for confirmation of a paid call. Verify does not receive the full history automatically: ChatGPT passes the available question, answer and necessary context. Verbatim accuracy, or access to hidden links and to earlier messages that are not available, cannot be guaranteed. The server cannot send a push message to a closed or inactive chat on its own.

## 8. MCP contract

`review_answer` accepts these parameters:

```json
{
  "question": "The user's question",
  "answer": "ChatGPT's answer",
  "context": [{"role": "user", "content": "A necessary earlier message"}],
  "context_complete": true,
  "request_id": "operation-unique-id"
}
```

`question` and `answer` are required. The context is optional, and the only roles are `user` and `assistant`; the current answer must not be part of it: it is passed in the separate field `answer`, and repeating it in the context only doubles the paid input. The code checks for exact matches and long verbatim inclusions, but cannot guarantee that the answer is not paraphrased. `request_id` is optional; for a repeated delivery use the same ID and the same parameters. `as_of` is added by the server in UTC.

The first call waits up to 30 seconds. If the work is still going on, it returns `pending` with the job ID:

```json
{"status":"pending","job_id":"...","stage":"fable_critique","retry_after_seconds":0,"elapsed_seconds":30,"message":"…"}
```

`fable_critique` stands for the preparation of the parallel critiques and the Claude stage.

`get_review` accepts only `{"job_id":"..."}` and waits for the job to finish for up to `VERIFY_POLL_WAIT_SECONDS`. On `pending` the next call can be made immediately. `elapsed_seconds` shows how long the job has been running. On completion:

```json
{"status":"completed","job_id":"...","stage":"validation","final_answer":"## DeepSeek critique\n\n...\n\n## Gemini critique\n\n...\n\n## Claude critique\n\n...\n\n## Astra's final answer\n\n..."}
```

On failure:

```json
{"status":"failed","job_id":"...","stage":"fable_critique","error":{"stage":"fable_critique","code":"WEB_SEARCH_FAILED","message":"..."}}
```

The state is in `structuredContent`; the text MCP result contains the final text or the status JSON. `get_review` does not call the models. Deduplication of an active job with the same input, and of a repeated `request_id`, works within one process and the saved record. An ID must not be reused with different input data. There is one active review request per process. Up to eight jobs are kept in memory, for up to 24 hours from the start (expired completed records are cleaned up on access), and new jobs displace old ones. A restart or exit of the process loses the jobs, including their IDs; exactly-once delivery across restarts is not promised. ChatGPT cannot always poll until completion within a single turn; in that case save the ID in the chat and continue with `get_review` at the next `?`. A new MCP job is not created automatically; a single failed stage may be retried once inside the current job.

Secure MCP Tunnel gives 120 seconds per request, including the queue and delivery of the response. Long polling reduces the number of calls while the models run the review. This is Verify's own job mechanism, not a full implementation of MCP Tasks. MCP STDIO implements discovery, initialization, `ping`, `tools/list`, `tools/call` and notifications without a reply; the whole protocol, cancellation and full asynchronous notifications are not implemented.

## 9. Prompts

The prompts, in Russian, are kept out of the C++ code in `prompts/`:

- `deepseek_critique.txt`, `gemini_critique.txt` and `claude_critique.txt` define the independent critique.
- `complete.txt` defines the final answer that takes the available critiques into account, the fact-checking and the marking of uncertainty. Verify passes each critic's sources as a separate list and adds the headings itself.
- `chatgpt.txt` holds the ChatGPT custom instructions.

When started through `run-verify.sh`, these files are loaded. When started directly from another directory, set `VERIFY_PROMPTS_DIR=/absolute/path/prompts`. Restart the tunnel client after changing the prompts, but only after the active jobs have finished. The approved technical specification is kept in `TECHNICAL_SPEC_RU.md` with a note on its implementation.

## 10. Diagnostics

| Symptom | Action |
|---|---|
| `Missing environment` | Fill in the local key files and start through the scripts. |
| `Missing prompt file` | Check the `prompts` folder and the path. |
| The tunnel is not visible in ChatGPT | Check the workspace link, Tunnels Read + Use and the rights for custom MCP. |
| `HTTP_401`/`HTTP_403` | Check the key of the corresponding API and the permissions for the model/search. |
| `HTTP_429` | Check quotas and limits; Verify retries a failed stage once. An exhausted OpenAI quota (`insufficient_quota`) is shown by Verify as `CREDIT_EXHAUSTED`. |
| `HTTP_400` | The provider rejected the request. The message names the error type, for example `invalid_request_error`; Verify does not keep the text of the provider's message. If the request used to go through, check the balance and limits (see `CREDIT_EXHAUSTED`). |
| `CREDIT_EXHAUSTED` | The provider account has run out of credit or quota. Check the provider's billing and start the review again. The refusal comes before the model is started. |
| `STREAM_ERROR` | The provider sent an error event in the response stream. Its type is given in the message and in the log, for example `overloaded_error` (overload): the `Verify failure` line in `journalctl -u verify-tunnel`. The call and the automatic retry of the stage may be billed; a new review can be started manually. |
| `TOKEN_LIMIT` / `INCOMPLETE_RESPONSE` | The provider did not finish the stage; the result is not presented as verified. |
| `Unknown or expired job ID` | The job has expired, been displaced, or the process was restarted; do not repeat the paid review automatically. |
| `pending` | Continue with `get_review` using the same ID; do not call `review_answer` again. |

### The `verify.log` log

Each request to Anthropic, DeepSeek, Gemini or OpenAI adds one JSON line to `verify.log`.

```json
{"time":"2026-12-04T13:33:50.210Z","provider":"DeepSeek","stage":"deepseek_critique","status":200,"elapsed_ms":12300,"outcome":"ok","reason":"completed","input_tokens":1234,"output_tokens":567,"web_searches":2}
```

- `status` is the HTTP status of the response (`0` if no response began: no connection). A response with `200` may end with an error inside the stream (`code` is `STREAM_ERROR`), and a stream cut off by a timeout or a broken connection keeps the status `200` (`code` is `TIMEOUT` or `HTTP_TRANSPORT`): the request was accepted and is most likely billed.
- `reason` is, for a success, the stop reason (`completed`, `incomplete: …` for DeepSeek and OpenAI; `STOP` for Gemini; `search_completed` for the external search), and for an error the provider's own message, or, if there was none, Verify's message.
- `error_type` is the provider's error type or code; `code` is Verify's failure code (the same one ChatGPT sees, see the table above); `request_id` is the request identifier from the provider's headers (`x-request-id` for OpenAI), which is what you quote to support.
- `input_tokens`, `output_tokens`, `web_searches` are the request's consumption according to the provider (reasoning tokens are included in the output). For a failure this is whatever the stream managed to report before it broke off: a timeout, a broken connection, an error event or a corrupted stream; for DeepSeek and OpenAI on `response.incomplete` and `response.failed` it is the consumption according to the last event. DeepSeek counts the search queries that returned results.
- `cost_usd` is an estimate of the request's cost in US dollars, to the millionth: tokens at the prices per million plus searches at the price per thousand (for the prices and the rules for choosing them see §4). It is an estimate at the requested tier with flat prices. It does not take into account tier switches or surcharges for very long requests (for example, with a very long context), so check it against the billing: OpenAI Platform (Usage). The field is present when the estimated cost is known and non-zero. For DeepSeek requests check the provider's billing.
- The other fields without a value, and zero counters, are not written to the line. The total by stage and by answer is computed with ordinary `jq`, for example `jq -s 'group_by(.stage) | map({stage: .[0].stage, usd: (map(.cost_usd // 0) | add)})' verify.log`.

The question, the answer, the context and the keys do not go into the log. The provider's message is cut to 500 bytes, control characters are replaced with spaces, and keys (the values from `verify.env` and anything that looks like `sk-…`) are replaced with `[redacted]`. A provider may still quote a part of the request in the text of an error, so the file is created with owner-only permissions (`umask 077`) and belongs to whoever runs the server. If the file cannot be written to, Verify reports that once on stderr and keeps working: the log must not break a review. The file is opened for every write, so it can be rotated with ordinary `logrotate` without signals.

Diagnostics of the stages, durations, search counters, tokens and error codes are written to stderr. The `Verify failure` line contains the stage, the code and the duration of the stage in seconds, and, for a provider error, also the error type (`overloaded_error`, `rate_limit_exceeded` and similar identifiers); the text of the provider's message is not logged and does not reach the result. stdout is reserved for MCP. The texts of questions, the keys and the bodies of HTTP error responses are not logged by Verify (only the provider's error message, cleaned of keys and truncated, goes into `verify.log`); take the logs of tunnel-client and of the providers into account separately. Calls may be billed even on an error or a timeout. The cost is not limited by an artificial monetary budget. Do not run paid tests unless you are ready for the costs of the DeepSeek, Gemini and Claude critiques and the OpenAI synthesis.

## 11. Security and limitations

The application is meant for your own trusted workspace, without separate authorization of each user. Do not make the tunnel publicly available: any permitted user can start a paid review. `No authentication` means that there is no additional OAuth in Verify, not that the server is open to the public. The review data is sent to Anthropic, DeepSeek, Google and OpenAI. Do not pass passwords, medical or other confidential data without the appropriate permission. `store=false` at OpenAI is not equivalent to a guarantee of zero retention. TLS is verified by libcurl, and redirects to other hosts are not allowed. Without evidence an answer cannot be considered true automatically; agreement between the models does not guarantee factual accuracy. Verify does not check the links in answers against source registries and does not guarantee that they are reliable. The addresses that enter the registries of search sources are checked when they are added; the substantive checking of sources is done by the models.

## 12. Contents and testing

```text
verify-final/
├── CMakeLists.txt
├── README.md
├── TECHNICAL_SPEC_RU.md
├── TEST-RESULTS.txt
├── build.sh
├── run-verify.sh
├── tunnel.sh
├── verify.env.example
├── tunnel.env.example
├── .clang-format, .clang-tidy # style and static analysis (skill cpp-code-style)
├── prompts/                   # prompts: deepseek_critique, gemini_critique, complete, chatgpt
├── src/                       # each directory is a package with a same-named namespace verify::<package>
│   ├── main.cpp               # main only
│   ├── application.{hpp,cpp}  # wires the pipeline, the job store, the endpoints and the transport
│   ├── version.hpp            # version number
│   ├── models/                # domain types: Config, ReviewInput, Stage, Failure, JobStatus…
│   ├── dto/                   # MCP and JSON-RPC messages: requests and results, from_json/to_json
│   ├── endpoints/             # method and tool handlers, the JSON-RPC router
│   ├── services/              # the Gemini + DeepSeek + OpenAI pipeline, SSE, the source registry, jobs, HTTP
│   ├── server/                # the STDIO transport
│   ├── json/                  # Boost.JSON access and the single build of its implementation
│   └── text/                  # small text functions
└── tests/                     # mirror src/: tests/<package>/<unit>_test.cpp
    ├── support/               # runner, network and time fakes, helpers
    └── stdio_smoke.py         # STDIO smoke test
```

Dependencies run one way: `endpoints` → `dto` → `models`, `endpoints` → `services` → `models`, `server` → `endpoints`. The models know nothing about JSON or HTTP.

The tests are run through CTest (`ctest --test-dir build`) or directly: `./build/verify-tests` accepts `--list`, `--filter TEXT` (a substring of a name of the form "unit: behavior"), `--shuffle[=SEED]` and `-v`. In the tests the request to the providers is replaced by a scripted fake, so no keys and no paid calls are needed.

The archive contains the source code, without a binary, build artifacts or secrets. The results of real local tests are in `TEST-RESULTS.txt`. Paid requests to DeepSeek and OpenAI, a real connection through tunnel-client and ChatGPT Business, and operation on macOS and ARM64 have not been verified in this environment. It still has to be checked separately how the real APIs behave with streams and continuations, that the child STDIO process persists between calls, and the quality of the answers on a set of real tasks.

## 13. Official documentation

Checked on 03.12.2026:

- [Secure MCP Tunnel](https://developers.openai.com/api/docs/guides/secure-mcp-tunnels)
- [tunnel-client](https://github.com/openai/tunnel-client)
- [Connecting a custom MCP](https://developers.openai.com/api/docs/guides/custom-mcp-server)
- [DeepSeek Responses API](https://api-docs.deepseek.com/guides/responses_api/)
- [GPT-6.2 Astra](https://developers.openai.com/api/docs/models/gpt-6.2-astra)
- [OpenAI Fast](https://developers.openai.com/api/docs/guides/fast-mode)
- [OpenAI reasoning settings](https://developers.openai.com/api/docs/guides/deployment-checklist)

**Verify — Generate. Critique. Verify. Refine.**

### Gemini

Gemini is connected through `GEMINI_API_KEY`; `GEMINI_MODEL` selects the model (default `gemini-3.5-flash-lite`). Gemini builds a search query and receives the results of the external DeepSeek Search API; the text of the critique and the sources are passed to Astra for fact-checking. The availability of the model and of the free quotas depends on the account and on Google's terms. Google may use the content of free-tier requests to improve its products. Check Google's current [prices and terms](https://ai.google.dev/gemini-api/docs/pricing); DeepSeek Search may be billed separately. If Gemini or the search fails after a retry, its critique is skipped.
