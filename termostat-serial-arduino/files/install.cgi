#!/bin/sh

# 1. Обязательные HTTP-заголовки
echo "Content-type: text/html; charset=utf-8"
echo ""

# 2. Логика выполнения (Эквивалент блока END из AWK)
# Копируем скрипт во временную память RAM-диска
cp -f /www/cgi-bin/modules/termostat-serial-arduino/pp.cgi /tmp/pp.sh

# Выставляем права на исполнение
chmod 755 /tmp/pp.sh

# Запускаем скрипт в фоновом режиме (знак & обязателен, чтобы веб-интерфейс не завис)
/tmp/pp.sh &

# Выводим текстовое сообщение для пользователя
echo "<br><b>Please wait 10 sek.</b><br>"

# Запускаем интерфейс управления мануального модуля
/www/cgi-bin/modules/manmod/index.cgi

