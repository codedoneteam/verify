#!/usr/bin/env bash
set -euo pipefail
umask 077
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
# Do not pass tunnel credentials to the model API process.
unset CONTROL_PLANE_API_KEY OPENAI_ADMIN_KEY CONTROL_PLANE_TUNNEL_ID
if [[ ! -f verify.env ]]; then echo 'Missing verify.env; copy verify.env.example' >&2; exit 1; fi
set -a
source ./verify.env
set +a
: "${ANTHROPIC_API_KEY:?Set ANTHROPIC_API_KEY in verify.env}"
: "${OPENAI_API_KEY:?Set OPENAI_API_KEY in verify.env}"
if [[ ! -x build/verify ]]; then echo 'Compile using ./build.sh first' >&2; exit 1; fi
export VERIFY_PROMPTS_DIR="$PWD/prompts"
exec ./build/verify "$@"
