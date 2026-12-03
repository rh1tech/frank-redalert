#!/bin/bash
#
# frank-redalert — Command & Conquer: Red Alert for RP2350 (FRANK boards)
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# https://github.com/rh1tech/frank-redalert
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Installs the repository's git hooks (once per clone): commit-msg,
# applypatch-msg and pre-push refuse history that credits an AI
# (FRANK/tools/check-attribution.sh); pre-commit refuses AI-tool files and
# game data.

set -e
cd "$(git rev-parse --show-toplevel)"
git config core.hooksPath .githooks
chmod +x .githooks/* FRANK/tools/check-attribution.sh
echo "core.hooksPath = .githooks"
./FRANK/tools/check-attribution.sh --self-test
