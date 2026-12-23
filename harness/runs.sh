env -i V=$V HOME=/root DISPLAY=:7 PATH=/usr/bin:/bin WINEDEBUG=-all WINEPREFIX=/home/claude/wp timeout 280 wine "$@" 2>&1 | grep -vE 'wine32|multiarch|dpkg|apt-get'; echo "exit ${PIPESTATUS[0]}"
