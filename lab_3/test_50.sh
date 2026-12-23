set -e

pids=""
for i in $(seq 50); do
    curl -fsS --http1.0 -x http://127.0.0.1:80 http://example.com -o /dev/null &
    pids="$pids $!"
done

for p in $pids; do
    wait "$p"
done

echo "PASS: 50 parallel requests completed successfully"
