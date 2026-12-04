#!/usr/bin/env bash
# Builds the docs site into docs_src/site: API pages from the plugin's public headers, then mkdocs.
#   ./generate_docs.sh          build (what CI runs)
#   ./generate_docs.sh serve    build the API pages and serve the site with live reload on http://127.0.0.1:8000
# Uses tools/docs/venv when it exists (python3 -m venv tools/docs/venv && tools/docs/venv/bin/pip install -r tools/docs/requirements-dev.txt).
set -euo pipefail
export NO_MKDOCS_2_WARNING=1
cd "$(dirname "$0")"

PYTHON=python3
[ -x tools/docs/venv/bin/python ] && PYTHON=tools/docs/venv/bin/python

"$PYTHON" tools/docs/generate.py \
  --headers Plugins/SteamInputSimplePlugin/Source/SteamInputSimplePlugin/Public \
  --site docs_src \
  --module SteamInputSimplePlugin \
  --exclude SteamInputSimplePlugin.h \
  --strict

if [ "${1:-build}" = "serve" ]; then
  "$PYTHON" -m mkdocs serve -f docs_src/mkdocs.yml
else
  "$PYTHON" -m mkdocs build --strict -f docs_src/mkdocs.yml
fi
