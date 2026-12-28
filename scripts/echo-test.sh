#!/usr/bin/env bash
set -euo pipefail

if [[ ! -r /dev/kvm || ! -w /dev/kvm ]]; then
    echo "Skipping live test: /dev/kvm unavailable"
    exit 77
fi

# Piped input has no terminal echo. Only guest replies should follow the prompts.
check_console() {
    local input=$1 expected=$2 output
    output=$(printf '%s' "$input" | "$vmm" run "$image")
    if [[ $output != *"$welcome$expected" ]]; then
        printf 'Unexpected console output:\n%s\n' "$output" >&2
        exit 1
    fi
}

vmm=$1
image=$2
welcome=$'Welcome to Mini VMM!\r\n> '
check_console $'hello\r\nexit now\nexit\nignored\n' \
    $'You typed: hello\r\n> You typed: exit now\r\n> Guest halted'

# The guest must discard the rest of a long line and accept the next one.
printf -v line '%080d' 0
check_console "${line}extra"$'\nnext\n' \
    "You typed: ${line}"$'\r\n> You typed: next\r\n> Guest halted'
echo "Verified serial replies, exact exit command, line limit and EOF"
