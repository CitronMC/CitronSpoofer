Citron Spoofer fonts
====================

These TTF files (all OFL-licensed, free from Google Fonts) match the design:

  HankenGrotesk-Regular.ttf        body and labels
  SchibstedGrotesk-SemiBold.ttf    headings and tab labels
  SchibstedGrotesk-Bold.ttf        the large figures
  JetBrainsMono-Regular.ttf        ids, paths, the hotkey

They are also compiled into the exe (see include/citron/font_data.h, regenerated with
tools/embed_fonts.py), so a single file passed around still looks right. A TTF placed
here beside the exe wins over the compiled-in copy. If a file is missing entirely the
app falls back to a Windows system font (Segoe UI / Consolas).

Licences: OFL-HankenGrotesk.txt, OFL-SchibstedGrotesk.txt, OFL-JetBrainsMono.txt.
