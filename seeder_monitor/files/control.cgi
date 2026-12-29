#!/bin/sh
# Віддаємо правильний HTTP-заголовок для HTML у кодуванні UTF-8
printf "Content-Type: text/html; charset=utf-8\r\n\r\n"

# Визначаємо директорію, де лежить сам control.cgi (щоб index.html знаходився стабільно)
SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
HTML_FILE="$SCRIPT_DIR/index.html"

# Перевіряємо наявність index.html і виводимо його вміст як HTML
if [ -r "$HTML_FILE" ]; then
    cat "$HTML_FILE"
else
    printf "<!DOCTYPE html><html lang=\"uk\"><head><meta charset=\"UTF-8\"><title>Помилка</title></head><body><h3>Не знайдено index.html у %s</h3></body></html>\n" "$SCRIPT_DIR"
fi
