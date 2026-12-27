#!/usr/bin/env bash
# The room around the emulated Pi: the first process of the test container. At the other end of its network cable is a network with DHCP (tap0, we are
# 10.0.2.2). Nothing here reaches the real network.
#   room.sh USER            the number of the user that QEMU runs as
set -euo pipefail
user=$1
ip tuntap add dev tap0 mode tap user "$user"
ip addr add 10.0.2.2/24 dev tap0
ip link set tap0 up
dnsmasq --interface=tap0 --bind-interfaces --except-interface=lo --user=root --dhcp-leasefile=/tmp/leases --no-resolv --no-hosts \
  --dhcp-range=10.0.2.15,10.0.2.50,1h --dhcp-authoritative --log-dhcp --log-facility=/tmp/dnsmasq.log --dhcp-host=00:00:5e:00:53:01,10.0.2.15
setpriv --reuid "$user" --regid "$user" --clear-groups /usr/bin/python3 -I /lab/tools/live/server.py > /pi/live.log 2>&1 &
# ssh wants to know who calls it
grep -q "^[^:]*:x:$user:" /etc/passwd || echo "room:x:$user:$user::/pi:/bin/sh" >> /etc/passwd
echo ready > /tmp/room
exec sleep infinity
