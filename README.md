# omarchy-tiny-background

A Wayland background that costs next to nothing: it fills every output with one color and puts one image in the middle. Omarchy uses it for monk mode (`omarchy system monk`), where Hyprland runs alone and shows the Omarchy logo with MONK beneath it, drawn in the current theme's colors.

It is a plain Wayland client with no toolkit: a layer-shell surface filled from a single pixel the compositor stretches (`wp_viewporter`), and a subsurface with the image. It takes about 68 KB on disk and under 1 MB of memory beyond the image's own pixels, follows monitors as they come and go, and needs only `wayland`.

```
omarchy-tiny-background <image.pam> [rrggbb]
```

The image is an 8-bit PAM file, RGB or RGBA, shown centered at half its pixel size so it stays sharp on 2x displays; convert any picture with `magick picture.png -depth 8 PAM:picture.pam`. Alpha is ignored, so draw the picture on its background first. The color fills the rest of the screen: the image's top-left pixel unless one is given. Without a readable image it shows the color alone (black if none is given).

Build with `make` (needs `wayland`, `wayland-protocols` and a C compiler) and install with `make install`.
