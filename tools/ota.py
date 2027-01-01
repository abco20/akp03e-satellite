"""Send a signed firmware update to a satellite on the local network."""
import argparse
import hashlib
import http.client
import ipaddress
from pathlib import Path
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("address", type=ipaddress.IPv4Address)
    parser.add_argument("firmware", type=Path)
    parser.add_argument("--key", default=Path(__file__).resolve().parents[1] / "ota.key")
    args = parser.parse_args()
    image = args.firmware.read_bytes()
    if not image.startswith(b"\xe9") or not 1024 <= len(image) <= 0x1f0000:
        parser.error("Expected an ESP32 application image")
    client = http.client.HTTPConnection(str(args.address), timeout=60)
    client.request("GET", "/nonce")
    reply = client.getresponse()
    nonce = reply.read(33)
    if reply.status != 200 or len(nonce) != 32:
        raise SystemExit("No OTA challenge received")
    digest = hashlib.sha256(image).digest()
    signature = subprocess.run(
        ["openssl", "dgst", "-sha256", "-sign", args.key],
        input=nonce + digest, capture_output=True, check=True,
    ).stdout
    client.request("POST", "/update", bytes([len(signature)]) + signature + digest + image)
    reply = client.getresponse()
    if reply.status != 200 or reply.read() != b"OK":
        raise SystemExit(f"Update failed (HTTP {reply.status})")
    print("Update accepted, rebooting")


if __name__ == "__main__":
    main()
