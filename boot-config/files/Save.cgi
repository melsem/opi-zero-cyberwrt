#!/bin/sh

unescape() {
    echo "$1" | sed 's/+/ /g; s/%/\\x/g' | xargs -0 printf "%b"
}

echo "Content-type: text/html; charset=utf-8"
echo ""

overl_ok=0
overlays=""
name=""

if [ "$REQUEST_METHOD" = "POST" ] && [ -n "$CONTENT_LENGTH" ] && [ "$CONTENT_LENGTH" -gt 0 ]; then
    POST_DATA=$(dd bs=1 count=$CONTENT_LENGTH 2>/dev/null)
else
    POST_DATA="$QUERY_STRING"
fi

OLD_IFS=$IFS
IFS='&'

for pair in $POST_DATA; do
    IFS=$OLD_IFS
    key="${pair%%=*}"
    val_raw="${pair#*=}"
    value=$(unescape "$val_raw")

    if [ "$key" = "Save" ]; then
        boot-config save >/dev/null 2>&1

    elif [ "$key" = "usb_otg_mode" ]; then
        overlays="overlays"
        name="$value"
        overl_ok=1
        boot-config "$overlays" "$value" >/dev/null 2>&1

    elif [ "$key" = "overlays" ]; then
        overlays="overlays"
        name="$value"
        overl_ok=1
        boot-config overlays "$name" >/dev/null 2>&1
        boot-config save >/dev/null 2>&1

    else
        driv="$key"
        stats="$value"
        boot-config "$driv" "$stats" >/dev/null 2>&1
    fi

    IFS='&'
done
IFS=$OLD_IFS

# END
if [ "$overl_ok" = "1" ]; then
    echo "<b>$overlays -- $name</b><br><b>save okay</b><br>"
    /www/cgi-bin/modules/boot-config/index.html "$overlays" "$name"
else
    /www/cgi-bin/modules/boot-config/index.html "save_okay"
fi

