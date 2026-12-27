/* Fonts and hyphenation patterns, linked straight into flash. */
#ifdef __XTENSA__
    .section .rodata.assets, "a"
#else
    .section .rodata
#endif
.macro asset name, file
    .global asset_\name
    .global asset_\name\()_end
    .balign 4
asset_\name:
    .incbin "\file"
asset_\name\()_end:
    .byte 0
.endm
    asset literata_r, "assets/fonts/literata-r.ttf"
    asset literata_b, "assets/fonts/literata-b.ttf"
    asset literata_i, "assets/fonts/literata-i.ttf"
    asset literata_z, "assets/fonts/literata-z.ttf"
    asset bitter_r, "assets/fonts/bitter-r.ttf"
    asset bitter_b, "assets/fonts/bitter-b.ttf"
    asset bitter_i, "assets/fonts/bitter-i.ttf"
    asset bitter_z, "assets/fonts/bitter-z.ttf"
    asset atkinson_r, "assets/fonts/atkinson-r.ttf"
    asset atkinson_b, "assets/fonts/atkinson-b.ttf"
    asset atkinson_i, "assets/fonts/atkinson-i.ttf"
    asset atkinson_z, "assets/fonts/atkinson-z.ttf"
    asset sans_r, "assets/fonts/sans-r.ttf"
    asset sans_b, "assets/fonts/sans-b.ttf"
    asset cjk, "assets/fonts/cjk.ttf"
    asset hyph_pt, "assets/hyphen/pt"
    asset hyph_en, "assets/hyphen/en"
    asset hyph_es, "assets/hyphen/es"
    asset hyph_fr, "assets/hyphen/fr"
    asset hyph_it, "assets/hyphen/it"
#ifndef __XTENSA__
    .section .note.GNU-stack,"",@progbits
#endif
