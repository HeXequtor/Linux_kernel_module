#!/usr/bin/env bash

set -euo pipefail

MODULE_NAME="vping"
MODULE_KO="${1:-./vping.ko}"
PROC_FILE="/proc/vping0_ipv4"
TEST_IP="${2:-10.200.0.1}"
NEEDS_SUDO=""

if [[ "${EUID}" -ne 0 ]]; then
  NEEDS_SUDO="sudo"
fi

cleanup() {
  ip link show vping0 >/dev/null 2>&1 && ${NEEDS_SUDO} ip link set vping0 down || true
  ${NEEDS_SUDO} ip route del "${TEST_IP}/32" dev vping0 >/dev/null 2>&1 || true
  ${NEEDS_SUDO} rmmod "${MODULE_NAME}" >/dev/null 2>&1 || true
}

trap cleanup EXIT

if [[ ! -f "${MODULE_KO}" ]]; then
  echo "Kernel module ${MODULE_KO} not found. Build the project with CMake first."
  exit 1
fi

echo "[1/5] Loading module"
${NEEDS_SUDO} insmod "${MODULE_KO}"

echo "[2/5] Bringing interface up"
${NEEDS_SUDO} ip link set vping0 up

echo "[3/5] Configuring IPv4 via procfs: ${TEST_IP}"
echo "${TEST_IP}" | ${NEEDS_SUDO} tee "${PROC_FILE}" >/dev/null

echo "[4/5] Installing host route to vping0"
${NEEDS_SUDO} ip route replace "${TEST_IP}/32" dev vping0

echo "[5/5] Pinging virtual interface"
ping -I vping0 -c 3 -W 1 "${TEST_IP}"

echo "Smoke test passed."
