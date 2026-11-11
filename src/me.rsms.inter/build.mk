# Inter's bundle (gui-toolchain R33): variables only, no rules. Each word of
# the list is <vendor package>:<path in its src/>:<name in the bundle>; the
# list is the bundle's exact contents besides manifest.kdl.
INTER_FONT_BUNDLE := me.rsms.inter
INTER_FONT_FILES := \
    me.rsms.inter:InterVariable.ttf:InterVariable.ttf \
    me.rsms.inter:InterVariable-Italic.ttf:InterVariable-Italic.ttf \
    me.rsms.inter:LICENSE.txt:LICENSE.txt
# The file gui-check's cases read.
INTER_CASE_FONT := InterVariable.ttf
