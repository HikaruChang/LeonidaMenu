/* Table and texts of the built-in languages; build.py writes the .min.json files. */
        .section .rodata.languages, "a"
        .hidden languages, language_count
        .global languages, language_count
        .balign 16
languages:
.macro ENTRY code, name
9:      .ascii "\code"
        .org 9b + 8
        .long text_\name - languages, end_\name - text_\name
.endm
        ENTRY "en", en                  /* the menu's own texts, only the title is new */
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
