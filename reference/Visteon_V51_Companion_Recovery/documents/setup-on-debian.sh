#!/bin/sh
set -eu
[ "$#" = 1 ] || { echo 'Usage: setup-on-debian.sh LAPTOP_WIFI_IPV4';exit 1; }
IP=$1
python3 -c 'import ipaddress,sys; assert ipaddress.ip_address(sys.argv[1]).version==4' "$IP"
BASE="$HOME/horizon-cheyon-v2"
install -d -m 700 "$BASE/documents" "$BASE/document-service"
install -m 700 "$(dirname "$0")/document_server.py" "$BASE/document-service/document_server.py"
cd "$BASE/document-service"
if [ ! -e cert.pem ] && [ ! -e key.pem ]; then
  openssl req -x509 -newkey rsa:3072 -sha256 -nodes -days 90 -keyout key.pem -out cert.pem -subj '/CN=HARALD local document service' -addext "subjectAltName=IP:$IP"
fi
chmod 600 key.pem cert.pem
if [ ! -f "$BASE/documents/auth.json" ]; then python3 document_server.py --root "$BASE/documents" --setup;fi
openssl x509 -in cert.pem -noout -fingerprint -sha256
printf 'Phone endpoint: https://%s:8443\n' "$IP"
printf 'Run service with:\npython3 %s/document_server.py --root %s/documents --cert %s/cert.pem --key %s/key.pem\n' "$PWD" "$BASE" "$PWD" "$PWD"
