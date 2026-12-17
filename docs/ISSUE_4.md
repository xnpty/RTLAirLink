# Compressed file reads on Intel macOS Tahoe

> **Resolution (`cb83468` + `OwlyBT5Patch` Rule 15):** The shared-page APFS hash mismatch (`EBADMSG` / `SIGBUS` crash loop) is fixed by removing the `_cs_validate_page` hook entirely and patching `/usr/sbin/bluetoothd` and `/usr/libexec/wifip2pd` only in per-process private Copy-On-Write (`VM_PROT_COPY`) shadow pages during exec (`KAUTH_FILEOP_EXEC` + `_task_set_main_thread_qos`, `W^X` preserved). `OwlyEB1FileBlocksV1` stays all zeros and `rtlairlink-rtgd` automatically skips block locking whenever `OwlyEB1UserCowPatchedPages` is published. Verified over 3+ days of normal use, sleep/wake, and `bluetoothd` restarts on both `25G241` and `25G429` with zero APFS hash mismatches or `SIGBUS` loops. The separate periodic Bluetooth freeze (`STATUS 621` / `STATUS 709` / `reason=649`) reported later in `#4` is independent of APFS page validation: `OwlyBT5Patch` Rule 15 (`kBitHciTimeoutRecover`, `0x4000`) mitigates prolonged silent hangs after a single ~10 s `STATUS 621` (`OI_HCI_EXPECTED_EVENT_TIMEOUT`) by dispatching Apple's existing HCI stall recovery handler (powered-on only) instead of requiring `> 1` consecutive timeout. It does not alter the underlying Realtek BT controller firmware (`rtl8852bu` `0x127C_FD78` in `RealtekBluetoothFirmware.kext` 1.0.2 vs upstream `linux-firmware` `0x42B4_F01B`). The sections below preserve the earlier diagnostic notes.

## Evidence from [issue #4](https://github.com/xnpty/RTLAirLink/issues/4)

The reporter ran v1.0.0 on build `25G241`. At 20:20:18 +0800 on December 11, APFS rejected a 16 KiB block of `bluetoothd` starting at file offset `0xaa4000`. The requested 4 KiB page started at `0xaa7000`. A later relaunch failed after 33.5 ms with SIGBUS and page-in error 94. Accounting for the Intel slice and the file offset of `__DATA_CONST` puts that fault at `0xaa72e0` in the same page.

The v1.1.0 bridge still uses the [same page callback](https://github.com/xnpty/RTLAirLink/blob/v1.1.0/Bridge-Source/src/Plugin.cpp#L1044-L1057). On a healthy v1.1.0 session on the same OS build, the cached 16 KiB block matched the observed hash from the report. Reconstructing the original padding on a private buffer reproduced the expected hash. The cache can contain those bytes for a long time without a crash.

Apple's [public XNU decompression code](https://github.com/apple-oss-distributions/xnu/blob/main/bsd/kern/decmpfs.c#L1452-L1599) describes filling absent pages while retaining valid pages when verification covers a larger block. If the page containing the RPA change remains resident and a neighboring page needs a refill, verification of the combined block can see different contents. The two excerpts do not identify the first eviction, prove a Wi-Fi cause, or establish persistent disk damage.

## Scope of the test build

The bridge records file IDs and block offsets in `OwlyEB1FileBlocksV1`. Recording uses fixed storage. Publication occurs on the existing status timer. The table holds at most 16 groups of 16 KiB. The existing Bluetooth and peer-to-peer rule sets and enable flags are unchanged.

The service uses read-only shared mappings of the two fixed system file paths. It samples residency once per second, skips incomplete groups, and requests a lock on each complete mapping. The second service revision retries only transient errors (`EAGAIN`, `ENOMEM` or `EINTR`) after 2, 8 and 32 complete samples. It never retries a protection refusal on the same mapping. When macOS refuses a lock, the service checks reference bits. It samples the group again just before reading a cold group through its own view, then checks residency after the read. The service releases mappings when the associated entries disappear or the service exits.

The compatibility table for a running v1.1.0 bridge requires the exact `25G241` build, known file sizes and corresponding complete rule masks. It covers eight Bluetooth blocks and one peer-to-peer block, 144 KiB total. A bridge journal takes precedence even when it is empty. On the known build the service compares the journal against the expected offsets for enabled features. It never fills a gap in the journal with a guessed offset. On another build the service can observe a valid journal and reports coverage as unknown.

**Limits.** Before the service starts or between samples, a page can still be reclaimed. A page can also disappear between sampling and reading. An incomplete group is left alone to avoid provoking a fault. The fallback cannot guarantee residency or repair an existing hash mismatch. The original shared-page behavior remains relevant. A durable fix would have to keep the system's file-backed data pristine.

## What the lock test establishes

On Intel build `25G241` the running root service received `EPERM` on the system views. The [XNU mlock implementation](https://github.com/apple-oss-distributions/xnu/blob/main/bsd/kern/kern_mman.c#L1688-L1711) maps a protection failure to `EPERM` and resource shortage to `EAGAIN`. Repeating a denied call or raising the memory limit does not address that result.

To isolate execution state, a separate test used the service code to inspect three read-only shared 16 KiB views of an ad-hoc signed test program and a byte-identical file with a separate inode. The user process had an unlimited memory lock limit. The probe released its views before changing execution state. It never opened a system daemon.

| Test phase | Verified locks on test executable | Verified locks on inactive copy |
| --- | --- | --- |
| Before launch | 3/3 | 3/3 |
| During execution | 0/3, all denied with `EPERM` | 3/3 |
| After normal exit | 3/3 | 3/3 |

In a separate private-mapping test, a successful lock produced dirty, private pages. Keeping those pages resident cannot retain the original file-backed pages. A sanitizer build also returned success on a test mapping with a zero user wire count. The second service revision checks the caller's own region for read-only protection, a file pager, no shadows or dirty pages, and a positive wire count before reporting a verified lock. A success it cannot verify is released and reported as a failure.

## Observe the next normal boot

Run these read-only commands after logging in. Keep the timezone when comparing timestamps.

```sh
sw_vers -buildVersion
kmutil showloaded --list-only | grep 'io.github.xnpty.RTLAirLink'
ioreg -r -c RTLAirBridge -d1 -w0 -l | grep -E 'OwlyEB1(FileBlocksV1|BT5|P2PDNS|FrontendUUIDMatch)'
/usr/local/libexec/rtlairlink-rtgd --check-blocks
grep 'blocks source=' /var/log/rtlairlink-rtgd.log | tail -12
ps -o pid,lstart,etime,comm -p "$(pgrep -x bluetoothd)"
```

The snapshot process only samples the cache. Read the service log for its actual lock results. The first trial printed `lock_errno=0` in this separate process even when the service recorded `EPERM`. The second revision prints `locks=unobserved` and exits zero only for a nonempty, fully resident, exactly matched set. This exit status does not establish that any lock succeeded.

| Observation | Interpretation |
| --- | --- |
| `source=bridge-v1` | The running bridge has published its journal. The count can rise as code is used. |
| `source=1.1.0-25G241` | The running bridge still uses the verified compatibility layout. |
| `source=none` | No matching active layout is available. |
| `coverage` | `matched` means the observed and expected sets agree. `incomplete` indicates missing entries or overflow. `different` indicates additional entries. `unknown` means no reference layout was available. |
| `missing`, `unexpected` | Counts of missing and additional blocks when the layout is known. |
| `locked` | Number of complete groups with a verified file-backed lock in the service. |
| `denied`, `pending_retry` | Counts of permission refusals and transient failures awaiting another attempt. |
| `warm` | Number of complete unlocked groups with all reference bits set. These pages can still be reclaimed. |
| `partial`, `absent`, `failed` | Incomplete, fully missing, or unobservable groups. |
| `first_partial` and `resident_mask` | First partial block and its four page bits, low offset first. Mask `0x7` means page four is absent. |
| `overflow=1` | Some offsets could not be represented. Coverage is incomplete. |
| `lock_errno=1` | macOS refused the lock with EPERM. The service uses the best-effort path. |

If a relaunch occurs, capture the first kernel mismatch, the requested page offset and size, both hashes, and the first crash report. Include a few minutes of context before the earliest event. Record nearby sleep, wake, memory-pressure, USB disconnect and radio events, including whether Wi-Fi also dropped. Preserve the initial evidence before changing the radio state. Avoid forcing memory pressure or repeatedly restarting the daemon.

```sh
/usr/bin/log show --last 15m --style compact --predicate 'process == "kernel" AND (eventMessage CONTAINS[c] "hash mismatch" OR eventMessage CONTAINS[c] "apfs_pagein")'
```

Share only relevant lines after redacting device addresses, names, and other personal data. The Wi-Fi `hosttest_fakechip` exercises the simulated radio. `make -C Source-Build rtgd-hosttest` exercises the file policy in native and sanitizer builds with controlled inputs and a temporary file. It also models all 16 page retention masks using synthetic buffers. Seven combinations retain the changed page while another page is missing. This count describes the model and gives no estimate of crash probability. APFS behavior and radio operation still need native observation.
