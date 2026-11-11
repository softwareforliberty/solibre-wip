# The JetBrains Mono bundle (gui-toolchain R33): variables only, no rules.
# Each word of the list is <vendor package>:<path in its src/>:<name in the
# bundle>.
MONO_FONT_BUNDLE := com.jetbrains.mono
MONO_FONT_FILES := \
    com.jetbrains.mono:fonts/variable/JetBrainsMono[wght].ttf:JetBrainsMono[wght].ttf \
    com.jetbrains.mono:fonts/variable/JetBrainsMono-Italic[wght].ttf:JetBrainsMono-Italic[wght].ttf \
    com.jetbrains.mono:OFL.txt:OFL.txt
# The file gui-check's cases read.
MONO_CASE_FONT := JetBrainsMono[wght].ttf
