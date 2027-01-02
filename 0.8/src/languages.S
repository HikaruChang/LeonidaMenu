/* Table and texts of the built-in languages; build.py writes the .min.json files.
 * English has only the two texts that tell the version: the others are the menu's own. */
        .section .rodata.languages, "a"
        .hidden languages, language_count, shared
        .global languages, language_count, shared
        .balign 16
languages:
.macro ENTRY code, name
9:      .ascii "\code"
        .org 9b + 8
        .long text_\name - languages, end_\name - text_\name
.endm
        ENTRY "en", en
        ENTRY "de", de
        ENTRY "ja", ja
        ENTRY "ko", ko
        ENTRY "zh-Hans", zh_Hans
        ENTRY "zh-Hant", zh_Hant
        .set count, (. - languages) / 16
language_count: .long count
.macro TEXT name, file
text_\name: .incbin "\file"
end_\name:
.endm
        TEXT en, "en.min.json"
        TEXT de, "de.min.json"
        TEXT ja, "ja.min.json"
        TEXT ko, "ko.min.json"
        TEXT zh_Hans, "zh-Hans.min.json"
        TEXT zh_Hant, "zh-Hant.min.json"

        .data
        .balign 4
shared: .long 0, 0, 0
