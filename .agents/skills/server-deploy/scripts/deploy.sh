#!/usr/bin/env bash
# Deploys Verify to the server and looks after it there. The rules and the order of the steps are in
# ../SKILL.md; the settings are in ../config.env.
#
#   deploy.sh open               open the SSH connection (password from VERIFY_SSH_PASSWORD, host key pinned)
#   deploy.sh status             what runs on the server; reads only
#   deploy.sh logs [N]           the last N lines of verify.log, and the failure lines of the journal
#   deploy.sh run                run the commands read from stdin on the server (bash -s)
#   deploy.sh pack               make the tarball of the sources; refuse it if it holds a secret
#   deploy.sh upload             pack, send, check the sum and unpack over the project directory
#   deploy.sh snapshot           copy the binary that runs now to the rollback file
#   deploy.sh build [target]     snapshot, then build on the server in the background: verify (default) or all
#   deploy.sh wait               wait for a build that runs (exit 3: it still runs)
#   deploy.sh test               run the tests and the STDIO smoke test on the server
#   deploy.sh config [--apply]   compare the unit and the logrotate file of the server with assets/
#   deploy.sh check              does the service run the binary on disk, is it healthy, can it write its log
#   deploy.sh autostart          what starts the service with the VM, and did it start by itself at the last boot
#   deploy.sh busy               is a review in flight or was the tunnel busy lately? status 0: a restart is safe; 10, 11: it is not
#   deploy.sh restart [--force]  restart the service unless a review is in flight
#   deploy.sh rollback [--force] put the rollback binary back and restart
#   deploy.sh reboot [--force]   reboot the VM unless a review is in flight, wait for it, check the autostart
#   deploy.sh close              close the connection and delete the temporary files
#
# The password is never stored: `open` reads it once from the environment of its own command, e.g.
#   VERIFY_SSH_PASSWORD='...' deploy.sh open
# `reboot` needs it too, because the reboot ends the connection and the script opens a new one.
# Set DEPLOY_STATE_DIR to a directory of the session for the temporary files.
set -euo pipefail

here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
skill_dir=$(cd "$here/.." && pwd)
project_dir=$(cd "$skill_dir/../../.." && pwd)
say() { printf '%s\n' "$*"; }
die() {
    printf 'deploy: %s\n' "$*" >&2
    exit 1
}

# The values go into commands that the server runs, so they must be plain words.
require_plain() {
    case "$2" in
        '' | *[!A-Za-z0-9_./:@=+-]*) die "$1 is empty or has an unexpected character" ;;
        *) ;;
    esac
}

# config.env is data, not code: it is read line by line and nothing in it is ever executed.
settings="DEPLOY_HOST DEPLOY_USER DEPLOY_HOST_KEY_FINGERPRINT DEPLOY_REMOTE_DIR DEPLOY_SERVICE DEPLOY_BOOST_PREFIX DEPLOY_NOTES_DIR DEPLOY_LOG_FILE"
load_config() {
    local line key value
    while IFS= read -r line || [ -n "$line" ]; do
        case "$line" in '' | '#'*) continue ;; *) ;; esac
        key=${line%%=*}
        value=${line#*=}
        case " $settings " in
            *" $key "*) ;;
            *) die "config.env: unknown setting: $key" ;;
        esac
        require_plain "config.env: $key" "$value"
        printf -v "$key" '%s' "$value"
    done <"$skill_dir/config.env"
    for key in $settings; do
        [ -n "${!key:-}" ] || die "config.env: $key is not set"
    done
}
load_config

state=${DEPLOY_STATE_DIR:-${TMPDIR:-/tmp}/verify-deploy-$(id -u)}
state=${state%/}
previous_binary=${DEPLOY_PREVIOUS_BINARY:-$DEPLOY_NOTES_DIR/verify.previous}
require_plain DEPLOY_PREVIOUS_BINARY "$previous_binary"

# ssh runs inside the state directory: the control socket is a relative path, because the path of a
# unix socket may not be long and the directory of a session can be.
ssh_in_state() {
    (cd "$state" && ssh -o ControlPath=cm-%C -o UserKnownHostsFile="$state/known_hosts" \
        -o StrictHostKeyChecking=yes -o ServerAliveInterval=15 -o ServerAliveCountMax=8 \
        -o ForwardAgent=no "$@")
}
target() { printf '%s@%s' "$DEPLOY_USER" "$DEPLOY_HOST"; }
remote() { ssh_in_state -o BatchMode=yes "$(target)" "$@"; }
# Runs the script on stdin on the server, with these variables set.
remote_env() { remote env "$@" bash -s; }

is_open() { [ -d "$state" ] && ssh_in_state -o BatchMode=yes -O check "$(target)" >/dev/null 2>&1; }
need_open() {
    is_open || die "no open connection: run \`deploy.sh open\` first (it needs VERIFY_SSH_PASSWORD)"
}

# Functions that the remote scripts share.
IFS= read -r -d '' remote_lib <<'LIB' || true
set -u
verify_pid() { pgrep -fx './build/verify' | head -1; }
# The connections that the verify process holds to a provider (port 443): a review is in flight
# while there is one. A review that nobody polls any more is still in flight.
in_flight() {
    ss -Htnp state established 2>/dev/null | awk '$4 ~ /:443$/ && $5 ~ /\("verify",/' | wc -l | tr -d ' '
}
service_since() { systemctl show -p ActiveEnterTimestamp --value "$SERVICE"; }
tunnel_commands() {
    journalctl -u "$SERVICE" --since "$(service_since)" --no-pager -o cat 2>/dev/null |
        grep 'dispatcher forwarded command'
}
# Seconds since the last command of the tunnel, or -1 when there has been none since the start.
last_command_age() {
    tunnel_commands | tail -1 | python3 -c '
import sys, json, datetime
line = sys.stdin.readline()
if not line:
    print(-1)
    raise SystemExit
t = datetime.datetime.strptime(json.loads(line)["time"][:19], "%Y-%m-%dT%H:%M:%S")
t = t.replace(tzinfo=datetime.timezone.utc)
print(int((datetime.datetime.now(datetime.timezone.utc) - t).total_seconds()))'
}
LIB

cmd_open() {
    if is_open; then
        say "the connection is open already"
        return
    fi
    [ -n "${VERIFY_SSH_PASSWORD:-}" ] ||
        die "set VERIFY_SSH_PASSWORD (ask the user for the password; it is stored nowhere)"
    (umask 077 && mkdir -p "$state") && chmod 700 "$state"
    # shellcheck disable=SC2016 # the script must read the variable itself, when ssh runs it
    printf '#!/bin/sh\nprintf "%%s\\n" "$VERIFY_SSH_PASSWORD"\n' >"$state/askpass.sh"
    chmod 700 "$state/askpass.sh"
    ssh-keyscan -t ed25519 "$DEPLOY_HOST" >"$state/known_hosts" 2>/dev/null
    local seen
    seen=$(ssh-keygen -lf "$state/known_hosts" | awk '{print $2}')
    if [ "$seen" != "$DEPLOY_HOST_KEY_FINGERPRINT" ]; then
        rm -f "$state/known_hosts"
        die "the host key of the server is not the pinned one (expected $DEPLOY_HOST_KEY_FINGERPRINT, saw $seen); the password was not sent"
    fi
    say "host key matches: $seen"
    # shellcheck disable=SC2016 # the command is the server's to expand
    SSH_ASKPASS="$state/askpass.sh" SSH_ASKPASS_REQUIRE=force ssh_in_state \
        -o PreferredAuthentications=password,keyboard-interactive -o PubkeyAuthentication=no \
        -o ControlMaster=auto -o ControlPersist="${DEPLOY_PERSIST:-120m}" -o ConnectTimeout=20 \
        "$(target)" 'echo "connected: $(whoami)@$(hostname), $(date -u +%T) UTC"'
}

cmd_close() {
    if [ -d "$state" ]; then
        ssh_in_state -o BatchMode=yes -O exit "$(target)" >/dev/null 2>&1 || true
        # Only a directory of ours is deleted: the marker is the askpass script.
        if [ -f "$state/askpass.sh" ]; then
            rm -rf "$state"
        fi
    fi
    say "connection closed, temporary files deleted"
}

cmd_run() {
    need_open
    remote bash -s
}

cmd_status() {
    need_open
    {
        printf '%s\n' "$remote_lib"
        cat <<'REMOTE'
echo "## service $SERVICE"
printf 'active: %s, enabled: %s\n' "$(systemctl is-active "$SERVICE")" "$(systemctl is-enabled "$SERVICE")"
systemctl show "$SERVICE" -p MainPID -p NRestarts -p ActiveEnterTimestamp | tr '\n' ' '
echo
echo "## health of the tunnel"
echo "healthz: $(curl -s -m 5 127.0.0.1:8080/healthz)  readyz: $(curl -s -m 5 127.0.0.1:8080/readyz)"
curl -s -m 5 'http://127.0.0.1:8080/health?details=true' | python3 -c '
import sys, json
try:
    d = json.load(sys.stdin)
    c = d["components"]["control-plane"]
    q = d["components"]["dispatcher"]["details"]
    print("control-plane:", c["state"], c["status"], "failures:", c["details"]["consecutive_failures"],
          "| dispatcher: active", q["active"], "completed", q["completed"], "failures", q["failures"], "timeouts", q["timeouts"])
except Exception as error:
    print("health is not readable:", error)'
echo "## is a review running"
age=$(last_command_age)
echo "connections of verify to the providers: $(in_flight); last tunnel command: $([ "$age" -ge 0 ] && echo "$age s ago" || echo "none since the service started")"
echo "## Verify lines of the journal since the service started (last 5)"
journalctl -u "$SERVICE" --since "$(service_since)" --no-pager -o cat | grep -E 'Verify (failure|stage)' | tail -5 | cut -c1-240
echo "## $LOG"
if [ -e "$LOG" ]; then
    ls -l --time-style=+%H:%M:%S "$LOG" | awk '{print $5" bytes, "$1" "$3", changed "$6" UTC"}'
    tail -n 3 "$LOG" | cut -c1-300
else
    echo "no file yet: no request to a provider has finished since it was made"
fi
echo "## binary"
disk=$DIR/build/verify
pid=$(verify_pid)
printf 'on disk: %s bytes, %s\n' "$(stat -c %s "$disk")" "$(stat -c %y "$disk" | cut -c1-19)"
if [ -n "$pid" ]; then
    printf 'running (PID %s): %s bytes\n' "$pid" "$(stat -Lc %s /proc/"$pid"/exe)"
    if [ "$(stat -Lc %i /proc/"$pid"/exe)" != "$(stat -c %i "$disk")" ]; then
        echo "THE BINARY ON DISK IS NOT THE ONE THAT RUNS: a restart is needed to use it"
    fi
else
    echo "no verify process"
fi
echo "## resources"
df -h / | tail -1 | awk '{print "disk: "$3" of "$2" ("$5")"}'
free -m | awk 'NR==2{print "RAM: used "$3", available "$7" MB"} NR==3{print "swap: used "$3" MB"}'
REMOTE
    } | remote_env "SERVICE=$DEPLOY_SERVICE" "DIR=$DEPLOY_REMOTE_DIR" "LOG=$DEPLOY_LOG_FILE"
}

cmd_logs() {
    need_open
    local lines=${1:-20}
    case "$lines" in '' | *[!0-9]*) die "N must be a number" ;; *) ;; esac
    remote_env "SERVICE=$DEPLOY_SERVICE" "LOG=$DEPLOY_LOG_FILE" "N=$lines" <<'REMOTE'
echo "## last $N lines of $LOG"
if [ -e "$LOG" ]; then
    code=$(cat <<'PY'
import sys, json
for line in sys.stdin:
    try:
        r = json.loads(line)
    except ValueError:
        print("?", line.strip()[:200])
        continue
    head = "%s %s/%s %s %s" % (r.get("time", "")[11:23], r.get("provider", ""), r.get("stage", ""), r.get("status"), r.get("outcome"))
    extra = " ".join("%s=%s" % (k, r[k]) for k in ("code", "error_type", "request_id", "input_tokens", "output_tokens", "web_searches", "usage_partial", "cost_usd") if k in r)
    print(head, extra, "| elapsed_ms=%s" % r.get("elapsed_ms"), "|", str(r.get("reason", ""))[:140])
PY
)
    tail -n "$N" "$LOG" | python3 -c "$code"
else
    echo "no file yet"
fi
echo "## Verify lines of the journal (last $N)"
journalctl -u "$SERVICE" --no-pager -o cat | grep -E 'Verify (failure|stage)' | tail -n "$N" | cut -c1-240
REMOTE
}

cmd_pack() {
    (umask 077 && mkdir -p "$state") && chmod 700 "$state"
    tarball="$state/verify-src.tgz"
    # The development files, the secrets and the logs stay behind. --no-xattrs: without it the
    # tarball carries macOS attributes and GNU tar complains about every file.
    (cd "$project_dir" && COPYFILE_DISABLE=1 tar --no-xattrs --exclude=.idea \
        --exclude='cmake-build-*' --exclude=build --exclude=.git --exclude=.agents --exclude=.codex --exclude=./log \
        --exclude=AGENTS.md --exclude=DEVTEAM.md --exclude=.DS_Store --exclude='*.env' --exclude='*.log' \
        --exclude='*.log.*' -czf "$tarball" .)
    if tar -tzf "$tarball" | grep -E '\.env$|\.pem$|\.key$|id_rsa|\.log($|\.)'; then
        rm -f "$tarball"
        die "the tarball would carry a file that must stay behind (listed above)"
    fi
    local scan="$state/scan"
    rm -rf "$scan" && mkdir "$scan"
    tar -xzf "$tarball" -C "$scan"
    local leaks
    leaks=$(grep -rlE 'sk-ant-[A-Za-z0-9_-]{20,}|sk-proj-[A-Za-z0-9_-]{20,}|sk-[0-9a-fA-F]{32}|tunnel_[0-9a-f]{20}' "$scan" || true)
    rm -rf "$scan"
    if [ -n "$leaks" ]; then
        rm -f "$tarball"
        die "something that looks like an API key or a tunnel id is in the sources; files: $(printf '%s' "$leaks" | sed "s#$scan/##g" | tr '\n' ' ')"
    fi
    say "tarball: $(du -h "$tarball" | cut -f1), $(tar -tzf "$tarball" | grep -vc '/$') files, sha256 $(shasum -a 256 "$tarball" | cut -c1-16)..., no secrets"
}

cmd_upload() {
    need_open
    cmd_pack
    local sum
    sum=$(shasum -a 256 "$tarball" | awk '{print $1}')
    remote "cat > /usr/local/src/verify-src.tgz" <"$tarball"
    remote_env "SUM=$sum" "DIR=$DEPLOY_REMOTE_DIR" <<'REMOTE'
set -e
test "$(sha256sum /usr/local/src/verify-src.tgz | cut -d' ' -f1)" = "$SUM" || { echo "the sum does not match: the upload is broken"; exit 1; }
# --no-same-owner makes the files root's; the env files are not in the tarball and stay the service user's.
if ! out=$(tar -xzf /usr/local/src/verify-src.tgz -C "$DIR" --no-same-owner 2>&1); then
    echo "$out" | grep -v 'Ignoring unknown extended header'
    echo "tar failed"
    exit 1
fi
rm -f /usr/local/src/verify-src.tgz
echo "unpacked into $DIR; the env files are untouched:"
stat -c '  %A %U:%G %n' "$DIR/verify.env" "$DIR/tunnel.env"
REMOTE
}

cmd_snapshot() {
    need_open
    remote_env "NOTES=$DEPLOY_NOTES_DIR" "PREV=$previous_binary" <<'REMOTE'
pid=$(pgrep -fx './build/verify' | head -1)
if [ -z "$pid" ]; then
    echo "no verify process runs: no rollback copy was taken"
    exit 0
fi
install -d -m 700 "$NOTES"
# The image of the running process, not the file on disk: a build may already have replaced it.
cp /proc/"$pid"/exe "$PREV.tmp" && chmod 700 "$PREV.tmp" && mv -f "$PREV.tmp" "$PREV"
printf 'rollback copy of the running binary (PID %s): %s, %s bytes, %s\n' "$pid" "$PREV" "$(stat -c %s "$PREV")" "$("$PREV" --version)"
REMOTE
}

cmd_build() {
    need_open
    local what=${1:-verify}
    case "$what" in '' | *[!A-Za-z0-9_-]*) die "unexpected target: $what" ;; *) ;; esac
    cmd_snapshot
    remote "install -d -m 700 $DEPLOY_NOTES_DIR && cat > $DEPLOY_NOTES_DIR/build.sh && chmod 700 $DEPLOY_NOTES_DIR/build.sh && rm -f $DEPLOY_NOTES_DIR/build.log $DEPLOY_NOTES_DIR/build-full.log" <<'SCRIPT'
#!/bin/bash
set -uo pipefail
what=$1 dir=$2 boost=$3 notes=$4
cd "$dir" || exit 1
export CMAKE_PREFIX_PATH="$boost"
echo "[$(date +%T)] building $what with one job (the server has 1 GB of RAM)"
if [ ! -f build/build.ninja ]; then
    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release > "$notes/build-full.log" 2>&1 || { echo "BUILD_DONE rc=1 (configure failed)"; exit 1; }
fi
if [ "$what" = all ]; then
    cmake --build build --parallel 1 >> "$notes/build-full.log" 2>&1
else
    cmake --build build --target "$what" --parallel 1 >> "$notes/build-full.log" 2>&1
fi
rc=$?
echo "ninja steps: $(grep -cE '^\[[0-9]+/[0-9]+\]' "$notes/build-full.log")"
echo "compiler warnings and errors (GCC):"
grep -E 'warning:|error:' "$notes/build-full.log" | head -30
echo "(end of the list)"
echo "[$(date +%T)] BUILD_DONE rc=$rc"
exit "$rc"
SCRIPT
    # The script is written first and started after: a job in the background does not read stdin.
    remote "(setsid nohup bash $DEPLOY_NOTES_DIR/build.sh $what $DEPLOY_REMOTE_DIR $DEPLOY_BOOST_PREFIX $DEPLOY_NOTES_DIR > $DEPLOY_NOTES_DIR/build.log 2>&1 < /dev/null &); sleep 2"
    cmd_wait
}

cmd_wait() {
    need_open
    local status=0
    remote_env "NOTES=$DEPLOY_NOTES_DIR" "LIMIT=${DEPLOY_WAIT_SECONDS:-540}" <<'REMOTE' || status=$?
deadline=$((SECONDS + LIMIT))
while ! grep -q BUILD_DONE "$NOTES/build.log" 2>/dev/null; do
    left=$((deadline - SECONDS))
    [ "$left" -gt 0 ] || break
    sleep $((left < 30 ? left : 30))
    steps=$(grep -cE '^\[[0-9]+/[0-9]+\]' "$NOTES/build-full.log" 2>/dev/null || true)
    total=$(grep -oE '^\[[0-9]+/[0-9]+\]' "$NOTES/build-full.log" 2>/dev/null | tail -1 | sed -E 's/.*\/([0-9]+)\]/\1/')
    echo "$(date +%T) ninja steps: ${steps:-0} of ${total:-?}"
done
cat "$NOTES/build.log"
if grep -q 'BUILD_DONE rc=0' "$NOTES/build.log"; then exit 0; fi
if grep -q BUILD_DONE "$NOTES/build.log"; then exit 1; fi
echo "the build still runs: call \`deploy.sh wait\` again"
exit 3
REMOTE
    return "$status"
}

cmd_test() {
    need_open
    remote_env "DIR=$DEPLOY_REMOTE_DIR" <<'REMOTE'
cd "$DIR" || exit 1
if [ build/verify-tests -ot build/verify ]; then
    echo "WARNING: verify-tests is older than the binary: run \`deploy.sh build all\` to test what runs"
fi
./build/verify-tests > /tmp/verify-tests.out 2>&1 || { tail -40 /tmp/verify-tests.out; rm -f /tmp/verify-tests.out; echo "THE TESTS FAIL"; exit 1; }
tail -1 /tmp/verify-tests.out
./build/verify-tests --shuffle=2026 2>&1 | tail -1
rm -f /tmp/verify-tests.out
python3 tests/stdio_smoke.py build/verify 2>&1 | tail -2
REMOTE
}

cmd_config() {
    need_open
    local apply=0
    [ "${1:-}" = "--apply" ] && apply=1
    local changed=0 pair asset where
    for pair in "verify-tunnel.service:/etc/systemd/system/verify-tunnel.service" \
        "verify-logrotate.conf:/etc/logrotate.d/verify"; do
        asset=${pair%%:*}
        where=${pair#*:}
        if remote "cat $where" 2>/dev/null | diff -u - "$skill_dir/assets/$asset" >"$state/config.diff"; then
            say "same: $where"
            continue
        fi
        changed=1
        say "differs: $where (- the server, + assets/$asset)"
        sed -n '1,40p' "$state/config.diff"
        if [ "$apply" -eq 1 ]; then
            remote "cat > $where.new && chmod 644 $where.new && mv -f $where.new $where" <"$skill_dir/assets/$asset"
            say "written: $where"
        fi
    done
    if [ "$apply" -eq 1 ] && [ "$changed" -eq 1 ]; then
        remote "systemctl daemon-reload && systemd-analyze verify /etc/systemd/system/$DEPLOY_SERVICE.service && echo 'systemd: unit is valid, reloaded' && logrotate -d /etc/logrotate.d/verify > /dev/null 2>&1 && echo 'logrotate: config accepted'"
        say "a changed unit takes effect at the next restart"
    elif [ "$changed" -eq 1 ]; then
        say "nothing was written: run \`deploy.sh config --apply\` to make the server like assets/"
    fi
}

# Exit status 0: nothing runs. 10: a review is in flight. 11: the tunnel was busy a moment ago.
guard() {
    {
        printf '%s\n' "$remote_lib"
        cat <<'REMOTE'
first=$(in_flight)
sleep 3
second=$(in_flight)
age=$(last_command_age)
echo "connections of verify to the providers: $first, after 3 s: $second; last tunnel command: $([ "$age" -ge 0 ] && echo "$age s ago" || echo "none since the start")"
if [ "$first" -gt 0 ] || [ "$second" -gt 0 ]; then
    echo "A REVIEW IS IN FLIGHT"
    exit 10
fi
if [ "$age" -ge 0 ] && [ "$age" -lt "$QUIET" ]; then
    echo "THE TUNNEL WAS BUSY LESS THAN $QUIET s AGO"
    exit 11
fi
echo "quiet: a restart is safe"
REMOTE
    } | remote_env "SERVICE=$DEPLOY_SERVICE" "QUIET=${DEPLOY_QUIET_SECONDS:-180}"
}

cmd_busy() {
    need_open
    local code=0
    guard || code=$?
    return "$code"
}

# Stops unless the user's review may be lost: a restart drops the jobs, which live in memory only.
require_quiet() {
    local force=0 code=0
    [ "${1:-}" = "--force" ] && force=1
    guard || code=$?
    if [ "$code" -ne 0 ]; then
        [ "$force" -eq 1 ] ||
            die "cancelled (status $code): a review may be running. Ask the user; --force breaks it off and loses the jobs in memory."
        say "--force: going on although the server is busy"
    fi
}

# What must hold once the service runs the new binary. Reads, apart from a file that is made and
# removed in the log directory to see that the sandbox of the service lets it write there.
cmd_check() {
    need_open
    remote_env "SERVICE=$DEPLOY_SERVICE" "DIR=$DEPLOY_REMOTE_DIR" "LOG=$DEPLOY_LOG_FILE" <<'REMOTE'
printf 'active: %s\n' "$(systemctl is-active "$SERVICE")"
systemctl show "$SERVICE" -p MainPID -p NRestarts -p ActiveEnterTimestamp | tr '\n' ' '
echo
pid=$(pgrep -fx './build/verify' | head -1)
if [ -n "$pid" ]; then
    echo "verify (PID $pid): $(stat -Lc %s /proc/"$pid"/exe) bytes; on disk: $(stat -c %s "$DIR/build/verify") bytes; the same file: $([ "$(stat -Lc %i /proc/"$pid"/exe)" = "$(stat -c %i "$DIR/build/verify")" ] && echo yes || echo NO)"
else
    echo "NO verify PROCESS"
fi
echo "healthz: $(curl -s -m 5 127.0.0.1:8080/healthz)  readyz: $(curl -s -m 5 127.0.0.1:8080/readyz)"
echo "== warnings of the journal since the start"
journalctl -u "$SERVICE" -p warning --no-pager -o cat --since "$(systemctl show -p ActiveEnterTimestamp --value "$SERVICE")" | cut -c1-200
echo "(end; nothing above = good)"
echo "== can the service write the log directory from inside its sandbox"
main=$(systemctl show -p MainPID --value "$SERVICE")
nsenter -t "$main" -m runuser -u verify -- sh -c 'umask 077; : >> "$1/.write-test" && rm "$1/.write-test" && echo yes' _ "$(dirname "$LOG")" 2>&1
REMOTE
}

restart_and_check() {
    remote "echo \"== systemctl restart $DEPLOY_SERVICE (\$(date -u +%T) UTC)\" && systemctl restart $DEPLOY_SERVICE && sleep 15"
    cmd_check
}

cmd_restart() {
    need_open
    require_quiet "$@"
    restart_and_check
}

cmd_rollback() {
    need_open
    require_quiet "$@"
    remote_env "DIR=$DEPLOY_REMOTE_DIR" "PREV=$previous_binary" <<'REMOTE'
set -e
test -x "$PREV" || { echo "there is no rollback copy: $PREV"; exit 1; }
install -m 755 "$PREV" "$DIR/build/verify.rollback"
mv -f "$DIR/build/verify.rollback" "$DIR/build/verify"
echo "build/verify is the rollback copy again: $("$DIR/build/verify" --version), $(stat -c %s "$DIR/build/verify") bytes"
REMOTE
    restart_and_check
}

# Everything that makes the service start by itself when the VM boots, and whether it did at the
# last boot. Reads only. Exit status 1 when something is missing.
cmd_autostart() {
    need_open
    remote_env "SERVICE=$DEPLOY_SERVICE" "DIR=$DEPLOY_REMOTE_DIR" <<'REMOTE'
bad=0
ok() { printf 'ok    %s\n' "$*"; }
no() { printf 'FAIL  %s\n' "$*"; bad=1; }
note() { printf 'note  %s\n' "$*"; }
show() { systemctl show "$SERVICE" -p "$1" --value; }
has_word() { case " $2 " in *" $1 "*) return 0 ;; *) return 1 ;; esac; }

echo "== the unit"
if [ "$(systemctl is-enabled "$SERVICE" 2>&1)" = enabled ]; then
    ok "$SERVICE is enabled: systemd starts it with the VM"
else
    no "$SERVICE is not enabled: systemctl enable $SERVICE"
fi
if has_word multi-user.target "$(show WantedBy)"; then
    ok "it is wanted by multi-user.target"
else
    no "it is not wanted by multi-user.target"
fi
if has_word network-online.target "$(show After)" && has_word network-online.target "$(show Wants)"; then
    ok "it starts after network-online.target and asks for it"
else
    no "it does not start after network-online.target: the tunnel could start before the network is up"
fi
# The ordering above means nothing unless something really waits for the network.
waiter=""
for unit in systemd-networkd-wait-online NetworkManager-wait-online; do
    [ "$(systemctl is-enabled "$unit" 2>/dev/null)" = enabled ] && waiter=$unit
done
if [ -n "$waiter" ]; then
    ok "$waiter holds network-online.target back until the network is up"
else
    no "nothing waits for the network, so network-online.target is reached at once; enable systemd-networkd-wait-online"
fi
if [ "$(show Restart)" = always ]; then
    ok "Restart=always: the service comes back after any exit"
else
    no "Restart is $(show Restart), not always: a clean exit would leave the tunnel down"
fi
if [ "$(show StartLimitIntervalUSec)" = 0 ]; then
    ok "no limit on the restarts: an outage at boot cannot leave the service failed"
else
    no "restarts are limited ($(show StartLimitIntervalUSec)): after an outage of the network the service can stay failed"
fi

echo "== what else the VM brings up"
if grep -qE '^/swapfile[[:space:]].*[[:space:]]swap[[:space:]]' /etc/fstab && swapon --show --noheadings | grep -q .; then
    ok "swap is in /etc/fstab and active (a build needs it)"
else
    no "swap is missing from /etc/fstab or not active"
fi
if [ "$(systemctl is-enabled logrotate.timer 2>&1)" = enabled ]; then
    ok "logrotate.timer is enabled: verify.log is rotated"
else
    no "logrotate.timer is not enabled: verify.log grows without end"
fi
if systemctl is-active --quiet systemd-timesyncd || systemctl is-active --quiet chrony; then
    ok "the clock is kept in step (TLS needs it)"
else
    no "no time synchronization is running"
fi

echo "== what the service needs when it starts"
for f in tunnel.env verify.env; do
    if [ "$(stat -c '%U %a' "$DIR/$f" 2>/dev/null)" = "verify 600" ]; then
        ok "$f: owner verify, mode 600"
    else
        no "$f is missing, or its owner or mode is wrong"
    fi
done
if [ -x "$DIR/build/verify" ]; then ok "build/verify is executable"; else no "build/verify is missing"; fi
for p in gemini_critique deepseek_critique complete; do
    [ -s "$DIR/prompts/$p.txt" ] || no "prompts/$p.txt is missing or empty"
done
if [ -s /var/lib/verify/.config/tunnel-client/verify.yaml ]; then
    ok "the profile of the tunnel client is on disk"
else
    no "the profile of the tunnel client is missing: tunnel.sh init, as the user verify"
fi

echo "== the last boot"
boot=$(date -d "$(uptime -s)" +%s)
first=$(journalctl -b -u "$SERVICE" -o short-unix --no-pager 2>/dev/null | grep -m1 ' Started ' | cut -d. -f1)
if [ -z "$first" ]; then
    note "the journal of this boot holds no start of the service, so there is nothing to compare"
else
    delay=$((first - boot))
    if [ "$delay" -ge 0 ] && [ "$delay" -le 180 ]; then
        ok "the VM booted $(uptime -s) UTC and systemd started the service $delay s later, by itself"
    else
        note "the VM booted $(uptime -s) UTC and the first start of the service was $delay s later: probably by hand, not by the boot"
    fi
fi
printf 'now: %s, %s restarts since the last start, up %s\n' "$(systemctl is-active "$SERVICE")" "$(show NRestarts)" "$(uptime -p | sed 's/^up //')"

if [ "$bad" -eq 0 ]; then echo "AUTOSTART OK"; else echo "AUTOSTART HAS PROBLEMS (FAIL above)"; exit 1; fi
REMOTE
}

# The real test of the autostart: reboots the VM and looks at what came up by itself. The reboot ends
# this connection, so the script opens a new one and needs VERIFY_SSH_PASSWORD for it. The jobs of
# Verify live in memory only, so a review that runs is lost: refused unless --force.
cmd_reboot() {
    need_open
    [ -n "${VERIFY_SSH_PASSWORD:-}" ] ||
        die "set VERIFY_SSH_PASSWORD: the reboot ends this connection and the script opens a new one"
    require_quiet "$@"
    local started=$SECONDS boot_before boot_after="" answer=""
    local wait=${DEPLOY_REBOOT_WAIT:-420}
    boot_before=$(remote 'cat /proc/sys/kernel/random/boot_id')
    say "== reboot of $DEPLOY_HOST at $(date -u +%T) UTC; the tunnel is down until the VM is back"
    # A timer fires the reboot after this command has returned: `reboot` itself would cut ssh off.
    remote 'systemd-run --quiet --on-active=3 --unit=verify-deploy-reboot systemctl reboot'
    ssh_in_state -o BatchMode=yes -O exit "$(target)" >/dev/null 2>&1 || true
    rm -f "$state"/cm-*
    sleep 15
    while [ "$((SECONDS - started))" -lt "$wait" ]; do
        if answer=$( (cmd_open) 2>&1); then
            boot_after=$(remote 'cat /proc/sys/kernel/random/boot_id' 2>/dev/null || true)
            [ -n "$boot_after" ] && [ "$boot_after" != "$boot_before" ] && break
            # still the old system, on its way down: let this connection go
            ssh_in_state -o BatchMode=yes -O exit "$(target)" >/dev/null 2>&1 || true
            rm -f "$state"/cm-*
            boot_after=""
        fi
        sleep 10
    done
    [ -n "$boot_after" ] ||
        die "the VM did not answer within $wait s (the last answer of open: ${answer:-none}); look at its console"
    say "== the VM answers again after $((SECONDS - started)) s; waiting for the service"
    local ready=0
    remote_env "SERVICE=$DEPLOY_SERVICE" <<'REMOTE' || ready=1
for _ in $(seq 1 36); do
    if [ "$(systemctl is-active "$SERVICE")" = active ] && [ "$(curl -s -m 3 127.0.0.1:8080/readyz)" = ready ]; then
        echo "the service is active and the tunnel is ready"
        exit 0
    fi
    sleep 5
done
echo "THE SERVICE IS NOT READY 3 MINUTES AFTER THE VM CAME BACK"
exit 1
REMOTE
    say "== from the reboot command to this point: $((SECONDS - started)) s"
    cmd_autostart || ready=1
    [ "$ready" -eq 0 ] || die "the VM is back, but the autostart is not what it should be (see above)"
}

usage() {
    sed -n '2,27p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
}

case "${1:-help}" in
    open) cmd_open ;;
    close) cmd_close ;;
    run) cmd_run ;;
    status) cmd_status ;;
    logs) shift && cmd_logs "$@" ;;
    pack) cmd_pack ;;
    upload) cmd_upload ;;
    snapshot) cmd_snapshot ;;
    build) shift && cmd_build "$@" ;;
    wait) cmd_wait ;;
    test) cmd_test ;;
    config) shift && cmd_config "$@" ;;
    busy) cmd_busy ;;
    check) cmd_check ;;
    autostart) cmd_autostart ;;
    restart) shift && cmd_restart "$@" ;;
    rollback) shift && cmd_rollback "$@" ;;
    reboot) shift && cmd_reboot "$@" ;;
    *) usage ;;
esac
