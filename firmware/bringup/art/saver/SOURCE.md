# Where the screen saver's pictures come from

`host/saver_art.py` turns these into `src/saver_art.h`. All retrieved 2026-12-21.

## 40C3 logo: `40C3_Logo_0.svg`

- **What:** the official logo of the 40th Chaos Communication Congress (27-30 Dec 2026, Hamburg),
  motto *Model Citizens*: a cube with a watching eye on top and "40C3" on its two sides. It was made by
  mcgraw for the 40C3 design team (40c3-design@cccv.de).
- **From:** the 40C3 style guide, https://events.ccc.de/congress/2026/infos/styleguide/
  - The file: https://events.ccc.de/congress/2026/infos/styleguide/latest/Assets/Logos/40C3_Logo_0.svg
    (served with Last-Modified 2026-12-21 10:30 GMT). It is also `Assets/Logos/40C3_Logo_0.svg` in the
    design package https://events.ccc.de/congress/2026/infos/styleguide/40c3-styleguide-full-latest.zip
    (version 5, its files dated 2026-11-16).
  - The style guide PDF: https://events.ccc.de/congress/2026/infos/styleguide/latest/Styleguide.pdf (V1.4).
  - The announcement: https://events.ccc.de/2026/11/06/40c3-design/ (6 Nov 2026).
- **Terms:** CC0 1.0, public domain. The style guide page says "The design concept and assets are
  under CC0, so you are free to use them in your own creations", and the PDF's last page says "This
  styleguide is licensed under CC0 1.0 (public domain)". The fonts (Jersey 10, Hack) have their own
  licences. The badge does not use them.
- **Colour:** key colour 0, `#75B54B`, on the dark key colour B, `#031202`. The other key colour, A,
  is `#DFEED5`.
- **Why this variant:** `Assets/Logos/` has the mark alone (`40C3_Logo_*`) and the mark with
  "MODEL_ CITIZENS" beside it (`40C3_LogoText_*`), each in the 14 palette colours (0-11, A, B), and
  every variant has the same shape. Fitted to 40 LEDs wide, the mark alone is 40 × 52 LEDs and the
  strokes of its letters are 2-3 LEDs thick, so "40C3" can still be read. In the text variant, the
  words would be about 4 LEDs high, too small to read. So the saver shows the mark, then the motto
  "MODEL_ CITIZENS" in the badge's 3 × 5 font. Colour 0 is the key colour of the logo, and it is close
  to the badge's lime.

## All-Chat's mark: `allchat_logo.svg`, `allchat_icon.svg`

- **From:** `~/git/all-chat` (github.com/caesarakalaeii/all-chat, the file at commit ce9c78c0).
  - `allchat_icon.svg` is a copy of `frontend/src/app/icon.svg`, the site's icon.
  - `allchat_logo.svg` was drawn here from `frontend/src/components/InfinityLogo.tsx`, the mark used in
    the app's navigation and landing page. It takes the chat bubble path and the infinity path from that
    file, with the same sizes and offsets, and the gradient from `icon.svg`. On the site, a snake of four
    colours runs along the infinity: `#9146FF`, `#FF0000`, `#53FC18`, `#69C9D0`, covering 55 % of the
    path and going round once every 6 s. The saver runs the same snake.
- **Terms:** All-Chat is AGPL-3.0-or-later, © 2026 caesarakalaeii (the badge's owner).

## Caesar's Twitch emotes: `emotes/*.png`

- **From:** `~/git/all-chat/marketing/public/emotes/caesar/`, 112 × 112 PNGs used in the All-Chat
  marketing video. Only the local disk was searched. Nothing was fetched from Twitch.
- **Chosen:** `a23` (torch), `b21` (heart), `c24` (rainbow glasses), `cheers` (megaphone and
  confetti), `e2` (blanket). They read best at 40 LEDs. Three were left out: `a7` (hands on the beard)
  and `b11` (eyes shut) look like a plain face at this size, and `b20` is a dark purple square.
- **Terms:** Caesar's own emotes. The rights belong to Caesar and the emotes' artist, who is not named
  in the source folder.
- **To change them:** add or remove PNGs here, then run `python3 host/saver_art.py`. Every PNG becomes
  one scene, in file name order.
