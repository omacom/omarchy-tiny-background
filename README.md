# omarchy-tiny-background

A Wayland background that costs next to nothing: it fills every output with one color and puts one image in the middle. Omarchy uses it for agent mode (`omarchy agent mode`), where the machine is given to an agent and Hyprland runs alone, showing the Omarchy logo with AGENT beneath it, white on black.

It is a plain Wayland client with no toolkit: a layer-shell surface filled from a single pixel the compositor stretches (`wp_viewporter`), and a subsurface with the image. It takes about 68 KB on disk and under 1 MB of memory beyond the image's own pixels, follows monitors as they come and go, and needs only `wayland`.

```
omarchy-tiny-background <image.pam>
```

The image is an 8-bit PAM file, grayscale or RGB, with or without alpha, shown centered at half its pixel size so it stays sharp on 2x displays; convert any picture with `magick picture.png -depth 8 PAM:picture.pam`. Alpha is ignored, so draw the picture on its background first. The image's top-left pixel's color fills the rest of the screen. Without a readable image the screen is black.

Build with `make` (needs `wayland`, `wayland-protocols` and a C compiler) and install with `make install`.
