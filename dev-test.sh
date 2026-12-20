#!/bin/bash
cd "$(dirname "$0")"

pkill aesdsocket
sleep 0.5
rm -f /var/tmp/aesdsocketdata

make -B -C server CFLAGS="-g -O0 -Wall -Werror" || exit 1

./server/aesdsocket &
SERVER_PID=$!
sleep 1

cd assignment-autotest/test/assignment6
./sockettest.sh 2>&1 | grep -v "tempfile is deprecated"
RC=${PIPESTATUS[0]}

kill $SERVER_PID 2>/dev/null
wait $SERVER_PID 2>/dev/null
echo "sockettest exit code: $RC"
exit $RC
