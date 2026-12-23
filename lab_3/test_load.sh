set -e

HOST="deb.debian.org"
FILE="/debian/dists/stable/Release"
URL="http://${HOST}${FILE}"

curl -fsS --http1.0 "$URL" -o direct.txt
curl -fsS --http1.0 -x http://127.0.0.1:80 "$URL" -o proxy.txt

ls -lh direct.txt proxy.txt
sha256sum direct.txt proxy.txt
echo -e "\nproxy.txt\n"
head -n 10 proxy.txt
echo -e "\ndirect.txt\n"
head -n 10 direct.txt
