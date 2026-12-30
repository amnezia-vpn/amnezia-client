#!/usr/bin/env bash
#
# Parses DHCP options from openvpn to update resolv.conf
# To use set as 'up' and 'down' script in your openvpn *.conf:
# up /etc/openvpn/update-resolv-conf
# down /etc/openvpn/update-resolv-conf
#
# Used snippets of resolvconf script by Thomas Hood <jdthood@yahoo.co.uk>
# and Chris Hanson
# Licensed under the GNU GPL.  See /usr/share/common-licenses/GPL.
# 07/2013 colin@daedrum.net Fixed intent name
# 05/2006 chlauber@bnc.ch
#
# Example envs set from openvpn:
# foreign_option_1='dhcp-option DNS 193.43.27.132'
# foreign_option_2='dhcp-option DNS 193.43.27.133'
# foreign_option_3='dhcp-option DOMAIN be.bnc.ch'
# foreign_option_4='dhcp-option DOMAIN-SEARCH bnc.local'

export PATH=$PATH:/sbin:/usr/sbin:/bin:/usr/bin
: "${script_type:?}" "${dev:?}"
resolved=$(type -P resolvectl)
resolver=$(type -P resolvconf) || resolver=$resolved

apply_resolvconf() (
  # resolvectl selects its resolvconf compatibility mode by argv[0].
  exec -a resolvconf "$resolver" "$@"
)

if [[ $script_type == down ]]; then
  if [[ -n $resolver ]]; then apply_resolvconf -d "$dev.inet"; fi
  exit 0
fi

[[ $script_type == up ]] || exit 0
servers=()
domains=()
for option in "${!foreign_option_@}"; do
  read -r directive type value _ <<< "${!option}"
  [[ $directive == dhcp-option && -n $value ]] || continue
  case $type in
    DNS) servers+=("$value") ;;
    DOMAIN|DOMAIN-SEARCH) domains+=("$value") ;;
  esac
done

(( ${#servers[@]} || ${#domains[@]} )) || exit 0
if [[ -z $resolver ]]; then
  echo "OpenVPN DNS requires resolvconf or resolvectl" >&2
  exit 1
fi
if [[ $resolver -ef $resolved ]]; then
  if ! awk '
    $1 == "nameserver" && $2 != "127.0.0.53" && $2 != "127.0.0.54" { exit 1 }
    $1 == "nameserver" { stub = 1 }
    END { if (!stub) exit 1 }
  ' /etc/resolv.conf; then
    echo "OpenVPN DNS requires /etc/resolv.conf to use the systemd-resolved stub" >&2
    exit 1
  fi

  routes=$("$resolved" domain) || exit 1
  while read -r route; do
    if [[ $route != *"($dev):"* && " $route " == *' ~. '* ]]; then
      echo "Another DNS route already handles ~." >&2
      exit 1
    fi
  done <<< "$routes"
fi

{
  if (( ${#domains[@]} )); then printf 'search %s\n' "${domains[*]}"; fi
  if (( ${#servers[@]} )); then printf 'nameserver %s\n' "${servers[@]}"; fi
} | apply_resolvconf -x -a "$dev.inet" || {
  apply_resolvconf -d "$dev.inet"
  exit 1
}
