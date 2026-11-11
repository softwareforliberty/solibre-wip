# The Noto Color Emoji bundle (gui-toolchain R33): variables only, no rules.
# Each word of the list is <vendor package>:<path in its src/>:<name in the
# bundle>. The COLRv1 font and the licence, which the release names LICENSE.
EMOJI_FONT_BUNDLE := com.google.noto-color-emoji
EMOJI_FONT_FILES := \
    com.google.noto-color-emoji:Noto-COLRv1.ttf:Noto-COLRv1.ttf \
    com.google.noto-color-emoji:LICENSE:OFL.txt
# The file gui-check's cases read.
EMOJI_CASE_FONT := Noto-COLRv1.ttf
