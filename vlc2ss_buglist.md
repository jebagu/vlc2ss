# VLC2SS Buglist

Date: 2026-06-10
Repo: `/Users/jeremyguillory/Documents/vibecode-projects/vlc2ss`

This file tracks reported VLC2SS / `vlc2ssgui` bugs that still need a focused
fix slice. Treat these as unresolved until source, telemetry, and visible app
proof agree.

## Open Bugs

1. VLC channel map looks wrong.
   - Validate decoded input layout, renderer input role order, and production
     output patch order against actual telemetry and test fixtures.
   - Do not trust compact VLC layout names as proof of channel order.

2. VU visuals look wrong or hallucinated.
   - Ensure visible VU activity is backed only by real telemetry fields.
   - Remove placeholder, synthetic, or decorative meter behavior that implies
     signal activity the provider did not publish.

3. Fix the VU Settings tray.
   - Keep Settings tray headers title-only and collapsed by default unless a
     later slice explicitly opens them.
   - Keep VU controls dense and operational, with explanatory copy moved to
     Diagnostics or docs.

4. Fix Monitor VU.
   - Verify Monitor VU levels come from the monitor output/downmix route, not
     production meters or placeholder values.
   - Preserve the boundary that Monitor Output is preview-only unless
     Production Output is actually active and verified.

5. Fix VU flicker.
   - Stabilize meter update/render cadence so quiet or unchanged telemetry does
     not visually jitter.
   - Keep idle rendering cheap; avoid reintroducing always-on invalidation for
     unchanged snapshots.

6. Diagnostics tab is laggy.
   - Profile Diagnostics tab updates and move expensive diagnostics gathering,
     formatting, device probing, or bundle generation off the main UI path.
   - Keep Diagnostics responsive while telemetry is active.
