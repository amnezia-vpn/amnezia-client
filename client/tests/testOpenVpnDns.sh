#!/usr/bin/env bash
set -eu

hook=$1
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

type() { PATH="$tmp" builtin type "$@"; }
awk() { command awk "$1" "$tmp/resolv.conf"; }
export -f type awk
export tmp dev=tun7

run_hook() {
    script_type=$1 status=$2 bash "$hook"
}

export foreign_option_5='dhcp-option WINS 192.0.2.3'
run_hook up 0
run_hook down 0
export foreign_option_1='dhcp-option DNS 192.0.2.1'
if run_hook up 0; then echo 'Missing DNS helper was ignored' >&2; exit 1; fi

cat > "$tmp/resolvconf" <<'EOF'
#!/usr/bin/env bash
if [[ $1 == domain ]]; then echo "${routes:-}"; exit "${status:-0}"; fi
echo "${0##*/} $*"
if [[ $1 == -x ]]; then cat; fi
exit "${status:-0}"
EOF
chmod +x "$tmp/resolvconf"
cp "$tmp/resolvconf" "$tmp/resolvectl"

export foreign_option_2='dhcp-option DNS 192.0.2.2'
export foreign_option_3='dhcp-option DOMAIN example.test'
export foreign_option_4='dhcp-option DOMAIN-SEARCH other.test'
expected=$'search example.test other.test\nnameserver 192.0.2.1\nnameserver 192.0.2.2'

[[ $(run_hook up 0) == "resolvconf -x -a tun7.inet"$'\n'"$expected" ]]
[[ $(run_hook down 0) == 'resolvconf -d tun7.inet' ]]
if failed=$(run_hook up 6); then exit 1; fi
[[ $failed == *$'\nresolvconf -d tun7.inet' ]]
run_hook down 6 >/dev/null

rm "$tmp/resolvconf"
echo 'nameserver 127.0.0.53' > "$tmp/resolv.conf"
[[ $(run_hook up 0) == "resolvectl -x -a tun7.inet"$'\n'"$expected" ]]
[[ $(run_hook down 0) == 'resolvectl -d tun7.inet' ]]
if run_hook up 1 >/dev/null; then exit 1; fi
export routes='Link 7 (tun7): ~.'
run_hook up 0 >/dev/null
export routes='Link 2 (eth0): example.test ~.'
if run_hook up 0; then exit 1; fi
ln -s resolvectl "$tmp/resolvconf"
export routes='Global: ~.'
if run_hook up 0; then exit 1; fi
unset routes
echo 'nameserver 192.0.2.99' >> "$tmp/resolv.conf"
if run_hook up 0; then exit 1; fi
echo 'nameserver 192.0.2.99' > "$tmp/resolv.conf"
if run_hook up 0; then exit 1; fi
