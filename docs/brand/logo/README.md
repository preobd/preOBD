# preOBD logo

The master files for the preOBD logo. Every other logo image (icons, favicons,
splash screens, PNGs) is exported from these. Edit these, not the PNGs.

They are a vector rebuild of the original 1024 px logo, traced to within
1.8 px (mark) and 1.3 px (wordmark). One deliberate change: the notch above
the right end of the pulse is filled.

## Geometry

- Units are the original 1024 px master's pixels. Mark: 486.75 × 317.55. Lockup: 548.74 × 511.33.
- Pulse: one line, 19 units wide, round caps and joins, through 7 points.
- Wordmark: Roboto SemiBold (600), converted to outlines, 165.8 units, the font's own kerning, tracking −0.003 em.

## Colours

| Set      | Ink       | Cream     | Use |
|----------|-----------|-----------|-----|
| app      | `#1e351e` | `#f0e8d8` | In the product and beside it: app icons, splash screen, favicon, web console, loaders. Matches the UI background. |
| original | `#1e3a1b` | `#f9e9cc` | The logo on its own: profile pictures, social posts, merch, README banners. |
| plate    | `#ede0c8` |           | Backing plate behind the mark on dark-green headers. |

## Files

| File | What it is |
|------|------------|
| `preobd-mark-{app,original,black,white}.svg` | The mark. One compound path; the pulse is a real hole. `black` is for one-colour print, vinyl and embroidery, `white` for dark grounds. |
| `preobd-lockup-{app,original,black,white}.svg` | Mark above the wordmark. |
| `preobd-avatar-{app,original}.svg` | Square profile picture with the lockup. |
| `preobd-avatar-mark-{app,original}.svg` | Square profile picture, mark only, for small sizes where the wordmark can't be read. |
| `preobd-mark-plate.svg` | The mark on its backing plate. |
| `preobd-mark-layers.svg` | `#engine` and `#pulse` as separate layers for animation. The pulse has `pathLength="1"`, so dash values run 0–1 along the trace. |
| `preobd-mark-sweep.svg` | Example animation: a trace sweeps through the pulse every 1.8 s. Stops under reduced motion. |
