# Validate KDE portal journeys

Type: HITL
Status: ready-for-human

## Parent

`.scratch/release-validation/spec.md`

## What to build

Run the complete supported capture and GlobalShortcuts journeys in a real KDE
Plasma Wayland session, including desktop approval, configuration, activation,
preference rebinding, persistence, and actionable failure behavior.

## Acceptance criteria

- [ ] Capture modes complete through the Screenshot portal and open the expected result.
- [ ] Shortcut approval, activation, rebinding, and persistence work across restart.
- [ ] Results, desktop versions, and any failures are recorded as release evidence.

## Blocked by

None - can start immediately.

## Comments

2026-12-08: headless KWin 6.8 with portal screenshot permission granted by
script. Fullscreen (cropped to the active output), all-screens, and clipboard
passed. The shortcut request reached `xdg-desktop-portal-kde` with
`app_id: shaula`, but its dialog did not render without Plasma. Pending on a real
desktop: area picker, permission dialog, and every shortcut journey.
