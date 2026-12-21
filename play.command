#!/bin/sh
set -eu
cd "$(dirname "$0")"
make
exec ./game3
