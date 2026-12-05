# Security policy

## Supported versions

Only the latest released version receives security fixes.

## Reporting a vulnerability

Please report vulnerabilities privately through GitHub's
**Security → Report a vulnerability** (private advisory) on this repository,
not in public issues. Include the affected version, platform, and steps to
reproduce. You will get an acknowledgement within 7 days.

## Scope notes

- StreamPrelude opens no network port. Remote control goes exclusively through
  OBS's obs-websocket server and its authentication.
- Profiles are local JSON files; imported profiles are parsed defensively
  (malformed fields fall back to defaults, newer schemas are rejected).
- Media files are opened by OBS's own media source; StreamPrelude never modifies them.
