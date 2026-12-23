#!/usr/bin/bash

set -euo pipefail

backup="/backup/orderlog-$(date +%F).tgz"

if tar -czf - /var/emsx/orderlog |
	ssh ops "cat > '$backup'"
then
	echo "Backup transfer completed"
else
	echo "Backup transfer failed" >&2
	exit 1
fi
