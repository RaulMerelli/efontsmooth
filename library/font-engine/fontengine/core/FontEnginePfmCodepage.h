#ifndef FONT_ENGINE_PFM_CODEPAGE_H
#define FONT_ENGINE_PFM_CODEPAGE_H

#include <stdint.h>

uint32_t font_engine_pfm_codepage(uint32_t character_set, uint32_t code);
uint32_t font_engine_mac_roman_byte(uint32_t codepoint);
uint32_t font_engine_mac_symbol_byte(uint32_t codepoint, int variant);
uint32_t font_engine_mac_script_byte(uint32_t script, uint32_t codepoint, int rtl);
uint32_t font_engine_mac_script_codepoint(uint32_t script, uint32_t byte);
uint32_t font_engine_mac_script_sequence(uint32_t script, const uint32_t *text, uint32_t length, int rtl,
                                             uint32_t *consumed);
void font_engine_mac_script_bidi_text(uint32_t script, const uint32_t *text, uint32_t length,
                                          uint32_t *analysis);
uint32_t font_engine_mac_nfnt_byte(uint32_t codepoint, int script, int symbol);
uint32_t font_engine_windows_fnt_codepoint(uint32_t character_set, uint32_t code_page, uint32_t code);
int font_engine_windows_fnt_charset_is_unicode(uint32_t character_set, uint32_t code_page);
uint32_t font_engine_windows_codepage(uint32_t code_page, uint32_t code);

#endif
