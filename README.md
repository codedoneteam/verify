# Verify 3.1.0

**Независимая критика ответа ChatGPT моделями Fable и Astra с кратким итогом Luna.**

Verify — нативный сервер MCP на C++20. Подключается к ChatGPT Business через официальный OpenAI Secure MCP Tunnel. Не использует Docker, Keycloak, PostgreSQL, Caddy, собственный HTTP-сервер или публичный входящий порт. Tunnel-client запускает Verify как дочерний процесс и передаёт JSON-RPC через STDIO. Официальный клиент туннеля устанавливается отдельно.

## 1. Как работает

```text
ChatGPT: вопрос → ответ → ???
                 ↓
Verify:  Fable и Astra параллельно критикуют исходный ответ
                 ↓
         Luna объединяет обе критики и пишет короткий итог
                 ↓
ChatGPT: объединённая критика и итог (final_answer)
```

Fable и Astra получают одинаковые вопрос, ответ и доступный контекст. Они работают независимо в режиме Fast с усилием `low` по умолчанию. Luna приступает к синтезу после получения обеих критик. Веб-поиск и чтение страниц отключены во всех вызовах. Модели обозначают, какие факты требуют внешней проверки. Verify отклоняет итог, содержащий непроверенную HTTP(S)-ссылку.

При сбое одного критика Verify дожидается завершения уже запущенного вызова второго и возвращает ошибку. Luna запускается только после двух успешных критик. Неудачные платные запросы не повторяются автоматически.

## 2. Системные требования

- Linux (рекомендуется Debian 13 или Ubuntu 24.04) либо macOS с совместимыми библиотеками и Bash. Реальная локальная сборка проверена только на Debian x86-64 с GCC 14.2. Windows нативно не поддерживается; для него можно использовать Linux-среду, но WSL не тестировался.
- C++20, CMake >= 3.20, Ninja, pkg-config, Boost.JSON >= 1.81, libcurl >= 7.85 с TLS, POSIX-среда.
- Python 3 нужен только для дополнительного STDIO-теста, не для выполнения Verify.
- Доступ к интернету по исходящему HTTPS и к платным API Anthropic и OpenAI.
- ChatGPT Business Standard, разрешение на собственные MCP-серверы и доступ к Secure MCP Tunnel в нужной рабочей области.
- Установленный официальный `tunnel-client` OpenAI. Для собственного MCP-сервера не требуются домен, TLS-сертификаты, публичный IP и входящие порты.

Обе модели могут требовать соответствующего API-доступа и квот. ChatGPT Business не включает оплату запросов Anthropic и OpenAI API. Доступность модели, инструментов и туннеля должна быть проверена в ваших аккаунтах.

## 3. Сборка

На Debian/Ubuntu:

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build pkg-config \
  libboost-dev libboost-json-dev libcurl4-openssl-dev ca-certificates unzip
```

На macOS (не тестировалось): установите Xcode Command Line Tools и Homebrew, затем:

```bash
brew install cmake ninja pkg-config boost curl
export PKG_CONFIG_PATH="$(brew --prefix curl)/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
```

Распакуйте архив в каталог без пробелов и специальных символов (ограничение скрипта запуска туннеля):

```bash
unzip Verify-3.1.0.zip
cd verify-final
chmod +x build.sh run-verify.sh tunnel.sh
./build.sh
./build/verify --version
```

Ожидаемая версия `Verify 3.1.0`. `build.sh` компилирует исполняемый файл, запускает CTest и, если Python доступен, STDIO smoke test. Тестовые запросы заменены имитацией API; ключи и платные запросы не нужны. При необходимости можно собрать вручную:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
```

## 4. Ключи и конфигурация

Создайте локальные файлы:

```bash
cp verify.env.example verify.env
cp tunnel.env.example tunnel.env
chmod 600 verify.env tunnel.env
```

Откройте `verify.env` в локальном редакторе и заполните ключи:

```bash
ANTHROPIC_API_KEY='ВАШ_КЛЮЧ_ANTHROPIC'
OPENAI_API_KEY='ВАШ_КЛЮЧ_OPENAI'
CLAUDE_MODEL='claude-fable-5-2'
OPENAI_MODEL='gpt-6.2-astra'
OPENAI_LUNA_MODEL='gpt-6-luna'
VERIFY_STAGE_TIMEOUT_SECONDS=1800
VERIFY_LOG_FILE='verify.log'
# VERIFY_POLL_WAIT_SECONDS=100
# По желанию: CLAUDE_EFFORT, CLAUDE_STAGE_TOKEN_BUDGET и цены
```

Ключи создаются в [Anthropic Console](https://console.anthropic.com/) и [OpenAI Platform](https://platform.openai.com/api-keys).

- `CLAUDE_MODEL` и `OPENAI_MODEL` выбирают критиков Fable и Astra. Они должны поддерживать Fast mode. У Fable `speed=fast` и `output_config.effort=low` по умолчанию. У Astra `service_tier=fast` и `reasoning.effort=low`.
- `OPENAI_LUNA_MODEL` выбирает модель синтеза. По умолчанию `gpt-6-luna` в стандартном режиме с `reasoning.effort=low`.
- `VERIFY_STAGE_TIMEOUT_SECONDS` задаёт отдельный предел каждого вызова модели (60–86400 секунд, по умолчанию 1800). Первый вызов MCP ждёт до 30 секунд. `VERIFY_POLL_WAIT_SECONDS` задаёт время ожидания внутри `get_review` (1–100 секунд, по умолчанию 100).
- `CLAUDE_EFFORT` меняет усилие Fable. `CLAUDE_STAGE_TOKEN_BUDGET` ограничивает число токенов его этапа (1000–1 000 000 000), если задан. Размер входа ограничен 200 000 UTF-8-байтами для вопроса и ответа по отдельности и 100 сообщениями контекста общим объёмом до 400 000 байт. Предел MCP-строки составляет 2 MiB.
- `VERIFY_LOG_FILE` задаёт путь к журналу, по умолчанию `verify.log`. `cost_usd` оценивается по запрошенному тарифу. Для Fable Fast и Astra Fast по умолчанию это $16 за миллион входных и $80 за миллион выходных токенов. Для Luna Standard — $0,10 и $0,50. Пары `CLAUDE_*_USD_PER_MTOK`, `OPENAI_*_USD_PER_MTOK` и `LUNA_*_USD_PER_MTOK` позволяют задать свои цены. Для другой модели без своей пары цен оценка отсутствует.

Файлы `.env` содержат доверенные Bash-присваивания: не добавляйте в них исполняемые команды и не получайте их из непроверенных источников. Не публикуйте секреты, не копируйте их в чат. `run-verify.sh` читает `verify.env`, удаляет переменные ключа управления туннелем и запускает Verify; `tunnel.sh` читает только `tunnel.env` и исключает ключи моделей из родительского процесса.

## 5. Установка Secure MCP Tunnel

1. Скачайте поддерживаемый официальный `tunnel-client` для своей ОС и архитектуры: <https://github.com/openai/tunnel-client/releases/latest>. На macOS можно использовать `brew install openai/tools/tunnel-client` (проверьте доступность формулы в документации).
2. Поместите исполняемый файл в PATH, проверьте `tunnel-client --version` и `tunnel-client help quickstart`.
3. Откройте настройки туннелей OpenAI Platform: <https://platform.openai.com/settings/organization/tunnels>. Выберите организацию, создайте приватный туннель `Verify` и свяжите его с нужной рабочей областью ChatGPT Business. Если рабочая область не отображается, проверьте её связь с организацией и разрешения администратора.
4. Для создания/изменения туннеля требуются Tunnels Read + Manage; для использования — Tunnels Read + Use. Создайте ограниченный runtime API key с Tunnels Read + Use. Не используйте постоянный административный ключ OpenAI для клиента.
5. В `tunnel.env` впишите выданный runtime-ключ и ID туннеля:

```bash
CONTROL_PLANE_API_KEY='ВАШ_RUNTIME_API_KEY'
CONTROL_PLANE_TUNNEL_ID='tunnel_...'
```

Третий ключ предназначен для туннеля, а не для Astra. Для Verify не требуются OAuth Client Secret, REVIEW_TOKEN или пароли БД. Настройте доступ только для доверенной рабочей области и пользователей. Туннель не обеспечивает отдельную аутентификацию каждого конечного пользователя в самом Verify.

## 6. Запуск туннеля

В каталоге проекта (оба файла конфигурации заполнены, Verify собран):

```bash
./tunnel.sh init
./tunnel.sh doctor
./tunnel.sh run
```

`init` создаёт профиль `verify` с `sample_mcp_stdio_local` и абсолютной командой `run-verify.sh`. Если профиль с таким именем уже существует, сначала проверьте его и обновите/создайте профиль по подсказкам `tunnel-client` (не удаляйте чужие профили). Вручную аналогичные команды:

```bash
# Ключ уже должен находиться в локальном окружении; не вводите его в аргументы команд.
tunnel-client init --sample sample_mcp_stdio_local --profile verify \
  --tunnel-id "$CONTROL_PLANE_TUNNEL_ID" --mcp-command "$PWD/run-verify.sh"
tunnel-client doctor --profile verify --explain
tunnel-client run --profile verify --health.listen-addr 127.0.0.1:8080
```

Не запускайте `run-verify.sh` вручную в другом терминале: клиент сам запускает MCP-процесс. Оставьте `./tunnel.sh run` работающим. Локальная диагностика клиента, если включена: `http://127.0.0.1:8080/ui`, `/healthz`, `/readyz`. Это служебный локальный порт tunnel-client, не входящий публичный порт Verify. Если порт занят, задайте другой loopback-порт по справке tunnel-client. Для остановки нажмите Ctrl+C. Не запускайте несколько клиентов с одним tunnel ID: STDIO-состояние задач не общее между процессами. Скрипт выбирает `MCP_STDIO_FAILURE_POLICY=exit`, чтобы неожиданная гибель процесса была видна, а не маскировалась перезапуском.

### Автозапуск и перезапуск на Linux-сервере (systemd)

Verify запускает не systemd, а туннель: `tunnel-client` сам стартует `run-verify.sh` как дочерний процесс (STDIO). Поэтому нужна одна служба, `verify-tunnel.service`: она поднимает туннель, а туннель поднимает Verify. Готовый юнит с изоляцией лежит в `.claude/skills/server-deploy/assets/verify-tunnel.service`: он запускает `./tunnel.sh run` от пользователя `verify` и сам создаёт каталоги состояния и журнала.

Установка на сервере (от root; профиль туннеля уже создан командой `./tunnel.sh init` от пользователя службы):

```bash
cp verify-tunnel.service /etc/systemd/system/
systemctl daemon-reload
systemctl enable --now verify-tunnel
```

`enable` включает автозапуск. Служба стартует при загрузке VM, когда поднялась сеть (`After=network-online.target`), и перезапускается при любом выходе через 15 секунд без ограничения числа попыток: после перезагрузки VM или перебоя в сети она поднимается сама, а ChatGPT получает тот же туннель, плагин заново добавлять не нужно. Остальное, что должна поднять VM: swap из `/etc/fstab` (на VM с 1 ГБ без него не собрать проект), `logrotate.timer` (ротация `verify.log`) и синхронизация времени (для TLS нужны точные часы).

**Как перезапустить Verify** (после правки `verify.env` или промптов, нового бинарника, нового юнита: всё это читается только при старте), на сервере от root:

```bash
ss -Htnp state established | grep '"verify"' | grep ':443'      # пусто: проверка не идёт
systemctl restart verify-tunnel                                  # перезапускает и туннель, и Verify
systemctl is-active verify-tunnel; curl -s 127.0.0.1:8080/readyz # через 15-20 секунд: active и ready
journalctl -u verify-tunnel -n 30 --no-pager                     # если нет
```

Задачи Verify живут только в памяти, поэтому перезапуск и перезагрузка обрывают идущую проверку: делайте их, когда первая команда ничего не печатает. Не убивайте процесс `verify` и не запускайте `run-verify.sh` руками. `systemctl stop verify-tunnel` останавливает службу насовсем, `systemctl start verify-tunnel` возвращает её. Если служба не поднимается (`systemctl status` показывает `activating (auto-restart)`), причина в `journalctl -u verify-tunnel -n 50`: чаще всего `Verify startup error` с названием неверной переменной из `verify.env`. Пока чините файл, остановите службу, иначе она будет пробовать каждые 15 секунд; состояния `failed` у неё нет.

**Как перезагрузить VM:** `reboot` на сервере. Ничего запускать после неё не нужно: через минуту-две `systemctl is-active verify-tunnel` покажет `active`, `/readyz` ответит `ready`. В Claude Code то же делают команды навыка `.claude/skills/server-deploy`: `deploy.sh restart`, `deploy.sh reboot` (оба сами проверяют, что проверка не идёт) и `deploy.sh autostart` (проверка того, что поднимается при загрузке).

## 7. Добавление Verify в ChatGPT Business Standard

1. Убедитесь, что `tunnel.sh run` работает и диагностика клиента показывает готовность. Войдите в нужную рабочую область **ChatGPT Business** с разрешением на добавление собственных MCP. При необходимости владелец/администратор должен включить соответствующую возможность.
2. Откройте <https://chatgpt.com/plugins>, нажмите `+` и **Add custom MCP server**. Названия пунктов могут различаться в интерфейсе.
3. Укажите настройки:

   | Поле | Значение |
   |---|---|
   | Name | Verify |
   | Description | Параллельная критика Fable и Astra с коротким итогом Luna |
   | Connection | Tunnel |
   | Tunnel | ID созданного туннеля `tunnel_...` |
   | Authentication | No authentication — только для доверенного приватного туннеля |

4. Подтвердите предупреждение о рисках и нажмите **Create as a plugin**. Если туннель не появился в списке, убедитесь, что связана именно текущая рабочая область ChatGPT, а создатель плагина обладает Tunnels Read + Use. Если режим Tunnel вообще отсутствует, проверьте доступность функции и права в аккаунте.
5. Проверьте обнаружение двух инструментов: `review_answer` и `get_review`. При переходе с Verify 3.0 обновите описание/список инструментов, если ChatGPT закешировал старую схему; при необходимости переустановите собственный плагин. В рабочей области разрешите использование только нужным пользователям.
6. Откройте Settings → Personalization → Custom Instructions (в нужной рабочей области, если настройки разрешены). Скопируйте текст из `chatgpt-instructions.txt` целиком. Если глобальные инструкции недоступны, используйте инструкции подходящего рабочего пространства или добавьте их в сам чат. При необходимости выберите/упомяните `@Verify` в чате.
7. Задайте обычный вопрос, дождитесь ответа и отправьте ровно `???`. ChatGPT должен вызвать `review_answer` один раз; при `pending` использовать `get_review`. Если получен `completed`, показать только объединённую критику и итог из `final_answer`. Если получен `failed`, показать этап и причину. Пример тестового вопроса: «Сколько планет в Солнечной системе?» Это платная проверка.

Команда `???` — соглашение пользовательских инструкций ChatGPT, не системный глобальный перехват клавиатуры. Модель должна иметь доступ к плагину и может попросить подтверждение платного вызова. Verify не получает полную историю автоматически: ChatGPT передаёт доступный вопрос, ответ и необходимый контекст. Невозможно гарантировать дословность или доступ к скрытым ссылкам и недоступным ранним сообщениям. Сервер не может сам отправить push-сообщение в закрытый/неактивный чат.

## 8. MCP-контракт

`review_answer` принимает параметры:

```json
{
  "question": "Вопрос пользователя",
  "answer": "Ответ ChatGPT",
  "context": [{"role": "user", "content": "Необходимое предыдущее сообщение"}],
  "context_complete": true,
  "request_id": "operation-unique-id"
}
```

`question`, `answer` обязательны. Контекст необязателен, роли только `user` и `assistant`; текущий ответ не должен входить в него: он передаётся отдельным полем `answer`, и его повтор в контексте только удваивает платный вход. Код проверяет точные совпадения и длинные дословные включения, но не способен гарантировать отсутствие пересказа ответа. `request_id` необязателен; для повторной доставки используйте тот же ID и те же параметры. `as_of` добавляется сервером в UTC.

Первый вызов ждёт до 30 секунд. Если работа ещё идёт, он возвращает `pending` с ID задачи:

```json
{"status":"pending","job_id":"...","stage":"fable_critique","retry_after_seconds":0,"elapsed_seconds":30,"message":"…"}
```

`get_review` принимает только `{"job_id":"..."}` и ждёт её завершения до `VERIFY_POLL_WAIT_SECONDS`. При `pending` следующий вызов можно делать сразу. `elapsed_seconds` показывает продолжительность работы задачи. При завершении:

```json
{"status":"completed","job_id":"...","stage":"validation","final_answer":"Объединённая критика и короткий итог"}
```

При ошибке:

```json
{"status":"failed","job_id":"...","stage":"fable_critique","error":{"stage":"fable_critique","code":"WEB_SEARCH_FAILED","message":"..."}}
```

Состояние содержится в `structuredContent`; текстовый MCP-результат содержит финальный текст или JSON статуса. `get_review` не вызывает модели. Дедупликация активной задачи с тем же входом и повторного `request_id` действует в рамках одного процесса и сохранённой записи. Нельзя повторно использовать ID с другими входными данными. Один активный запрос проверки на процесс. В памяти хранятся до восьми задач, до 24 часов от начала (просроченные завершённые записи очищаются при обращении), новые задачи вытесняют старые. Перезапуск или завершение процесса теряет задачи, включая их ID; не обещается exactly-once между перезапусками. ChatGPT не всегда может опрашивать до завершения одной реплики; в этом случае сохраните ID в чате и продолжите `get_review` при следующем `???`. Проверка не перезапускается автоматически.

Secure MCP Tunnel даёт 120 секунд на запрос, включая очередь и доставку ответа. Длительный опрос сокращает число вызовов, пока модели выполняют проверку. Это собственный механизм задач Verify, а не полная реализация MCP Tasks. MCP STDIO реализует обнаружение, инициализацию, `ping`, `tools/list`, `tools/call` и уведомления без ответа; весь протокол, отмена и полноценные асинхронные уведомления не реализованы.

## 9. Промпты

Промпты на русском вынесены из C++ в `prompts/`:

- `claude_critique.txt` и `openai.txt` задают независимую критику Fable и Astra.
- `luna.txt` задаёт объединение критик и короткий итог.
- `chatgpt.txt` — пользовательские инструкции; копия в корне `chatgpt-instructions.txt`.

Файлы прежних версий `fable_research.txt`, `fable_critique.txt` и `astra.txt` не читаются; после обновления их можно удалить.

При запуске через `run-verify.sh` загружаются эти файлы. При прямом запуске из другого каталога укажите `VERIFY_PROMPTS_DIR=/абсолютный/путь/prompts`. Перезапустите tunnel-client после изменения промптов, но только после завершения активных задач. Утверждённое ТЗ сохранено в `TECHNICAL_SPEC_RU.md` с отметкой о реализации.

## 10. Диагностика

| Симптом | Действие |
|---|---|
| `Missing environment` | Заполнить локальные файлы ключей, запускать через скрипты. |
| `Missing prompt file` | Проверить папку `prompts` и путь. |
| Туннель не виден в ChatGPT | Проверить привязку workspace, Tunnels Read + Use и права на custom MCP. |
| `HTTP_401`/`HTTP_403` | Проверить ключ соответствующего API и разрешения модели/поиска. |
| `HTTP_429` | Проверить квоты и лимиты; Verify сам не повторяет запрос. Исчерпанную квоту OpenAI (`insufficient_quota`) Verify показывает как `CREDIT_EXHAUSTED`. |
| `HTTP_400` | Провайдер отклонил запрос. В сообщении указан тип ошибки, например `invalid_request_error`; текст сообщения провайдера Verify не сохраняет. Если запрос раньше проходил, проверьте баланс и лимиты (см. `CREDIT_EXHAUSTED`). |
| `CREDIT_EXHAUSTED` | У аккаунта провайдера закончились кредиты или квота: у Anthropic «credit balance is too low», у OpenAI `insufficient_quota`. Пополните баланс (Anthropic Console → Plans & Billing, OpenAI Platform → Billing) и запустите проверку заново. Отказ приходит до запуска модели. |
| `USAGE_LIMIT_REACHED` | Достигнут лимит расходов организации в Anthropic. Поднимите лимит или дождитесь его сброса (Anthropic Console → Limits) и запустите проверку заново. |
| `STREAM_ERROR` | Провайдер прислал в потоке ответа событие ошибки. Её тип указан в сообщении и в журнале, например `overloaded_error` (перегрузка): строка `Verify failure` в `journalctl -u verify-tunnel`. Вызов может быть тарифицирован; Verify сам не повторяет запрос, проверку можно запустить заново. |
| `TOKEN_LIMIT` / `INCOMPLETE_RESPONSE` | Провайдер не завершил этап; результат не выдаётся как проверенный. |
| `TOKEN_BUDGET_EXCEEDED` | Этап Claude израсходовал бюджет токенов `CLAUDE_STAGE_TOKEN_BUDGET` и не закончил. Поднимите бюджет, понизьте `CLAUDE_EFFORT`. Расход виден в `verify.log`. |
| `UNVERIFIED_URL` | Luna включила явный HTTP(S)-адрес, который Verify не проверял. |
| `Unknown or expired job ID` | Задача истекла, вытеснена или процесс был перезапущен; не повторять платную проверку автоматически. |
| `pending` | Продолжать через `get_review` с тем же ID, не вызывать `review_answer` снова. |

### Журнал `verify.log`

Каждое обращение к Claude или OpenAI, удачное или нет, добавляет в `verify.log` одну строку JSON:

```json
{"time":"2026-12-04T13:19:41.250Z","provider":"Claude","stage":"fable_critique","status":200,"elapsed_ms":133480,"outcome":"ok","reason":"pause_turn","request_id":"req_011C…","input_tokens":1234,"output_tokens":5678,"web_searches":3,"cost_usd":0.266992}
{"time":"2026-12-04T13:21:36.512Z","provider":"Claude","stage":"fable_critique","status":400,"elapsed_ms":312,"outcome":"error","code":"CREDIT_EXHAUSTED","error_type":"invalid_request_error","reason":"Your credit balance is too low to access the Anthropic API. …","request_id":"req_011C…"}
{"time":"2026-12-04T13:51:41.610Z","provider":"Claude","stage":"fable_critique","status":200,"elapsed_ms":1800004,"outcome":"error","code":"TIMEOUT","reason":"Claude transport error: Timeout was reached","request_id":"req_011C…","input_tokens":48210,"output_tokens":1,"web_searches":4,"usage_partial":true,"cost_usd":0.42572}
```

- `status` — HTTP-статус ответа (`0`, если ответ не начинался: нет соединения). Ответ с `200` может закончиться ошибкой внутри потока (`code` — `STREAM_ERROR`), а поток, оборванный тайм-аутом или разрывом связи, сохраняет статус `200` (`code` — `TIMEOUT` или `HTTP_TRANSPORT`): запрос был принят и, скорее всего, тарифицируется.
- `reason` — для успеха причина остановки (`end_turn`, `pause_turn`, `max_tokens` у Claude; `completed`, `incomplete: …` у OpenAI), для ошибки сообщение самого провайдера, а если его не было, сообщение Verify.
- `error_type` — тип или код ошибки у провайдера; `code` — код сбоя Verify (тот же, что видит ChatGPT, см. таблицу выше); `request_id` — идентификатор запроса из заголовков провайдера (`request-id` у Anthropic, `x-request-id` у OpenAI), по нему обращаются в поддержку.
- `input_tokens`, `output_tokens`, `web_searches` — расход запроса по данным провайдера (токены рассуждений входят в выходные). Для сбоя это то, что поток успел сообщить до обрыва: тайм-аута, разрыва связи, события ошибки или повреждённого потока; у Astra при `response.incomplete` и `response.failed` это итоговый расход ответа. Claude сообщает число выходных токенов только в конце потока, поэтому у оборванного потока `output_tokens` занижено (на пробном запросе, оборванном через 3 секунды, их было 2) и настоящий расход больше; входные токены и число поисков, о которых модель успела попросить, точны. Такую строку отмечает `"usage_partial":true`: токены и `cost_usd` в ней нижняя оценка, а точную цифру даёт биллинг по `request_id`.
- `cost_usd` — оценка стоимости запроса в долларах США с точностью до миллионной: токены по ценам за миллион плюс поиски по цене за тысячу (цены и правила их выбора см. §4). Это оценка по запрошенному тарифу с плоскими ценами. В ней не учитываются переключения тарифа и надбавки за очень длинные запросы (у Haiku свыше 100 тысяч токенов, у `gpt-6-luna` свыше 272 тысяч) поэтому сверяйтесь с биллингом: Anthropic Console (Usage и Cost) и OpenAI Platform (Usage). Поля нет, если цены провайдера не известны или запрос ничего не стоил.
- Остальные поля без значения и нулевые счётчики в строку не попадают. Сумма по этапам и ответам считается обычным `jq`, например `jq -s 'group_by(.stage) | map({stage: .[0].stage, usd: (map(.cost_usd // 0) | add)})' verify.log`.

В журнал не попадают вопрос, ответ, контекст и ключи. Сообщение провайдера обрезается до 500 байт, управляющие символы заменяются пробелами, а ключи (значения из `verify.env` и всё, что выглядит как `sk-…`) заменяются на `[redacted]`. Провайдер всё же может процитировать часть запроса в тексте ошибки, поэтому файл создаётся с правами владельца (`umask 077`) и принадлежит тому, кто запускает сервер. Если файл недоступен для записи, Verify один раз пишет об этом в stderr и продолжает работу: журнал не должен ломать проверку. Файл открывается на каждую запись, поэтому его можно вращать обычным `logrotate` без сигналов.

Диагностика этапов, длительности, счётчиков поиска, токенов и кодов ошибок выводится в stderr. Строка сбоя `Verify failure` содержит этап, код и длительность этапа в секундах, а для ошибки провайдера ещё и тип ошибки (`overloaded_error`, `rate_limit_exceeded` и подобные идентификаторы); текст сообщения провайдера не журналируется и в результат не попадает. stdout зарезервирован для MCP. Тексты вопросов, ключи и тела ошибочных HTTP-ответов не журналируются Verify (в `verify.log` попадает только сообщение провайдера об ошибке, очищенное от ключей и обрезанное); отдельно учитывайте логи tunnel-client и провайдеров. Вызовы могут быть тарифицированы даже при ошибке или тайм-ауте. Стоимость не ограничивается искусственным денежным бюджетом. Не запускайте платные тесты, если не готовы к расходам на запросы Fable, Astra и Luna.

## 11. Безопасность и ограничения

Приложение рассчитано на собственную доверенную рабочую область, без отдельной авторизации каждого пользователя. Не делайте туннель общедоступным: любой допущенный пользователь может вызвать платную проверку. `No authentication` означает отсутствие дополнительной OAuth в Verify, а не открытый публичный сервер. Данные проверки отправляются Anthropic и OpenAI. Не передавайте пароли, медицинские и иные конфиденциальные данные без соответствующего разрешения. `store=false` у OpenAI не равнозначен гарантии нулевого хранения; у Fable есть отдельные требования к хранению данных. TLS проверяется libcurl, перенаправления на другие хосты не разрешаются. При отсутствии доказательств нельзя считать ответ автоматически истинным; согласие двух моделей не гарантирует фактологической точности. Валидация URL проверяет явные HTTP(S)-адреса, но не является универсальным Markdown/HTML-санитайзером и может отклонить корректный пример URL, потому что конвейер не проверяет внешние адреса.

## 12. Состав и тестирование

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
├── chatgpt-instructions.txt
├── .clang-format, .clang-tidy # стиль и статический анализ (скилл cpp-code-style)
├── prompts/                   # три промпта: claude_critique, openai, chatgpt
├── src/                       # каждый каталог — пакет с одноимённым namespace verify::<пакет>
│   ├── main.cpp               # только main
│   ├── application.{hpp,cpp}  # связывает конвейер, хранилище задач, эндпоинты и транспорт
│   ├── version.hpp            # номер версии
│   ├── models/                # доменные типы: Config, ReviewInput, Stage, Failure, JobStatus…
│   ├── dto/                   # сообщения MCP и JSON-RPC: запросы и результаты, from_json/to_json
│   ├── endpoints/             # обработчики методов и инструментов, маршрутизатор JSON-RPC
│   ├── services/              # конвейер Claude + OpenAI, SSE, реестр источников, задачи, HTTP
│   ├── server/                # транспорт STDIO
│   ├── json/                  # доступ к Boost.JSON и единственная сборка его реализации
│   └── text/                  # мелкие текстовые функции
└── tests/                     # зеркалят src/: tests/<пакет>/<юнит>_test.cpp
    ├── support/               # раннер, фейки сети и времени, помощники
    └── stdio_smoke.py         # STDIO smoke test
```

Зависимости идут в одну сторону: `endpoints` → `dto` → `models`, `endpoints` → `services` → `models`, `server` → `endpoints`. Модели не знают ни о JSON, ни о HTTP.

Тесты запускаются через CTest (`ctest --test-dir build`) или напрямую: `./build/verify-tests` принимает `--list`, `--filter ТЕКСТ` (подстрока имени вида «юнит: поведение»), `--shuffle[=SEED]` и `-v`. Запрос к провайдерам в тестах подменён сценарным фейком, поэтому ключи и платные вызовы не нужны.

В архиве исходный код, без бинарника, build-артефактов и секретов. Результаты реальных локальных тестов находятся в `TEST-RESULTS.txt`. Платные запросы к Anthropic и OpenAI, реальное соединение через tunnel-client и ChatGPT Business, а также работа на macOS и ARM64 в этой среде не проверены. Отдельно требуется проверить реальное API-поведение потоков и продолжений, сохранение дочернего STDIO-процесса между обращениями и качество ответов на наборе реальных задач.

## 13. Официальная документация

Сверено 03.12.2026:

- [Secure MCP Tunnel](https://developers.openai.com/api/docs/guides/secure-mcp-tunnels)
- [tunnel-client](https://github.com/openai/tunnel-client)
- [Подключение custom MCP](https://developers.openai.com/api/docs/guides/custom-mcp-server)
- [Claude Fable 5.2](https://platform.claude.com/docs/en/models/fable-5-2/overview)
- [Anthropic Web Search](https://platform.claude.com/docs/en/agents-and-tools/tool-use/web-search-tool)
- [Anthropic Web Fetch](https://platform.claude.com/docs/en/agents-and-tools/tool-use/web-fetch-tool)
- [Продолжение pause_turn](https://platform.claude.com/docs/en/build-with-claude/handling-stop-reasons)
- [Claude SSE](https://platform.claude.com/docs/en/build-with-claude/streaming)
- [GPT-6.2 Astra](https://developers.openai.com/api/docs/models/gpt-6.2-astra)
- [GPT-6 Luna](https://developers.openai.com/api/docs/models/gpt-6-luna)
- [OpenAI Fast](https://developers.openai.com/api/docs/guides/fast-mode)
- [Anthropic Fast](https://platform.claude.com/docs/en/build-with-claude/fast-mode)
- [OpenAI reasoning settings](https://developers.openai.com/api/docs/guides/deployment-checklist)

**Verify — Generate. Critique. Verify. Refine.**
