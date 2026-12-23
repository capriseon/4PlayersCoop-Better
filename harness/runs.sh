# Into a file, not a pipe: a process that Wine leaves behind would keep the pipe open for ever.
O=$(mktemp)
env -i V=$V HOME=/root DISPLAY=:7 PATH=/usr/bin:/bin WINEDEBUG=-all WINEPREFIX=/home/claude/wp timeout -k 5 ${LIMIT:-280} wine "$@" > $O 2>&1; C=$?
[ $C -ge 124 ] && WINEPREFIX=/home/claude/wp timeout 20 wineserver -k > /dev/null 2>&1
grep -vE 'wine32|multiarch|dpkg|apt-get' $O
echo "exit $C"
