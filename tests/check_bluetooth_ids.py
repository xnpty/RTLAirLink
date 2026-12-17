#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Verify pinned Bluetooth USB IDs and RealtekBluetoothFirmware Info.plist overlays."""
import hashlib
import json
from pathlib import Path
import plistlib
import re
import subprocess
import sys
import tempfile
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))

import install_efi


HEX4 = re.compile(r'^[0-9a-f]{4}$')


def main():
    lock = json.loads((ROOT / 'DEPENDENCIES.json').read_text())
    usb_devices = lock['bluetooth']['usb_devices']
    assert list(usb_devices) == sorted(usb_devices), 'usb_devices vendor keys must be sorted'
    for vid, pids in usb_devices.items():
        assert HEX4.match(vid), f'invalid vendor ID: {vid}'
        assert pids == sorted(set(pids)), f'product IDs for {vid} must be sorted and unique'
        for pid in pids:
            assert HEX4.match(pid), f'invalid product ID for {vid}: {pid}'

    assert 'b86a' in usb_devices['0bda'], '0bda:b86a (RTL8852BE-VT) must be listed in usb_devices'

    rtk = next(e for e in lock['bluetooth']['dependencies']
               if e['bundle'] == 'RealtekBluetoothFirmware.kext')
    extras = rtk.get('extra_personalities', [])
    assert extras, 'expected at least one extra_personalities entry'
    for spec in extras:
        vid, pid = spec['vid'].lower(), spec['pid'].lower()
        assert pid in usb_devices.get(vid, ()), f'extra personality {vid}:{pid} missing from usb_devices'

    fake_bin = b'fake-realtek-bt-executable'
    fake_sha = hashlib.sha256(fake_bin).hexdigest()
    test_entry = dict(rtk, executable_sha256=fake_sha)

    with tempfile.TemporaryDirectory(prefix='rtkbt-test-') as tmp:
        bundle = Path(tmp) / 'RealtekBluetoothFirmware.kext'
        (bundle / 'Contents/MacOS').mkdir(parents=True)
        exe = bundle / 'Contents/MacOS/RealtekBluetoothFirmware'
        exe.write_bytes(fake_bin)
        existing_key = 'RealtekBluetoothFirmware_0bda_4853'
        base_plist = {
            'CFBundleIdentifier': rtk['bundle_identifier'],
            'CFBundleVersion': rtk['bundle_version'],
            'CFBundleExecutable': 'RealtekBluetoothFirmware',
            'IOKitPersonalities': {
                existing_key: {
                    'CFBundleIdentifier': rtk['bundle_identifier'],
                    'IOClass': 'RealtekBluetoothFirmware',
                    'IOMatchCategory': 'RealtekBluetoothFirmware',
                    'IOProbeScore': 4000,
                    'IOProviderClass': 'IOUSBHostDevice',
                    'idProduct': 0x4853,
                    'idVendor': 0x0bda,
                },
            },
        }
        plist_path = bundle / 'Contents/Info.plist'
        with plist_path.open('wb') as stream:
            plistlib.dump(base_plist, stream, fmt=plistlib.FMT_XML)

        assert not install_efi.has_required_personalities(bundle, test_entry)
        assert not install_efi.dependency_matches(bundle, test_entry)

        changed = install_efi.patch_realtek_bluetooth_plist(bundle, test_entry)
        assert changed is True
        assert exe.read_bytes() == fake_bin, 'executable bytes must stay untouched'

        first_bytes = plist_path.read_bytes()
        assert install_efi.patch_realtek_bluetooth_plist(bundle, test_entry) is False
        assert plist_path.read_bytes() == first_bytes, 'patching must be idempotent'

        patched = plistlib.loads(first_bytes)
        pers = patched['IOKitPersonalities']
        assert existing_key in pers
        b86a = pers['RealtekBluetoothFirmware_0bda_b86a']
        assert b86a == {
            'CFBundleIdentifier': 'org.thegwchr.RealtekBluetoothFirmware',
            'IOClass': 'RealtekBluetoothFirmware',
            'IOMatchCategory': 'RealtekBluetoothFirmware',
            'IOProbeScore': 4000,
            'IOProviderClass': 'IOUSBHostDevice',
            'idProduct': 47210,
            'idVendor': 3034,
        }
        assert install_efi.has_required_personalities(bundle, test_entry)
        assert install_efi.dependency_matches(bundle, test_entry)
        if Path('/usr/bin/plutil').is_file():
            subprocess.run(['/usr/bin/plutil', '-lint', '-s', str(plist_path)], check=True)

    sample_ioreg = plistlib.dumps([
        {'idVendor': 0x0bda, 'idProduct': 0xb86a},
        {'idVendor': 0x0bda, 'idProduct': 0x4853},
        {'idVendor': 0x1234, 'idProduct': 0x5678},
    ])
    with mock.patch.object(install_efi.subprocess, 'check_output', return_value=sample_ioreg):
        assert install_efi.detect_realtek_bluetooth() == ['0bda:4853', '0bda:b86a']

    print(f'BLUETOOTH_IDS_OK vendors={len(usb_devices)} extras={len(extras)}')


if __name__ == '__main__':
    main()
