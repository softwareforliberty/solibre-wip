# The Noto Sans bundle (gui-toolchain R33): variables only, no rules. Each
# word of the list is <vendor package>:<path in its src/>:<name in the
# bundle>. Noto Sans (Latin, Greek, Cyrillic) upright and italic, then the
# Arabic, Hebrew, Devanagari and Thai variable fonts, each with its release's
# OFL.txt as <Family>-OFL.txt. Thai's release keeps its variable font in
# `unhinted/variable`, the others' in `unhinted/variable-ttf`.
NOTOSANS_FONT_BUNDLE := io.github.notofonts.noto-sans
NOTOSANS_FONT_FILES := \
    io.github.notofonts.noto-sans:NotoSans/unhinted/variable-ttf/NotoSans[wdth,wght].ttf:NotoSans[wdth,wght].ttf \
    io.github.notofonts.noto-sans:NotoSans/unhinted/variable-ttf/NotoSans-Italic[wdth,wght].ttf:NotoSans-Italic[wdth,wght].ttf \
    io.github.notofonts.noto-sans:OFL.txt:NotoSans-OFL.txt \
    io.github.notofonts.noto-sans-arabic:NotoSansArabic/unhinted/variable-ttf/NotoSansArabic[wdth,wght].ttf:NotoSansArabic[wdth,wght].ttf \
    io.github.notofonts.noto-sans-arabic:OFL.txt:NotoSansArabic-OFL.txt \
    io.github.notofonts.noto-sans-hebrew:NotoSansHebrew/unhinted/variable-ttf/NotoSansHebrew[wdth,wght].ttf:NotoSansHebrew[wdth,wght].ttf \
    io.github.notofonts.noto-sans-hebrew:OFL.txt:NotoSansHebrew-OFL.txt \
    io.github.notofonts.noto-sans-devanagari:NotoSansDevanagari/unhinted/variable-ttf/NotoSansDevanagari[wdth,wght].ttf:NotoSansDevanagari[wdth,wght].ttf \
    io.github.notofonts.noto-sans-devanagari:OFL.txt:NotoSansDevanagari-OFL.txt \
    io.github.notofonts.noto-sans-thai:NotoSansThai/unhinted/variable/NotoSansThai[wdth,wght].ttf:NotoSansThai[wdth,wght].ttf \
    io.github.notofonts.noto-sans-thai:OFL.txt:NotoSansThai-OFL.txt
# The file gui-check's cases read: the Arabic one.
NOTOSANS_CASE_FONT := NotoSansArabic[wdth,wght].ttf
