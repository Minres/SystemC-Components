#!/usr/bin/env bash
# According to https://codex.danielvaughan.com/2026/04/26/codex-cli-cpp-teams-cmake-clangd-mcp-memory-safe-agent-workflows
#python3.14 -m venv ./.clangaroo-venv
#.clangaroo-venv/bin/pip install 'git+https://github.com/jasondk/clangaroo.git'
pip install 'git+https://github.com/jasondk/clangaroo.git'
cmake --preset Debug
[ -e compile_commands.json ] || ln -sfn build/Debug/compile_commands.json compile_commands.json
[ -e .codex ] || mkdir -p .codex
cat > .codex/config.toml <<EOF
[mcp_servers.clangaroo]
command = "${VIRTUAL_ENV}/bin/clangaroo"
args = [
  "--project", "${PWD}",
  "--warmup",
  "--warmup-limit", "10",
  "--log-level", "info",
]
startup_timeout_sec = 60
tool_timeout_sec = 120
EOF
