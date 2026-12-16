#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
RULE_SRC="${SCRIPT_DIR}/../udev/56-orbbec.rules"
RULE_DST="/etc/udev/rules.d/56-orbbec.rules"

echo "Installing Orbbec udev rules to ${RULE_DST}..."
sudo cp "${RULE_SRC}" "${RULE_DST}"
sudo udevadm control --reload-rules
sudo udevadm trigger
echo "Done. Re-plug the Astra Pro camera if it is already connected."
