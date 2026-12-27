# Security

## Reporting a problem

Please do not open a public issue for something that can be exploited. Use the
private contact on the maintainer's profile, or the hosting site's private
vulnerability report if it is available. Say which version, which kernel, and
what an attacker would gain.

## What this protects against

| Threat | Protection |
|---|---|
| The camera processor or its firmware reads or writes other memory | IOMMU in strict mode; the driver refuses to load without it |
| The firmware feeds the driver false data | Queue descriptors, indices, stream numbers and handles are checked |
| A tampered firmware download | Microsoft signature, pinned roots, revocation check, then a pinned hash at every boot |
| A program films you unnoticed | Cameras are root-only until unlocked, relocked by timer, and checked at boot |
| An app makes the camera write past a buffer | Format changes are refused while buffers exist |

## What it does not protect against

- Bugs in the large part of the driver that nobody has audited.
- Any program running as you while the cameras are unlocked.
- Someone who already has root.
- Unsigned kernel modules, unless Secure Boot and signature enforcement are on.

## Known issues in the original driver

Patches 0007, 0008 and 0010 fix problems that also exist in the projects this
one is based on. See the comments in those patches.
