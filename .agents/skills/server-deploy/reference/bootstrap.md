# Сервер с нуля

Так сервер был поднят 2026-12-04 на Debian 12 (x86-64, 969 МиБ RAM). Нужно, только если сервер новый. Команды выполняются от root на сервере, через `deploy.sh run` (stdin) или вручную. После пересоздания сервера поменяй `DEPLOY_HOST_KEY_FINGERPRINT` в `config.env` и скажи об этом пользователю.

1. **Swap.** Без него сборка C++ не помещается в память.
   ```bash
   fallocate -l 2G /swapfile && chmod 600 /swapfile && mkswap /swapfile && swapon /swapfile
   grep -q '^/swapfile ' /etc/fstab || echo '/swapfile none swap sw 0 0' >> /etc/fstab
   ```
2. **Пакеты.**
   ```bash
   apt-get -o DPkg::Lock::Timeout=300 update
   apt-get -o DPkg::Lock::Timeout=300 install -y --no-install-recommends \
     build-essential cmake ninja-build pkg-config libcurl4-openssl-dev ca-certificates unzip xz-utils logrotate
   ```
   Нужны ещё `python3`, `curl`, `tar` (на образе Debian они есть). g++ 12.2 собирает проект без предупреждений.
3. **Boost 1.90.0 из официального CMake-архива** (в Debian 12 Boost 1.74, а `find_package(Boost 1.81 CONFIG)` требует больше). Контрольная сумма берётся из метаданных релиза GitHub (`https://api.github.com/repos/boostorg/boost/releases/tags/boost-1.90.0`, поле `digest`), второй источник - файл `.txt` рядом с архивом.
   ```bash
   cd /usr/local/src
   curl -fL --retry 3 -o boost-1.90.0-cmake.tar.xz https://github.com/boostorg/boost/releases/download/boost-1.90.0/boost-1.90.0-cmake.tar.xz
   echo "aca59f889f0f32028ad88ba6764582b63c916ce5f77b31289ad19421a96c555f  boost-1.90.0-cmake.tar.xz" | sha256sum -c -
   tar -xf boost-1.90.0-cmake.tar.xz && cd boost-1.90.0
   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
     -DBOOST_INCLUDE_LIBRARIES=json -DCMAKE_INSTALL_PREFIX=/opt/boost-1.90.0
   cmake --build build --parallel 1 && cmake --install build
   cd /usr/local/src && rm -rf boost-1.90.0 boost-1.90.0-cmake.tar.xz
   ```
4. **Пользователь службы** без входа в систему.
   ```bash
   useradd --system --home-dir /var/lib/verify --create-home --shell /usr/sbin/nologin --comment "Verify MCP server" verify
   chmod 700 /var/lib/verify
   ```
5. **tunnel-client.** Архив `tunnel-client-<версия>-linux-amd64.zip` из `https://github.com/openai/tunnel-client/releases` (проверенная версия: v0.0.22). Сверь sha256 дважды: с `digest` в метаданных релиза (`api.github.com/repos/openai/tunnel-client/releases/latest`) и с `SHA256SUMS.txt` из релиза. Клиент ищет `cloudflared` **рядом с собой**, поэтому оба бинарника в одном каталоге.
   ```bash
   install -d -m 755 /opt/tunnel-client
   install -m 755 tunnel-client cloudflared /opt/tunnel-client/
   install -m 644 LICENSE NOTICE cloudflared-manifest.json /opt/tunnel-client/
   ln -sfn /opt/tunnel-client/tunnel-client /usr/local/bin/tunnel-client
   tunnel-client --version
   ```
6. **Исходники и сборка:** `deploy.sh upload`, затем `deploy.sh build all` (конфигурация и вся сборка, около 50 минут, процесс идёт в фоне, `deploy.sh wait` ждёт).
7. **Env-файлы** (шаблоны `verify.env.example`, `tunnel.env.example`; в первый добавь `VERIFY_LOG_FILE='/var/log/verify/verify.log'`). Записывай через stdin, не через аргументы, права `600`, владелец `verify`:
   ```bash
   umask 077; cat > /opt/verify/verify.env      # затем: chown verify:verify, chmod 600
   ```
   Проверяй маскированным выводом: префикс и длина значения.
8. **Профиль туннеля** от имени службы, затем проверка конфигурации:
   ```bash
   runuser -u verify -- env HOME=/var/lib/verify /opt/verify/tunnel.sh init
   runuser -u verify -- env HOME=/var/lib/verify /opt/verify/tunnel.sh doctor
   ```
9. **Юнит и logrotate:** `deploy.sh config --apply`, потом `systemctl enable --now verify-tunnel`. `enable` и есть автозапуск: без него служба не поднимется после перезагрузки VM.
10. **Автозапуск.** `deploy.sh autostart` должен кончиться словами `AUTOSTART OK`. Что он требует от VM, и что делать при `FAIL`:
    - **swap** в `/etc/fstab` (шаг 1 делает запись; без неё после перезагрузки не хватит памяти на сборку);
    - **`logrotate.timer`** включён (`systemctl enable --now logrotate.timer`; в Debian 12 он уже включён);
    - **часы** синхронизируются (`systemd-timesyncd` или `chrony`; в Debian 12 это `systemd-timesyncd`);
    - **`network-online.target` чего-то ждёт**: включён `systemd-networkd-wait-online` (если сетью занимается `systemd-networkd`; в образах Debian 12 для Google Cloud так и есть) или `NetworkManager-wait-online`. Иначе служба стартует до сети и первые попытки уходят впустую: `systemctl enable systemd-networkd-wait-online`;
    - файлы, нужные службе на старте: `tunnel.env` и `verify.env` (600, владелец `verify`), `build/verify`, `prompts/`, профиль клиента (шаг 8).
    После этого `VERIFY_SSH_PASSWORD='…' deploy.sh reboot`: настоящая перезагрузка, после которой служба должна подняться сама.
11. **Проверка:** `deploy.sh check` и `deploy.sh status`. Дальше пользователь добавляет туннель в ChatGPT (README §7) и просит ChatGPT вызвать `tools/list`.
