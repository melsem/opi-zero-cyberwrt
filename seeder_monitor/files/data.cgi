#!/bin/sh
printf "Content-Type: application/json; charset=utf-8\r\n"
printf "Cache-Control: no-cache\r\n\r\n"

a='port_listen'
tf=$(uci -q get $a.@displ_tip[0].t_file)
[ -z "$tf" ] && tf="seeder_monitor.json"

tf="${tf#/}"
LIVE_PATH="/tmp/$tf"

if [ -f "$LIVE_PATH" ]; then
	NOW_TS=$(date +%s)
	FILE_TS=$(date -r "$LIVE_PATH" +%s 2>/dev/null)
	[ -z "$FILE_TS" ] && FILE_TS=$(stat -c %Y "$LIVE_PATH" 2>/dev/null)

	if [ -n "$FILE_TS" ] && [ $((NOW_TS - FILE_TS)) -gt 2 ]; then
		rm -f "$LIVE_PATH"
		printf '{"offline":1}\n'
	else
		cat "$LIVE_PATH"
	fi
else
	printf '{"offline":1}\n'
fi
