set -e

PROXY="http://127.0.0.1:80"
BASE="http://ftp.gnu.org/gnu"

F1="$BASE/emacs/emacs-29.4.tar.xz"
F2="$BASE/binutils/binutils-2.42.tar.xz"
F3="$BASE/glibc/glibc-2.39.tar.xz"

echo "first file"
curl -fsS --http1.0 -x "$PROXY" "$F1" -o tmp.bin
ls -lh tmp.bin

echo "second file"
curl -fsS --http1.0 -x "$PROXY" "$F2" -o tmp.bin
ls -lh tmp.bin

echo "third file"
curl -fsS --http1.0 -x "$PROXY" "$F3" -o tmp.bin
ls -lh tmp.bin

echo "first file"
curl -fsS --http1.0 -x "$PROXY" "$F1" -o tmp.bin

rm -f tmp.bin
echo "PASS: (FIFO)"
