# Placeholder for app icon

This directory should contain the app icon in PNG format.

The icon should use a **sail motif** per the branding requirements.
The word "Tailscale" may appear in copy, but Tailscale's logo is not reused
and no first-party status is claimed.

Required sizes:
- 86x86 (icons/86x86/harbour-sailscale.png)
- 108x108 (icons/108x108/harbour-sailscale.png)
- 128x128 (icons/128x128/harbour-sailscale.png)
- 172x172 (icons/172x172/harbour-sailscale.png)

To generate placeholder icons during development, you can create simple PNGs
with ImageMagick:

```bash
for size in 86 108 128 172; do
  convert -size ${size}x${size} xc:navy \
    -fill white -gravity center -pointsize $((size/4)) \
    -annotate 0 "S" \
    icons/${size}x${size}/harbour-sailscale.png
done
```
