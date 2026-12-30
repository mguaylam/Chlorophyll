# Chlorophyll brand kit

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="svg/logo-dark.svg">
    <img src="svg/logo-light.svg" alt="Chlorophyll" width="560">
  </picture>
</p>

A folded leaf, for the car and the name, sending a signal, for the link that
brings its connected services back.

## Which file to use

Prefer the SVG: it stays sharp at any size. The text is drawn as outlines, so no
font is needed. The PNG files have a transparent background, except the avatar
and the social preview.

| Use | SVG | PNG |
|---|---|---|
| Logo on a light background | [logo-light](svg/logo-light.svg) | [1600 px](png/logo-light-1600.png) |
| Logo on a dark background | [logo-dark](svg/logo-dark.svg) | [1600 px](png/logo-dark-1600.png) |
| Stacked logo, light background | [logo-stacked-light](svg/logo-stacked-light.svg) | [1024 px](png/logo-stacked-light-1024.png) |
| Stacked logo, dark background | [logo-stacked-dark](svg/logo-stacked-dark.svg) | [1024 px](png/logo-stacked-dark-1024.png) |
| Leaf alone: icon, favicon | [mark](svg/mark.svg) | [32](png/mark-32.png), [64](png/mark-64.png), [256](png/mark-256.png), [1024 px](png/mark-1024.png) |
| One colour, black: print, engraving, silkscreen | [logo](svg/logo-mono-black.svg), [stacked](svg/logo-stacked-mono-black.svg), [mark](svg/mark-mono-black.svg) | [logo](png/logo-mono-black-1600.png), [stacked](png/logo-stacked-mono-black-1024.png), [mark](png/mark-mono-black-1024.png) |
| One colour, white | [logo](svg/logo-mono-white.svg), [stacked](svg/logo-stacked-mono-white.svg), [mark](svg/mark-mono-white.svg) | [logo](png/logo-mono-white-1600.png), [stacked](png/logo-stacked-mono-white-1024.png), [mark](png/mark-mono-white-1024.png) |
| Profile picture | [avatar](svg/avatar.svg) | [512 px](png/avatar-512.png) |
| Link preview on social networks | [social-preview](svg/social-preview.svg) | [1280 × 640](png/social-preview.png) |

## Colours

![The four colours: Leaf, Forest, Ink and Mist](svg/palette.svg)

| Name | Hex | RGB | Use |
|---|---|---|---|
| Leaf | `#34d17f` | 52, 209, 127 | Light half of the leaf, waves, "phyll" on dark |
| Forest | `#0f9d63` | 15, 157, 99 | Dark half of the leaf, "phyll" on light |
| Ink | `#12372a` | 18, 55, 42 | "chloro" on light, dark backgrounds |
| Mist | `#f0fdf4` | 240, 253, 244 | "chloro" on dark, light backgrounds |

On white, keep Leaf and Forest for shapes and large text; use Ink for body text.

## Typeface

[Montserrat](https://github.com/JulietaUla/Montserrat) Medium, under the SIL Open
Font License. The logo is written in lowercase; in a sentence, the project is
"Chlorophyll", with a capital.

## Good habits

- Leave clear space around the logo, at least the height of the letter "o".
- Below about 120 px wide, use the leaf alone.
- On a photo or a coloured background, use a one-colour version.
- Do not stretch, rotate or recolour the logo, or move the waves.

To put it in a web page or a README that follows the reader's theme:

```html
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="brand/svg/logo-dark.svg">
  <img src="brand/svg/logo-light.svg" alt="Chlorophyll" width="480">
</picture>
```

## Rebuilding the files

Every file comes from [build.py](build.py). Change the script rather than the
files, then run:

```sh
python3 brand/build.py
```

It needs pycairo, PyGObject with Pango, the Montserrat font and ImageMagick.

## Reuse

The logo files are under [GPLv3](../LICENSE), like the rest of the repository.
Please do not use them in a way that suggests the project endorses your product.
Chlorophyll is not affiliated with Nissan; do not combine this logo with Nissan's.
